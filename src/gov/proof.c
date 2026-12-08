/* Governance selection proof circuit (notary-lang S9 U3). ONE BN254 PLONKish
 * circuit with 3 advice columns. C99 and TinyCC safe: integers only, no
 * 128-bit integers, every op total. */
#include "gov/proof.h"

/* Advice columns. */
#define GP_A 0u
#define GP_B 1u
#define GP_C 2u
/* Fixed columns: 10 selectors, 2 constants, the 12-bit table. */
#define GP_Q_INIT 0u
#define GP_Q_ACC 1u
#define GP_Q_RELU 2u
#define GP_Q_DEC2 3u
#define GP_Q_MUL 4u
#define GP_Q_LIN 5u
#define GP_Q_DIFF 6u
#define GP_Q_GATE 7u
#define GP_Q_DEC3 8u
#define GP_Q_ONE 9u
#define GP_Q_W 10u
#define GP_Q_C 11u
#define GP_T 12u

#define GP_GATES 9u
#define GP_LOOKUPS 3u
#define GP_LIMB 4096
#define GP_LIMB2 16777216
#define GP_LIMB_MASK 4095u
#define GP_D_MASK 0xfffffffffULL /* 36 bits */
#define GP_COPIES_PER_SLOT 15u
#define GP_COPIES_TAIL 9u

static const char GP_DEF[] = "gov";
static const char *const GP_ADVICE_NAMES[GOV_PROOF_ADVICE] = {"a", "b", "c"};
static const char *const GP_FIXED_NAMES[GOV_PROOF_FIXED] = {
  "q_init", "q_acc", "q_relu", "q_dec2", "q_mul", "q_lin", "q_diff",
  "q_gate", "q_dec3", "q_one", "q_w", "q_c", "t"
};

typedef struct {
  CirCircuit *c;
  Arena *arena;
  CirCopy *copies;
  uint32_t copy_count;
  uint32_t copy_cap;
  uint32_t row;     /* count of rows asked for */
  uint32_t row_cap; /* gov_proof_rows */
  int ok;           /* 0 after a row or copy outside the static count */
  int oom;          /* 1 after an arena refusal */
} GpBuild;

/* Running accumulators of the argmax rows and the rows of their c cells. */
typedef struct {
  uint32_t sacc_row;
  uint32_t p_row;
  uint32_t wacc_row;
  uint32_t vacc_row;
  int64_t sacc;
  int64_t p;
  int64_t wacc;
  int64_t vacc;
} GpAcc;

uint32_t gov_proof_rows(uint32_t d_in, uint32_t h, uint32_t pop) {
  if (d_in < 1u || d_in > GA_DIN_MAX || h < 1u || h > GA_H_MAX || pop < 1u || pop > GA_POP_MAX)
    return 0u;
  return pop * (h * (d_in + 4u) + 10u) + 5u;
}

uint32_t gov_proof_public_count(uint32_t d_in, uint32_t pop) {
  if (d_in < 1u || d_in > GA_DIN_MAX || pop < 1u || pop > GA_POP_MAX)
    return 0u;
  return pop * d_in + pop + 4u;
}

/* Field element of a signed integer: negative values map to r - |v|. */
static CirVal gp_val(int64_t v) {
  CirVal mag;
  CirVal out;
  if (v >= 0)
    return cir_val_u64(CIR_FIELD_BN254, (uint64_t)v);
  mag = cir_val_u64(CIR_FIELD_BN254, (uint64_t)(-(v + 1)) + 1u);
  cir_val_neg(CIR_FIELD_BN254, &out, &mag);
  return out;
}

static CirCell gp_cell(CirColKind kind, uint32_t col, uint32_t row) {
  CirCell cell;
  cell.kind = kind;
  cell.col = col;
  cell.row = row;
  return cell;
}

static CirCell gp_adv(uint32_t col, uint32_t row) {
  return gp_cell(CIR_COL_ADVICE, col, row);
}

static CirCell gp_pub(uint32_t idx) {
  return gp_cell(CIR_COL_INSTANCE, 0u, idx);
}

/* Writes one witness row. A row past the static count is not written. */
static uint32_t gp_row(GpBuild *g, int64_t a, int64_t b, int64_t c) {
  uint32_t r = g->row;
  g->row = r + 1u;
  if (r >= g->row_cap) {
    g->ok = 0;
    return 0u;
  }
  g->c->advice[GP_A][r] = gp_val(a);
  g->c->advice[GP_B][r] = gp_val(b);
  g->c->advice[GP_C][r] = gp_val(c);
  return r;
}

static void gp_fixed(GpBuild *g, uint32_t row, uint32_t col, int64_t v) {
  if (row >= g->row_cap || col >= GOV_PROOF_FIXED) {
    g->ok = 0;
    return;
  }
  g->c->fixed[col][row] = gp_val(v);
}

static void gp_copy(GpBuild *g, CirCell a, CirCell b) {
  if (g->copy_count >= g->copy_cap) {
    g->ok = 0;
    return;
  }
  g->copies[g->copy_count].a = a;
  g->copies[g->copy_count].b = b;
  g->copy_count++;
}

/* One q_lin row: c = a + w * b. The a cell is 0 by q_init (q_c = 0) on the
 * first slot, else a copy of the c cell of row PREV. The b cell is a copy of
 * SRC. Returns the row. */
static uint32_t gp_lin(GpBuild *g, int first, uint32_t prev, int64_t acc, int64_t w, int64_t b, CirCell src) {
  uint32_t r = gp_row(g, acc, b, acc + w * b);
  gp_fixed(g, r, GP_Q_LIN, 1);
  gp_fixed(g, r, GP_Q_W, w);
  gp_copy(g, gp_adv(GP_B, r), src);
  if (first)
    gp_fixed(g, r, GP_Q_INIT, 1);
  else
    gp_copy(g, gp_adv(GP_A, r), gp_adv(GP_C, prev));
  return r;
}

/* One q_dec3 row: the 3 limbs of 12 bits of the low 36 bits of D. A negative
 * D gives limbs that do not recompose, so the q_gate row before it fails. */
static void gp_dec3(GpBuild *g, int64_t d) {
  uint64_t u = (uint64_t)d & GP_D_MASK;
  uint32_t r = gp_row(g, (int64_t)(u & GP_LIMB_MASK), (int64_t)((u >> 12) & GP_LIMB_MASK), (int64_t)((u >> 24) & GP_LIMB_MASK));
  gp_fixed(g, r, GP_Q_DEC3, 1);
}

/* Layers 1 and 2 of slot I: h * (d_in + 4) + 1 rows. Returns the row whose a
 * cell holds the score s_i and writes s_i to SCORE_OUT. */
static uint32_t gp_emit_score(GpBuild *g, const GaScorer *sc, const GaResult *res, uint32_t i, int64_t *score_out) {
  uint32_t pos_row[GA_H_MAX];
  int64_t pos_val[GA_H_MAX];
  uint32_t j, k, r;
  int64_t acc;
  for (j = 0; j < sc->h; j++) {
    int64_t pos, neg;
    acc = (int64_t)sc->b1[j];
    for (k = 0; k < sc->d_in; k++) {
      int64_t w = (int64_t)sc->w1[j][k];
      int64_t x = (int64_t)res->x[i][k];
      r = gp_row(g, acc, x, 0);
      gp_fixed(g, r, GP_Q_ACC, 1);
      gp_fixed(g, r, GP_Q_W, w);
      if (k == 0u) {
        gp_fixed(g, r, GP_Q_INIT, 1);
        gp_fixed(g, r, GP_Q_C, acc);
      }
      gp_copy(g, gp_adv(GP_B, r), gp_pub(i * sc->d_in + k));
      acc += w * x;
    }
    pos = acc > 0 ? acc : 0;
    neg = acc < 0 ? -acc : 0;
    pos_row[j] = gp_row(g, acc, pos, neg);
    pos_val[j] = pos;
    gp_fixed(g, pos_row[j], GP_Q_RELU, 1);
    r = gp_row(g, pos & GP_LIMB_MASK, pos >> 12, pos);
    gp_fixed(g, r, GP_Q_DEC2, 1);
    gp_copy(g, gp_adv(GP_C, r), gp_adv(GP_B, pos_row[j]));
    r = gp_row(g, neg & GP_LIMB_MASK, neg >> 12, neg);
    gp_fixed(g, r, GP_Q_DEC2, 1);
    gp_copy(g, gp_adv(GP_C, r), gp_adv(GP_C, pos_row[j]));
  }
  acc = (int64_t)sc->b2;
  for (j = 0; j < sc->h; j++) {
    int64_t w = (int64_t)sc->w2[j];
    r = gp_row(g, acc, pos_val[j], 0);
    gp_fixed(g, r, GP_Q_ACC, 1);
    gp_fixed(g, r, GP_Q_W, w);
    if (j == 0u) {
      gp_fixed(g, r, GP_Q_INIT, 1);
      gp_fixed(g, r, GP_Q_C, acc);
    }
    gp_copy(g, gp_adv(GP_B, r), gp_adv(GP_B, pos_row[j]));
    acc += w * pos_val[j];
  }
  *score_out = acc;
  return gp_row(g, acc, 0, 0);
}

/* The 9 argmax rows of slot I. S_ROW holds s_i in its a cell. */
static void gp_emit_argmax(GpBuild *g, const GaResult *res, uint32_t i, uint32_t s_row, int64_t s, uint32_t pub_v, uint32_t pub_s, GpAcc *acc) {
  int first = i == 0u ? 1 : 0;
  int64_t e = i == res->winner ? 1 : 0;
  int64_t v = (int64_t)res->valid[i];
  int64_t t;
  uint32_t r_mul, r_diff, r_gate, r_u;

  r_mul = gp_row(g, e, s, e * s);
  gp_fixed(g, r_mul, GP_Q_MUL, 1);
  gp_copy(g, gp_adv(GP_B, r_mul), gp_adv(GP_A, s_row));

  acc->sacc_row = gp_lin(g, first, acc->sacc_row, acc->sacc, 1, e * s, gp_adv(GP_C, r_mul));
  acc->sacc += e * s;
  acc->p_row = gp_lin(g, first, acc->p_row, acc->p, 1, e, gp_adv(GP_A, r_mul));
  acc->p += e;
  acc->wacc_row = gp_lin(g, first, acc->wacc_row, acc->wacc, (int64_t)i, e, gp_adv(GP_A, r_mul));
  acc->wacc += (int64_t)i * e;

  r_diff = gp_row(g, res->winner_score, s, acc->p);
  gp_fixed(g, r_diff, GP_Q_DIFF, 1);
  gp_fixed(g, r_diff, GP_Q_C, 1);
  gp_copy(g, gp_adv(GP_A, r_diff), gp_pub(pub_s));
  gp_copy(g, gp_adv(GP_B, r_diff), gp_adv(GP_A, s_row));
  gp_copy(g, gp_adv(GP_C, r_diff), gp_adv(GP_C, acc->p_row));
  t = res->winner_score - s - 1 + acc->p;

  r_gate = gp_row(g, t, v, t * v);
  gp_fixed(g, r_gate, GP_Q_GATE, 1);
  gp_copy(g, gp_adv(GP_B, r_gate), gp_pub(pub_v));
  gp_dec3(g, t * v);

  r_u = gp_row(g, e, v, e * v);
  gp_fixed(g, r_u, GP_Q_MUL, 1);
  gp_copy(g, gp_adv(GP_A, r_u), gp_adv(GP_A, r_mul));
  gp_copy(g, gp_adv(GP_B, r_u), gp_pub(pub_v));

  acc->vacc_row = gp_lin(g, first, acc->vacc_row, acc->vacc, 1, e * v, gp_adv(GP_C, r_u));
  acc->vacc += e * v;
}

/* The 5 tail rows: exactly one winner, the winner is valid (r4_ok), the
 * score is not below the floor; binds the accumulators to the public values. */
static void gp_emit_tail(GpBuild *g, int64_t s_pub, int64_t floor, const GpAcc *acc, uint32_t pub_w, uint32_t pub_s) {
  uint32_t pub_floor = pub_s + 1u;
  uint32_t pub_ok = pub_s + 2u;
  uint32_t r_one, r_ok, r_diff, r_gate;
  int64_t d;

  r_one = gp_row(g, acc->p, 0, 0);
  gp_fixed(g, r_one, GP_Q_ONE, 1);
  gp_copy(g, gp_adv(GP_A, r_one), gp_adv(GP_C, acc->p_row));

  r_ok = gp_row(g, acc->vacc, 0, 0);
  gp_fixed(g, r_ok, GP_Q_ONE, 1);
  gp_copy(g, gp_adv(GP_A, r_ok), gp_adv(GP_C, acc->vacc_row));
  gp_copy(g, gp_adv(GP_A, r_ok), gp_pub(pub_ok));

  r_diff = gp_row(g, s_pub, floor, acc->p);
  gp_fixed(g, r_diff, GP_Q_DIFF, 1);
  gp_fixed(g, r_diff, GP_Q_C, 1);
  gp_copy(g, gp_adv(GP_A, r_diff), gp_pub(pub_s));
  gp_copy(g, gp_adv(GP_B, r_diff), gp_pub(pub_floor));
  gp_copy(g, gp_adv(GP_C, r_diff), gp_adv(GP_A, r_one));
  d = s_pub - floor - 1 + acc->p;

  r_gate = gp_row(g, d, 1, d);
  gp_fixed(g, r_gate, GP_Q_GATE, 1);
  gp_copy(g, gp_adv(GP_B, r_gate), gp_pub(pub_ok));
  gp_dec3(g, d);

  gp_copy(g, gp_adv(GP_C, acc->sacc_row), gp_pub(pub_s));
  gp_copy(g, gp_adv(GP_C, acc->wacc_row), gp_pub(pub_w));
}

/* ---- Constraint expressions ---- */

static CirExpr *gp_node(GpBuild *g, CirExprKind kind) {
  CirExpr *e = arena_alloc(g->arena, sizeof *e);
  if (e == NULL) {
    g->oom = 1;
    return NULL;
  }
  e->kind = kind;
  return e;
}

static const CirExpr *gp_k(GpBuild *g, int64_t v) {
  CirExpr *e = gp_node(g, CIR_EXPR_CONST);
  if (e != NULL)
    e->val = gp_val(v);
  return e;
}

static const CirExpr *gp_q(GpBuild *g, CirColKind ck, uint32_t col, int32_t rot) {
  CirExpr *e = gp_node(g, CIR_EXPR_QUERY);
  if (e != NULL) {
    e->col_kind = ck;
    e->col = col;
    e->rot = rot;
  }
  return e;
}

static const CirExpr *gp_bin(GpBuild *g, CirExprKind kind, const CirExpr *a, const CirExpr *b) {
  CirExpr *e = gp_node(g, kind);
  if (e != NULL) {
    e->a = a;
    e->b = b;
  }
  return e;
}

static const CirExpr *gp_add(GpBuild *g, const CirExpr *a, const CirExpr *b) {
  return gp_bin(g, CIR_EXPR_ADD, a, b);
}

static const CirExpr *gp_mul(GpBuild *g, const CirExpr *a, const CirExpr *b) {
  return gp_bin(g, CIR_EXPR_MUL, a, b);
}

static const CirExpr *gp_sub(GpBuild *g, const CirExpr *a, const CirExpr *b) {
  return gp_add(g, a, gp_bin(g, CIR_EXPR_NEG, b, NULL));
}

static const CirExpr *gp_sel(GpBuild *g, uint32_t col) {
  return gp_q(g, CIR_COL_FIXED, col, 0);
}

/* A gate of N polynomials (1 or 2), each multiplied by the selector SEL. */
static void gp_gate(GpBuild *g, CirGate *gate, const char *name, uint32_t sel, uint32_t n, const CirExpr *p0, const CirExpr *p1) {
  const CirExpr **polys = arena_alloc(g->arena, 2u * sizeof *polys);
  if (polys == NULL) {
    g->oom = 1;
    return;
  }
  polys[0] = gp_mul(g, gp_sel(g, sel), p0);
  polys[1] = n == 2u ? gp_mul(g, gp_sel(g, sel), p1) : NULL;
  gate->name = name;
  gate->polys = polys;
  gate->poly_count = n;
}

/* A lookup of width 1 of INPUT in the 12-bit table. */
static void gp_lookup(GpBuild *g, CirLookup *lk, const char *name, const CirExpr *input) {
  const CirExpr **in = arena_alloc(g->arena, sizeof *in);
  const CirExpr **tb = arena_alloc(g->arena, sizeof *tb);
  if (in == NULL || tb == NULL) {
    g->oom = 1;
    return;
  }
  in[0] = input;
  tb[0] = gp_sel(g, GP_T);
  lk->name = name;
  lk->inputs = in;
  lk->tables = tb;
  lk->width = 1u;
}

static void gp_emit_constraints(GpBuild *g, CirGate *gates, CirLookup *lookups) {
  const CirExpr *a0 = gp_q(g, CIR_COL_ADVICE, GP_A, 0);
  const CirExpr *b0 = gp_q(g, CIR_COL_ADVICE, GP_B, 0);
  const CirExpr *c0 = gp_q(g, CIR_COL_ADVICE, GP_C, 0);
  const CirExpr *a1 = gp_q(g, CIR_COL_ADVICE, GP_A, 1);
  const CirExpr *b1 = gp_q(g, CIR_COL_ADVICE, GP_B, 1);
  const CirExpr *c1 = gp_q(g, CIR_COL_ADVICE, GP_C, 1);
  const CirExpr *qw = gp_sel(g, GP_Q_W);
  const CirExpr *qc = gp_sel(g, GP_Q_C);
  const CirExpr *one = gp_k(g, 1);
  const CirExpr *limb = gp_k(g, GP_LIMB);
  const CirExpr *limb2 = gp_k(g, GP_LIMB2);
  const CirExpr *ab = gp_mul(g, a0, b0);
  const CirExpr *wb = gp_mul(g, qw, b0);
  const CirExpr *dec = gp_add(g, gp_sel(g, GP_Q_DEC2), gp_sel(g, GP_Q_DEC3));
  const CirExpr *limbs3 = gp_add(g, a1, gp_add(g, gp_mul(g, limb, b1), gp_mul(g, limb2, c1)));

  /* a = q_c (start of a chain or of an accumulator). */
  gp_gate(g, &gates[0], "gov.init", GP_Q_INIT, 1u, gp_sub(g, a0, qc), NULL);
  /* a[+1] = a + q_w * b (dot product chain). */
  gp_gate(g, &gates[1], "gov.acc", GP_Q_ACC, 1u, gp_sub(g, a1, gp_add(g, a0, wb)), NULL);
  /* z = pos - neg and pos * neg = 0. */
  gp_gate(g, &gates[2], "gov.relu", GP_Q_RELU, 2u, gp_add(g, gp_sub(g, a0, b0), c0), gp_mul(g, b0, c0));
  /* c = a + 4096 * b. */
  gp_gate(g, &gates[3], "gov.dec2", GP_Q_DEC2, 1u, gp_sub(g, c0, gp_add(g, a0, gp_mul(g, limb, b0))), NULL);
  /* c = a * b and a is boolean. */
  gp_gate(g, &gates[4], "gov.mul", GP_Q_MUL, 2u, gp_sub(g, c0, ab), gp_mul(g, a0, gp_sub(g, a0, one)));
  /* c = a + q_w * b. */
  gp_gate(g, &gates[5], "gov.lin", GP_Q_LIN, 1u, gp_sub(g, c0, gp_add(g, a0, wb)), NULL);
  /* a = 1. */
  gp_gate(g, &gates[6], "gov.one", GP_Q_ONE, 1u, gp_sub(g, a0, one), NULL);
  /* a[+1] = a - b - q_c + c. */
  gp_gate(g, &gates[7], "gov.diff", GP_Q_DIFF, 1u, gp_sub(g, gp_add(g, a1, gp_add(g, b0, qc)), gp_add(g, a0, c0)), NULL);
  /* c = a * b and c = a[+1] + 4096 * b[+1] + 16777216 * c[+1]. */
  gp_gate(g, &gates[8], "gov.gate", GP_Q_GATE, 2u, gp_sub(g, c0, ab), gp_sub(g, c0, limbs3));

  gp_lookup(g, &lookups[0], "gov.limb_a", gp_mul(g, dec, a0));
  gp_lookup(g, &lookups[1], "gov.limb_b", gp_mul(g, dec, b0));
  gp_lookup(g, &lookups[2], "gov.limb_c", gp_mul(g, gp_sel(g, GP_Q_DEC3), c0));
}

/* ---- Static bound and builder ---- */

static int gp_static_check(const GaScorer *scorer, const GaResult *res, int64_t floor, uint32_t rows, Diag *diag) {
  uint32_t i;
  if (rows == 0u || rows > GOV_PROOF_ROWS_MAX)
    return diag_fail(diag, "GOV_PROOF", GP_DEF, "scorer %ux%u with pop %u is over the static proof bound of %u rows",
                     scorer->d_in, scorer->h, res->pop, GOV_PROOF_ROWS_MAX);
  if (res->d_in != scorer->d_in)
    return diag_fail(diag, "GOV_PROOF", GP_DEF, "result features do not match the scorer input size");
  if (floor > GOV_PROOF_FLOOR_MAX || floor < -GOV_PROOF_FLOOR_MAX)
    return diag_fail(diag, "GOV_PROOF", GP_DEF, "floor is out of the range of 2^34");
  if (res->winner_score > GOV_PROOF_FLOOR_MAX || res->winner_score < -GOV_PROOF_FLOOR_MAX)
    return diag_fail(diag, "GOV_PROOF", GP_DEF, "winner score is out of the range of 2^34");
  if (res->winner >= res->pop)
    return diag_fail(diag, "GOV_PROOF", GP_DEF, "winner index %u is out of range %u", res->winner, res->pop);
  for (i = 0; i < res->pop; i++) {
    if (res->valid[i] > 1)
      return diag_fail(diag, "GOV_PROOF", GP_DEF, "validity of slot %u is not a bit", i);
  }
  if (res->winner_valid != 1 || res->valid[res->winner] != 1)
    return diag_fail(diag, "GOV_PROOF", GP_DEF, "the winner is not valid");
  if (res->winner_score < floor)
    return diag_fail(diag, "GOV_PROOF", GP_DEF, "winner score %lld is below the floor %lld",
                     (long long)res->winner_score, (long long)floor);
  return 1;
}

static CirVal **gp_alloc_cols(Arena *arena, uint32_t count, uint32_t rows) {
  CirVal **cols = arena_alloc(arena, (size_t)count * sizeof *cols);
  uint32_t col;
  if (cols == NULL)
    return NULL;
  for (col = 0; col < count; col++) {
    cols[col] = arena_alloc(arena, (size_t)rows * sizeof **cols);
    if (cols[col] == NULL)
      return NULL;
  }
  return cols;
}

int gov_proof_build(const GaScorer *scorer, const GaResult *res, int64_t floor,
                    CirCircuit *out, Arena *arena, Diag *diag) {
  GpBuild g;
  GpAcc acc;
  CirGate *gates;
  CirLookup *lookups;
  uint32_t d_in, h, pop, rows, used, k, full, pubs, pub_v0, pub_w, pub_s, i, j;

  if (scorer == NULL || res == NULL || out == NULL || arena == NULL)
    return diag_fail(diag, "GOV_PROOF", GP_DEF, "invalid proof builder argument");
  d_in = scorer->d_in;
  h = scorer->h;
  pop = res->pop;
  rows = gov_proof_rows(d_in, h, pop);
  if (!gp_static_check(scorer, res, floor, rows, diag))
    return 0;

  used = rows < GOV_PROOF_TABLE_ROWS ? GOV_PROOF_TABLE_ROWS : rows;
  k = GOV_PROOF_K_MIN;
  while (k < CIR_MAX_K && used + CIR_PLONKISH_BLINDING > (1u << k))
    k++;
  full = 1u << k;
  pubs = gov_proof_public_count(d_in, pop);
  pub_v0 = pop * d_in;
  pub_w = pub_v0 + pop;
  pub_s = pub_w + 1u;

  g.c = out;
  g.arena = arena;
  g.copy_count = 0u;
  g.copy_cap = pop * (h * (d_in + 3u) + GP_COPIES_PER_SLOT) + GP_COPIES_TAIL;
  g.row = 0u;
  g.row_cap = rows;
  g.ok = 1;
  g.oom = 0;
  g.copies = arena_alloc(arena, (size_t)g.copy_cap * sizeof *g.copies);
  gates = arena_alloc(arena, GP_GATES * sizeof *gates);
  lookups = arena_alloc(arena, GP_LOOKUPS * sizeof *lookups);
  out->advice = gp_alloc_cols(arena, GOV_PROOF_ADVICE, full);
  out->fixed = gp_alloc_cols(arena, GOV_PROOF_FIXED, full);
  out->instance = gp_alloc_cols(arena, 1u, full);
  if (g.copies == NULL || gates == NULL || lookups == NULL || out->advice == NULL || out->fixed == NULL || out->instance == NULL)
    return diag_fail(diag, "OOM", GP_DEF, "out of memory");

  for (i = 0; i < GOV_PROOF_TABLE_ROWS; i++)
    out->fixed[GP_T][i] = cir_val_u64(CIR_FIELD_BN254, (uint64_t)i);
  for (i = 0; i < pop; i++) {
    for (j = 0; j < d_in; j++)
      out->instance[0][i * d_in + j] = gp_val((int64_t)res->x[i][j]);
    out->instance[0][pub_v0 + i] = gp_val((int64_t)res->valid[i]);
  }
  out->instance[0][pub_w] = gp_val((int64_t)res->winner);
  out->instance[0][pub_s] = gp_val(res->winner_score);
  out->instance[0][pub_s + 1u] = gp_val(floor);
  out->instance[0][pub_s + 2u] = gp_val(1);

  acc.sacc_row = 0u;
  acc.p_row = 0u;
  acc.wacc_row = 0u;
  acc.vacc_row = 0u;
  acc.sacc = 0;
  acc.p = 0;
  acc.wacc = 0;
  acc.vacc = 0;
  for (i = 0; i < pop; i++) {
    int64_t s = 0;
    uint32_t s_row = gp_emit_score(&g, scorer, res, i, &s);
    gp_emit_argmax(&g, res, i, s_row, s, pub_v0 + i, pub_s, &acc);
  }
  gp_emit_tail(&g, res->winner_score, floor, &acc, pub_w, pub_s);
  gp_emit_constraints(&g, gates, lookups);
  if (g.oom)
    return diag_fail(diag, "OOM", GP_DEF, "out of memory");
  if (!g.ok || g.row != rows)
    return diag_fail(diag, "GOV_PROOF", GP_DEF, "proof builder wrote %u rows, the row function gives %u", g.row, rows);

  out->name = GP_DEF;
  out->field = CIR_FIELD_BN254;
  out->mode = CIR_MODE_PLONKISH;
  out->k = k;
  out->rows = full;
  out->used_rows = used;
  out->advice_count = GOV_PROOF_ADVICE;
  out->fixed_count = GOV_PROOF_FIXED;
  out->instance_count = 1u;
  out->public_count = pubs;
  out->advice_names = GP_ADVICE_NAMES;
  out->fixed_names = GP_FIXED_NAMES;
  out->gates = gates;
  out->gate_count = GP_GATES;
  out->copies = g.copies;
  out->copy_count = g.copy_count;
  out->lookups = lookups;
  out->lookup_count = GP_LOOKUPS;
  out->boundaries = NULL;
  out->boundary_count = 0u;
  return 1;
}

int gov_proof_check(const CirCircuit *c, Diag *diag) {
  Diag inner;
  if (c == NULL)
    return diag_fail(diag, "GOV_PROOF", GP_DEF, "invalid proof check argument");
  diag_init(&inner);
  if (cir_check(c, &inner))
    return 1;
  return diag_fail(diag, "GOV_PROOF", c->name, "governance proof circuit is not satisfied: %.400s", inner.msg);
}

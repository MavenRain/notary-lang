/* MPC circuit lowering (plain SPDZ + Bristol Fashion) and in-process E-6
 * MAC / plain checker (S7 U4).
 * C99 and TinyCC safe: no 128-bit integers, exhaustive enum switches. */
#include "mpc.h"

#include <stdlib.h>
#include <string.h>

#include "base/field.h"

#define MPC_MEMO_CAP 16384u
#define MPC_LOWER_DEPTH_MAX 4096u
#define MPC_PI_SCAN_MAX 256u
#define MPC_MAX_BINDERS 256u
#define MPC_BRISTOL_WIRES_MAX (MPC_MAX_BITS + MPC_MAX_BRISTOL_GATES)

/* ---- Field arithmetic helpers (BN254 Fr and Goldilocks F_p) ---- */

static MpcVal mpc_val_zero(void) {
  MpcVal v;
  v.w[0] = 0u;
  v.w[1] = 0u;
  v.w[2] = 0u;
  v.w[3] = 0u;
  return v;
}

static MpcVal mpc_val_one(void) {
  MpcVal v;
  v.w[0] = 1u;
  v.w[1] = 0u;
  v.w[2] = 0u;
  v.w[3] = 0u;
  return v;
}

static int mpc_val_is_zero(const MpcVal *a) {
  return (a->w[0] | a->w[1] | a->w[2] | a->w[3]) == 0u ? 1 : 0;
}

static int mpc_val_eq(const MpcVal *a, const MpcVal *b) {
  return a->w[0] == b->w[0] && a->w[1] == b->w[1] &&
         a->w[2] == b->w[2] && a->w[3] == b->w[3] ? 1 : 0;
}

static int mpc_val_canonical(MpcField field, const MpcVal *a) {
  Fe fe;
  switch (field) {
    case MPC_FIELD_BN254:
      return fr_from_u64x4(&fe, a->w);
    case MPC_FIELD_GOLDILOCKS:
      return a->w[0] < FG_MODULUS && a->w[1] == 0u && a->w[2] == 0u && a->w[3] == 0u ? 1 : 0;
  }
  return 0;
}

static void mpc_val_add(MpcField field, MpcVal *out, const MpcVal *a, const MpcVal *b) {
  Fe fa;
  Fe fb;
  Fe fc;
  MpcVal r = mpc_val_zero();
  switch (field) {
    case MPC_FIELD_BN254:
      (void)fr_from_u64x4(&fa, a->w);
      (void)fr_from_u64x4(&fb, b->w);
      fr_add(&fc, &fa, &fb);
      fr_to_u64x4(r.w, &fc);
      break;
    case MPC_FIELD_GOLDILOCKS:
      r.w[0] = fg_add(a->w[0], b->w[0]);
      break;
  }
  *out = r;
}

static void mpc_val_sub(MpcField field, MpcVal *out, const MpcVal *a, const MpcVal *b) {
  Fe fa;
  Fe fb;
  Fe fc;
  MpcVal r = mpc_val_zero();
  switch (field) {
    case MPC_FIELD_BN254:
      (void)fr_from_u64x4(&fa, a->w);
      (void)fr_from_u64x4(&fb, b->w);
      fr_sub(&fc, &fa, &fb);
      fr_to_u64x4(r.w, &fc);
      break;
    case MPC_FIELD_GOLDILOCKS:
      r.w[0] = fg_sub(a->w[0], b->w[0]);
      break;
  }
  *out = r;
}

static void mpc_val_mul(MpcField field, MpcVal *out, const MpcVal *a, const MpcVal *b) {
  Fe fa;
  Fe fb;
  Fe fc;
  MpcVal r = mpc_val_zero();
  switch (field) {
    case MPC_FIELD_BN254:
      (void)fr_from_u64x4(&fa, a->w);
      (void)fr_from_u64x4(&fb, b->w);
      fr_mul(&fc, &fa, &fb);
      fr_to_u64x4(r.w, &fc);
      break;
    case MPC_FIELD_GOLDILOCKS:
      r.w[0] = fg_mul(a->w[0], b->w[0]);
      break;
  }
  *out = r;
}

/* ---- Plain SPDZ and Bristol Fashion evaluator (u4-design section 2) ---- */

typedef struct {
  MpcVal x[MPC_MAX_PARTIES];
  MpcVal m[MPC_MAX_PARTIES];
  uint8_t bad;
} MpcGateVal;

static void mpc_eval_bristol(const MpcBristol *b, const char *bits, uint8_t *wires) {
  uint32_t i;
  for (i = 0u; i < b->bit_count; i++)
    wires[i] = (uint8_t)(bits[i] - '0');
  for (i = 0u; i < b->gate_count; i++) {
    const MpcBristolGate *g = &b->gates[i];
    uint8_t out_b = 0u;
    switch (g->op) {
      case MPC_BR_XOR:
        out_b = (uint8_t)(wires[g->in_a] ^ wires[g->in_b]);
        break;
      case MPC_BR_AND:
        out_b = (uint8_t)(wires[g->in_a] & wires[g->in_b]);
        break;
      case MPC_BR_INV:
        out_b = (uint8_t)(1u - wires[g->in_a]);
        break;
      case MPC_BR_EQW:
        out_b = wires[g->in_a];
        break;
      case MPC_BR_EQ:
        out_b = (uint8_t)g->in_a;
        break;
    }
    wires[b->bit_count + i] = out_b;
  }
}

static void mpc_eval_row(const MpcCircuit *c, const MpcWitnessRow *row,
                         MpcGateVal *vals, uint8_t *br_wires,
                         MpcVal *mac_out, uint8_t *out_abort, MpcVal *out_val) {
  MpcField f = c->field;
  uint32_t n = c->n;
  MpcVal alpha = mpc_val_zero();
  MpcVal one = mpc_val_one();
  uint32_t mac_pos = 0u;
  uint32_t i;
  uint32_t p;

  for (p = 0u; p < n; p++)
    mpc_val_add(f, &alpha, &alpha, &row->key[p]);

  if (c->has_bristol)
    mpc_eval_bristol(&c->bristol, row->bits, br_wires);

  for (i = 0u; i < c->gate_count; i++) {
    const MpcGate *g = &c->gates[i];
    MpcGateVal *dst = &vals[i];
    switch (g->op) {
      case MPC_GATE_INPUT: {
        const MpcShareParts *sh = &row->shares[g->input];
        for (p = 0u; p < n; p++) {
          dst->x[p] = sh->x[p];
          dst->m[p] = sh->m[p];
        }
        dst->bad = 0u;
        break;
      }
      case MPC_GATE_ADD: {
        const MpcGateVal *a = &vals[g->args[0]];
        const MpcGateVal *b = &vals[g->args[1]];
        for (p = 0u; p < n; p++) {
          mpc_val_add(f, &dst->x[p], &a->x[p], &b->x[p]);
          mpc_val_add(f, &dst->m[p], &a->m[p], &b->m[p]);
        }
        dst->bad = (uint8_t)(a->bad | b->bad);
        break;
      }
      case MPC_GATE_SUB: {
        const MpcGateVal *a = &vals[g->args[0]];
        const MpcGateVal *b = &vals[g->args[1]];
        for (p = 0u; p < n; p++) {
          mpc_val_sub(f, &dst->x[p], &a->x[p], &b->x[p]);
          mpc_val_sub(f, &dst->m[p], &a->m[p], &b->m[p]);
        }
        dst->bad = (uint8_t)(a->bad | b->bad);
        break;
      }
      case MPC_GATE_SCALE: {
        const MpcGateVal *a = &vals[g->args[0]];
        for (p = 0u; p < n; p++) {
          mpc_val_mul(f, &dst->x[p], &g->k, &a->x[p]);
          mpc_val_mul(f, &dst->m[p], &g->k, &a->m[p]);
        }
        dst->bad = a->bad;
        break;
      }
      case MPC_GATE_MUL: {
        const MpcGateVal *sx = &vals[g->args[0]];
        const MpcGateVal *sy = &vals[g->args[1]];
        const MpcShareParts *ta = &row->triples[g->triple].sh[0];
        const MpcShareParts *tb = &row->triples[g->triple].sh[1];
        const MpcShareParts *tc = &row->triples[g->triple].sh[2];
        MpcVal d = mpc_val_zero();
        MpcVal e = mpc_val_zero();
        MpcVal md = mpc_val_zero();
        MpcVal me = mpc_val_zero();
        MpcVal de;
        MpcVal ad;
        MpcVal ae;
        MpcVal rd;
        MpcVal re;
        for (p = 0u; p < n; p++) {
          MpcVal t;
          mpc_val_sub(f, &t, &sx->x[p], &ta->x[p]);
          mpc_val_add(f, &d, &d, &t);
          mpc_val_sub(f, &t, &sy->x[p], &tb->x[p]);
          mpc_val_add(f, &e, &e, &t);
          mpc_val_sub(f, &t, &sx->m[p], &ta->m[p]);
          mpc_val_add(f, &md, &md, &t);
          mpc_val_sub(f, &t, &sy->m[p], &tb->m[p]);
          mpc_val_add(f, &me, &me, &t);
        }
        mpc_val_mul(f, &de, &d, &e);
        for (p = 0u; p < n; p++) {
          MpcVal db;
          MpcVal ea;
          MpcVal dmb;
          MpcVal ema;
          MpcVal ade;
          MpcVal tmp;
          mpc_val_mul(f, &db, &d, &tb->x[p]);
          mpc_val_mul(f, &ea, &e, &ta->x[p]);
          mpc_val_add(f, &tmp, &db, &ea);
          mpc_val_add(f, &dst->x[p], &tc->x[p], &tmp);
          if (p == 0u)
            mpc_val_add(f, &dst->x[p], &dst->x[p], &de);

          mpc_val_mul(f, &dmb, &d, &tb->m[p]);
          mpc_val_mul(f, &ema, &e, &ta->m[p]);
          mpc_val_mul(f, &ade, &row->key[p], &de);
          mpc_val_add(f, &tmp, &dmb, &ema);
          mpc_val_add(f, &tmp, &tc->m[p], &tmp);
          mpc_val_add(f, &dst->m[p], &tmp, &ade);
        }
        mpc_val_mul(f, &ad, &alpha, &d);
        mpc_val_sub(f, &rd, &md, &ad);
        mpc_val_mul(f, &ae, &alpha, &e);
        mpc_val_sub(f, &re, &me, &ae);
        mac_out[mac_pos++] = rd;
        mac_out[mac_pos++] = re;
        dst->bad = (uint8_t)(sx->bad | sy->bad |
                             (!mpc_val_is_zero(&rd) ? 1u : 0u) |
                             (!mpc_val_is_zero(&re) ? 1u : 0u));
        break;
      }
      case MPC_GATE_CORRUPT: {
        const MpcGateVal *a = &vals[g->args[0]];
        *dst = *a;
        mpc_val_add(f, &dst->m[0], &dst->m[0], &one);
        break;
      }
      case MPC_GATE_SELECT: {
        uint32_t widx = c->bristol.wire_count - c->bristol.out_count + g->wire;
        uint8_t bit = br_wires[widx];
        *dst = bit ? vals[g->args[0]] : vals[g->args[1]];
        break;
      }
    }
  }

  {
    const MpcGateVal *ov = &vals[c->output];
    MpcVal v = mpc_val_zero();
    MpcVal ms = mpc_val_zero();
    MpcVal av;
    MpcVal r;
    for (p = 0u; p < n; p++) {
      mpc_val_add(f, &v, &v, &ov->x[p]);
      mpc_val_add(f, &ms, &ms, &ov->m[p]);
    }
    mpc_val_mul(f, &av, &alpha, &v);
    mpc_val_sub(f, &r, &ms, &av);
    mac_out[mac_pos++] = r;
    if (ov->bad != 0u || !mpc_val_is_zero(&r)) {
      *out_abort = 1u;
      *out_val = mpc_val_zero();
    } else {
      *out_abort = 0u;
      *out_val = v;
    }
  }
}

/* ---- In-process check (u4-design section 3, public for U5) ---- */

static int mpc_bit_str_ok(const char *s, uint32_t len, uint32_t want_len) {
  uint32_t i;
  if (len != want_len)
    return 0;
  for (i = 0u; i < want_len; i++) {
    if (s[i] != '0' && s[i] != '1')
      return 0;
  }
  return s[want_len] == '\0';
}

static int mpc_check_share_vals(const MpcCircuit *c, uint32_t r, const char *what,
                                const MpcShareParts *sh, Diag *diag) {
  uint32_t p;
  for (p = 0u; p < c->n; p++) {
    if (!mpc_val_canonical(c->field, &sh->x[p]))
      return diag_fail(diag, "MPC_CHECK", c->name, "witness[%u]: %s.x[%u] >= p",
                       (unsigned)r, what, (unsigned)p);
    if (!mpc_val_canonical(c->field, &sh->m[p]))
      return diag_fail(diag, "MPC_CHECK", c->name, "witness[%u]: %s.m[%u] >= p",
                       (unsigned)r, what, (unsigned)p);
  }
  return 1;
}

int mpc_check(const MpcCircuit *c, Diag *diag) {
  uint8_t used_share[MPC_MAX_SHARES];
  uint8_t used_triple[MPC_MAX_TRIPLES];
  uint32_t mul_count = 0u;
  uint32_t select_count = 0u;
  uint32_t i;
  uint32_t r;
  MpcGateVal *vals = NULL;
  MpcVal *mac_buf = NULL;
  uint8_t *br_wires = NULL;

  if (c == NULL)
    return diag_fail(diag, "MPC_CHECK", NULL, "null MPC circuit");

  /* 1. Parties (MPC_PARTIES) */
  if (c->n < MPC_MIN_PARTIES || c->n > MPC_MAX_PARTIES)
    return diag_fail(diag, "MPC_PARTIES", c->name, "party count %u not in %u..%u",
                     (unsigned)c->n, (unsigned)MPC_MIN_PARTIES, (unsigned)MPC_MAX_PARTIES);
  if (c->witness != NULL && c->witness_count <= MPC_MAX_WITNESS) {
    for (r = 0u; r < c->witness_count; r++) {
      const MpcWitnessRow *row = &c->witness[r];
      uint32_t j;
      if (row->key_len != c->n)
        return diag_fail(diag, "MPC_PARTIES", c->name, "witness[%u]: key length %u != n (%u)",
                         (unsigned)r, (unsigned)row->key_len, (unsigned)c->n);
      if (row->shares != NULL && row->share_count <= MPC_MAX_SHARES) {
        for (j = 0u; j < row->share_count; j++) {
          if (row->shares[j].x_len != c->n || row->shares[j].m_len != c->n)
            return diag_fail(diag, "MPC_PARTIES", c->name,
                             "witness[%u]: share[%u] party length != n (%u)",
                             (unsigned)r, (unsigned)j, (unsigned)c->n);
        }
      }
      if (row->triples != NULL && row->triple_count <= MPC_MAX_TRIPLES) {
        for (j = 0u; j < row->triple_count; j++) {
          unsigned k;
          for (k = 0u; k < 3u; k++) {
            if (row->triples[j].sh[k].x_len != c->n || row->triples[j].sh[k].m_len != c->n)
              return diag_fail(diag, "MPC_PARTIES", c->name,
                               "witness[%u]: triple[%u][%u] party length != n (%u)",
                               (unsigned)r, (unsigned)j, k, (unsigned)c->n);
          }
        }
      }
    }
  }

  /* 2. Structure (MPC_CHECK) */
  if (c->shares > MPC_MAX_SHARES)
    return diag_fail(diag, "MPC_CHECK", c->name, "share count exceeds %u", MPC_MAX_SHARES);
  if (c->triples > MPC_MAX_TRIPLES)
    return diag_fail(diag, "MPC_CHECK", c->name, "triple count exceeds %u", MPC_MAX_TRIPLES);
  if (c->bits > MPC_MAX_BITS)
    return diag_fail(diag, "MPC_CHECK", c->name, "bit count exceeds %u", MPC_MAX_BITS);
  if (c->gate_count == 0u || c->gate_count > MPC_MAX_GATES || c->gates == NULL)
    return diag_fail(diag, "MPC_CHECK", c->name, "gate count must be 1..%u", MPC_MAX_GATES);
  if (c->witness_count == 0u || c->witness_count > MPC_MAX_WITNESS || c->witness == NULL)
    return diag_fail(diag, "MPC_CHECK", c->name, "witness count must be 1..%u", MPC_MAX_WITNESS);

  memset(used_share, 0, sizeof used_share);
  memset(used_triple, 0, sizeof used_triple);
  for (i = 0u; i < c->gate_count; i++) {
    const MpcGate *g = &c->gates[i];
    switch (g->op) {
      case MPC_GATE_INPUT:
        if (g->input >= c->shares)
          return diag_fail(diag, "MPC_CHECK", c->name, "gate %u: input index %u out of range",
                           (unsigned)i, (unsigned)g->input);
        if (used_share[g->input])
          return diag_fail(diag, "MPC_CHECK", c->name, "gate %u: duplicate input index %u",
                           (unsigned)i, (unsigned)g->input);
        used_share[g->input] = 1u;
        break;
      case MPC_GATE_ADD:
      case MPC_GATE_SUB:
        if (g->args[0] >= i || g->args[1] >= i)
          return diag_fail(diag, "MPC_CHECK", c->name, "gate %u: arg ref out of range", (unsigned)i);
        break;
      case MPC_GATE_SCALE:
        if (!mpc_val_canonical(c->field, &g->k))
          return diag_fail(diag, "MPC_CHECK", c->name, "gate %u: scale k >= p", (unsigned)i);
        if (g->args[0] >= i)
          return diag_fail(diag, "MPC_CHECK", c->name, "gate %u: arg ref out of range", (unsigned)i);
        break;
      case MPC_GATE_MUL:
        if (g->triple >= c->triples)
          return diag_fail(diag, "MPC_CHECK", c->name, "gate %u: triple index %u out of range",
                           (unsigned)i, (unsigned)g->triple);
        if (used_triple[g->triple])
          return diag_fail(diag, "MPC_CHECK", c->name, "gate %u: triple %u already used",
                           (unsigned)i, (unsigned)g->triple);
        used_triple[g->triple] = 1u;
        if (g->args[0] >= i || g->args[1] >= i)
          return diag_fail(diag, "MPC_CHECK", c->name, "gate %u: arg ref out of range", (unsigned)i);
        mul_count++;
        break;
      case MPC_GATE_CORRUPT:
        if (g->args[0] >= i)
          return diag_fail(diag, "MPC_CHECK", c->name, "gate %u: arg ref out of range", (unsigned)i);
        break;
      case MPC_GATE_SELECT:
        if (g->args[0] >= i || g->args[1] >= i)
          return diag_fail(diag, "MPC_CHECK", c->name, "gate %u: arg ref out of range", (unsigned)i);
        select_count++;
        break;
    }
  }

  if (c->output >= c->gate_count)
    return diag_fail(diag, "MPC_CHECK", c->name, "output gate %u out of range", (unsigned)c->output);

  for (r = 0u; r < c->witness_count; r++) {
    const MpcWitnessRow *row = &c->witness[r];
    uint32_t j;
    uint32_t p;
    if (row->share_count != c->shares || (c->shares > 0u && row->shares == NULL))
      return diag_fail(diag, "MPC_CHECK", c->name, "witness[%u]: share count mismatch", (unsigned)r);
    if (row->triple_count != c->triples || (c->triples > 0u && row->triples == NULL))
      return diag_fail(diag, "MPC_CHECK", c->name, "witness[%u]: triple count mismatch", (unsigned)r);
    if (!mpc_bit_str_ok(row->bits, row->bits_len, c->bits))
      return diag_fail(diag, "MPC_CHECK", c->name, "witness[%u]: bad bits string", (unsigned)r);
    if (row->mac_count != 2u * mul_count + 1u || row->mac == NULL)
      return diag_fail(diag, "MPC_CHECK", c->name, "witness[%u]: mac length mismatch", (unsigned)r);
    for (p = 0u; p < c->n; p++) {
      if (!mpc_val_canonical(c->field, &row->key[p]))
        return diag_fail(diag, "MPC_CHECK", c->name, "witness[%u]: key[%u] >= p",
                         (unsigned)r, (unsigned)p);
    }
    for (j = 0u; j < row->share_count; j++) {
      if (!mpc_check_share_vals(c, r, "share", &row->shares[j], diag))
        return 0;
    }
    for (j = 0u; j < row->triple_count; j++) {
      unsigned k;
      for (k = 0u; k < 3u; k++) {
        if (!mpc_check_share_vals(c, r, "triple", &row->triples[j].sh[k], diag))
          return 0;
      }
    }
    for (j = 0u; j < row->mac_count; j++) {
      if (!mpc_val_canonical(c->field, &row->mac[j]))
        return diag_fail(diag, "MPC_CHECK", c->name, "witness[%u]: mac[%u] >= p",
                         (unsigned)r, (unsigned)j);
    }
    if (row->out_ok && !mpc_val_canonical(c->field, &row->out_val))
      return diag_fail(diag, "MPC_CHECK", c->name, "witness[%u]: out.value >= p", (unsigned)r);
  }

  /* 3. Bristol (MPC_CHECK, message starts with "bristol") */
  if (c->bits == 0u) {
    if (c->has_bristol)
      return diag_fail(diag, "MPC_CHECK", c->name, "bristol: section not allowed when bits is 0");
    if (select_count > 0u)
      return diag_fail(diag, "MPC_CHECK", c->name, "bristol: select gate present without bristol section");
  } else {
    const MpcBristol *b = &c->bristol;
    if (!c->has_bristol)
      return diag_fail(diag, "MPC_CHECK", c->name, "bristol: missing section when bits > 0");
    if (select_count == 0u)
      return diag_fail(diag, "MPC_CHECK", c->name, "bristol: section requires at least 1 select gate");
    if (b->gate_count == 0u || b->gate_count > MPC_MAX_BRISTOL_GATES || b->gates == NULL)
      return diag_fail(diag, "MPC_CHECK", c->name, "bristol: gate count must be 1..%u",
                       MPC_MAX_BRISTOL_GATES);
    if (b->bit_count != c->bits)
      return diag_fail(diag, "MPC_CHECK", c->name, "bristol: bit count %u != %u",
                       (unsigned)b->bit_count, (unsigned)c->bits);
    if (b->out_count < 1u || b->out_count > b->gate_count)
      return diag_fail(diag, "MPC_CHECK", c->name, "bristol: output count %u out of range",
                       (unsigned)b->out_count);
    if (b->wire_count != b->bit_count + b->gate_count)
      return diag_fail(diag, "MPC_CHECK", c->name, "bristol: wire count %u != B + G (%u)",
                       (unsigned)b->wire_count, (unsigned)(b->bit_count + b->gate_count));
    for (i = 0u; i < b->gate_count; i++) {
      const MpcBristolGate *bg = &b->gates[i];
      uint32_t want_out = b->bit_count + i;
      if (bg->out_wire != want_out)
        return diag_fail(diag, "MPC_CHECK", c->name, "bristol: gate %u writes wire %u, expected %u",
                         (unsigned)i, (unsigned)bg->out_wire, (unsigned)want_out);
      switch (bg->op) {
        case MPC_BR_XOR:
        case MPC_BR_AND:
          if (bg->in_a >= want_out || bg->in_b >= want_out)
            return diag_fail(diag, "MPC_CHECK", c->name, "bristol: gate %u reads unwritten wire",
                             (unsigned)i);
          break;
        case MPC_BR_INV:
        case MPC_BR_EQW:
          if (bg->in_a >= want_out)
            return diag_fail(diag, "MPC_CHECK", c->name, "bristol: gate %u reads unwritten wire %u",
                             (unsigned)i, (unsigned)bg->in_a);
          break;
        case MPC_BR_EQ:
          if (bg->in_a > 1u)
            return diag_fail(diag, "MPC_CHECK", c->name, "bristol: gate %u: EQ constant %u > 1",
                             (unsigned)i, (unsigned)bg->in_a);
          break;
      }
    }
    for (i = 0u; i < c->gate_count; i++) {
      if (c->gates[i].op == MPC_GATE_SELECT && c->gates[i].wire >= b->out_count)
        return diag_fail(diag, "MPC_CHECK", c->name, "bristol: gate %u: select wire %u >= O (%u)",
                         (unsigned)i, (unsigned)c->gates[i].wire, (unsigned)b->out_count);
    }
  }

  /* 4. Plain agreement (MPC_CHECK): mac first, then out */
  vals = malloc((size_t)c->gate_count * sizeof *vals);
  mac_buf = malloc((size_t)(2u * mul_count + 1u) * sizeof *mac_buf);
  if (c->has_bristol)
    br_wires = malloc((size_t)c->bristol.wire_count * sizeof *br_wires);
  if (vals == NULL || mac_buf == NULL || (c->has_bristol && br_wires == NULL)) {
    free(vals);
    free(mac_buf);
    free(br_wires);
    return diag_fail(diag, "OOM", c->name, "out of memory");
  }

  for (r = 0u; r < c->witness_count; r++) {
    const MpcWitnessRow *row = &c->witness[r];
    uint8_t got_abort = 0u;
    MpcVal got_val = mpc_val_zero();
    uint32_t k;
    mpc_eval_row(c, row, vals, br_wires, mac_buf, &got_abort, &got_val);
    for (k = 0u; k < row->mac_count; k++) {
      if (!mpc_val_eq(&mac_buf[k], &row->mac[k])) {
        free(vals);
        free(mac_buf);
        free(br_wires);
        return diag_fail(diag, "MPC_CHECK", c->name,
                         "witness[%u]: mac[%u] disagrees with plain SPDZ eval",
                         (unsigned)r, (unsigned)k);
      }
    }
    if (got_abort) {
      if (row->out_ok) {
        free(vals);
        free(mac_buf);
        free(br_wires);
        return diag_fail(diag, "MPC_CHECK", c->name,
                         "witness[%u]: plain SPDZ eval gives abort, witness says ok", (unsigned)r);
      }
    } else {
      if (!row->out_ok || !mpc_val_eq(&got_val, &row->out_val)) {
        free(vals);
        free(mac_buf);
        free(br_wires);
        return diag_fail(diag, "MPC_CHECK", c->name,
                         "witness[%u]: plain SPDZ eval out disagrees with witness", (unsigned)r);
      }
    }
  }

  free(vals);
  free(mac_buf);
  free(br_wires);
  return 1;
}

/* ---- Lowering from evaluated stuck Values (u4-design section 1) ---- */

typedef enum {
  MPC_BIND_KEY,
  MPC_BIND_TRIPLE,
  MPC_BIND_SHARE,
  MPC_BIND_BOOL
} MpcBindKind;

typedef struct {
  MpcBindKind kind;
  uint32_t rank; /* share/triple/bit index within its class */
  uint32_t n;    /* party count for KEY/TRIPLE/SHARE */
} MpcBinder;

typedef struct {
  const Value *key;
  uint32_t idx;
  uint8_t is_bool;
} MpcMemoEntry;

typedef struct {
  Machine *m;
  const char *name;
  Op pid;
  MpcField field;
  uint32_t n;
  MpcBinder binders[MPC_MAX_BINDERS];
  uint32_t binder_count;
  uint32_t key_var;
  uint32_t share_count;
  uint32_t triple_count;
  uint32_t bit_count;
  int32_t input_gate[MPC_MAX_SHARES];
  uint8_t used_triple[MPC_MAX_TRIPLES];
  MpcGate gates[MPC_MAX_GATES];
  uint32_t gate_count;
  uint32_t mul_count;
  MpcBristolGate br_gates[MPC_MAX_BRISTOL_GATES];
  uint32_t br_gate_count;
  uint32_t br_out_src[MPC_MAX_BRISTOL_GATES];
  uint32_t br_out_count;
  MpcMemoEntry memo[MPC_MEMO_CAP];
  uint32_t depth;
} MpcLower;

static size_t mpc_ptr_hash(const Value *p) {
  uintptr_t x = (uintptr_t)p;
  x ^= x >> 17;
  x *= (uintptr_t)0x9E3779B9u;
  x ^= x >> 13;
  return (size_t)(x & (MPC_MEMO_CAP - 1u));
}

static int mpc_memo_get(const MpcLower *l, const Value *key, uint32_t *out_idx, uint8_t *out_bool) {
  size_t slot = mpc_ptr_hash(key);
  size_t step;
  for (step = 0u; step < MPC_MEMO_CAP; step++) {
    const MpcMemoEntry *e = &l->memo[(slot + step) & (MPC_MEMO_CAP - 1u)];
    if (e->key == NULL)
      return 0;
    if (e->key == key) {
      *out_idx = e->idx;
      *out_bool = e->is_bool;
      return 1;
    }
  }
  return 0;
}

static void mpc_memo_put(MpcLower *l, const Value *key, uint32_t idx, uint8_t is_bool) {
  size_t slot = mpc_ptr_hash(key);
  size_t step;
  for (step = 0u; step < MPC_MEMO_CAP; step++) {
    MpcMemoEntry *e = &l->memo[(slot + step) & (MPC_MEMO_CAP - 1u)];
    if (e->key == NULL || e->key == key) {
      e->key = key;
      e->idx = idx;
      e->is_bool = is_bool;
      return;
    }
  }
}

static int mpc_read_f_val(Op pid, MpcField field, const Value *v, MpcVal *out) {
  MpcVal val = mpc_val_zero();
  unsigned i;
  if (!val_is(v, OP_F_VAL) || v->argc != 5u || !val_is(v->args[0], pid))
    return 0;
  for (i = 0u; i < 4u; i++) {
    if (v->args[1u + i]->kind != VAL_NAT)
      return 0;
    val.w[i] = v->args[1u + i]->nat;
  }
  if (!mpc_val_canonical(field, &val))
    return 0;
  *out = val;
  return 1;
}

static int mpc_emit_gate(MpcLower *l, const MpcGate *g, uint32_t *out_idx) {
  if (l->gate_count >= MPC_MAX_GATES)
    return diag_fail(l->m->diag, "MPC_LOWER", l->name, "MPC circuit exceeds %u gates", MPC_MAX_GATES);
  l->gates[l->gate_count] = *g;
  *out_idx = l->gate_count;
  l->gate_count++;
  return 1;
}

static int mpc_emit_br(MpcLower *l, MpcBristolOp op, uint32_t in_a, uint32_t in_b, uint32_t *out_wire) {
  uint32_t wire;
  if (l->br_gate_count >= MPC_MAX_BRISTOL_GATES)
    return diag_fail(l->m->diag, "MPC_LOWER", l->name, "Bristol circuit exceeds %u gates",
                     MPC_MAX_BRISTOL_GATES);
  wire = l->bit_count + l->br_gate_count;
  l->br_gates[l->br_gate_count].op = op;
  l->br_gates[l->br_gate_count].in_a = in_a;
  l->br_gates[l->br_gate_count].in_b = in_b;
  l->br_gates[l->br_gate_count].out_wire = wire;
  l->br_gate_count++;
  *out_wire = wire;
  return 1;
}

static int mpc_lower_bool(MpcLower *l, const Value *v, uint32_t *out_wire) {
  uint32_t wire = 0u;
  uint8_t is_bool = 0u;
  if (v == NULL)
    return l->m->diag->set ? 0 : diag_fail(l->m->diag, "OOM", l->name, "out of memory");
  if (l->depth >= MPC_LOWER_DEPTH_MAX)
    return diag_fail(l->m->diag, "MPC_LOWER", l->name, "MPC term exceeds depth %u", MPC_LOWER_DEPTH_MAX);
  if (mpc_memo_get(l, v, &wire, &is_bool)) {
    if (!is_bool)
      return diag_fail(l->m->diag, "MPC_LOWER", l->name, "expected a Bool value, found a Share gate");
    *out_wire = wire;
    return 1;
  }
  if (v->kind == VAL_VAR) {
    if (v->nat >= (uint64_t)l->binder_count || l->binders[v->nat].kind != MPC_BIND_BOOL)
      return diag_fail(l->m->diag, "MPC_LOWER", l->name, "unexpected variable in Bool position");
    wire = l->binders[v->nat].rank;
    mpc_memo_put(l, v, wire, 1u);
    *out_wire = wire;
    return 1;
  }
  if (val_is(v, OP_TRUE) && v->argc == 0u) {
    if (!mpc_emit_br(l, MPC_BR_EQ, 1u, 0u, &wire))
      return 0;
    mpc_memo_put(l, v, wire, 1u);
    *out_wire = wire;
    return 1;
  }
  if (val_is(v, OP_FALSE) && v->argc == 0u) {
    if (!mpc_emit_br(l, MPC_BR_EQ, 0u, 0u, &wire))
      return 0;
    mpc_memo_put(l, v, wire, 1u);
    *out_wire = wire;
    return 1;
  }
  if (v->kind == VAL_STUCK) {
    if (v->op == OP_BOOL_NOT && v->argc == 1u) {
      uint32_t a0 = 0u;
      l->depth++;
      if (!mpc_lower_bool(l, v->args[0], &a0)) {
        l->depth--;
        return 0;
      }
      l->depth--;
      if (!mpc_emit_br(l, MPC_BR_INV, a0, 0u, &wire))
        return 0;
      mpc_memo_put(l, v, wire, 1u);
      *out_wire = wire;
      return 1;
    }
    if ((v->op == OP_BOOL_AND || v->op == OP_BOOL_XOR) && v->argc == 2u) {
      uint32_t a0 = 0u;
      uint32_t a1 = 0u;
      l->depth++;
      if (!mpc_lower_bool(l, v->args[0], &a0) || !mpc_lower_bool(l, v->args[1], &a1)) {
        l->depth--;
        return 0;
      }
      l->depth--;
      if (!mpc_emit_br(l, v->op == OP_BOOL_AND ? MPC_BR_AND : MPC_BR_XOR, a0, a1, &wire))
        return 0;
      mpc_memo_put(l, v, wire, 1u);
      *out_wire = wire;
      return 1;
    }
    if (v->op == OP_BOOL_OR && v->argc == 2u) {
      uint32_t a0 = 0u;
      uint32_t a1 = 0u;
      uint32_t wx = 0u;
      uint32_t wa = 0u;
      l->depth++;
      if (!mpc_lower_bool(l, v->args[0], &a0) || !mpc_lower_bool(l, v->args[1], &a1)) {
        l->depth--;
        return 0;
      }
      l->depth--;
      if (!mpc_emit_br(l, MPC_BR_XOR, a0, a1, &wx) ||
          !mpc_emit_br(l, MPC_BR_AND, a0, a1, &wa) ||
          !mpc_emit_br(l, MPC_BR_XOR, wx, wa, &wire))
        return 0;
      mpc_memo_put(l, v, wire, 1u);
      *out_wire = wire;
      return 1;
    }
    if (v->op == OP_BOOL_EQ && v->argc == 2u) {
      uint32_t a0 = 0u;
      uint32_t a1 = 0u;
      uint32_t wx = 0u;
      l->depth++;
      if (!mpc_lower_bool(l, v->args[0], &a0) || !mpc_lower_bool(l, v->args[1], &a1)) {
        l->depth--;
        return 0;
      }
      l->depth--;
      if (!mpc_emit_br(l, MPC_BR_XOR, a0, a1, &wx) ||
          !mpc_emit_br(l, MPC_BR_INV, wx, 0u, &wire))
        return 0;
      mpc_memo_put(l, v, wire, 1u);
      *out_wire = wire;
      return 1;
    }
    if (v->op == OP_BOOL_IF && v->argc == 3u) {
      uint32_t wc = 0u;
      uint32_t wt = 0u;
      uint32_t we = 0u;
      uint32_t w1 = 0u;
      uint32_t w2 = 0u;
      l->depth++;
      if (!mpc_lower_bool(l, v->args[0], &wc) ||
          !mpc_lower_bool(l, v->args[1], &wt) ||
          !mpc_lower_bool(l, v->args[2], &we)) {
        l->depth--;
        return 0;
      }
      l->depth--;
      /* XOR(e, AND(c, XOR(t, e))) */
      if (!mpc_emit_br(l, MPC_BR_XOR, wt, we, &w1) ||
          !mpc_emit_br(l, MPC_BR_AND, wc, w1, &w2) ||
          !mpc_emit_br(l, MPC_BR_XOR, we, w2, &wire))
        return 0;
      mpc_memo_put(l, v, wire, 1u);
      *out_wire = wire;
      return 1;
    }
    return diag_fail(l->m->diag, "MPC_LOWER", l->name, "unsupported stuck Bool op '%s' in MPC circuit",
                     op_name(l->m, v->op, v->inst, v->field));
  }
  return diag_fail(l->m->diag, "MPC_LOWER", l->name, "unsupported Bool value in MPC circuit");
}

static int mpc_add_br_output(MpcLower *l, uint32_t src_wire, uint32_t *out_slot) {
  uint32_t i;
  for (i = 0u; i < l->br_out_count; i++) {
    if (l->br_out_src[i] == src_wire) {
      *out_slot = i;
      return 1;
    }
  }
  if (l->br_out_count >= MPC_MAX_BRISTOL_GATES)
    return diag_fail(l->m->diag, "MPC_LOWER", l->name, "Bristol circuit exceeds %u outputs",
                     MPC_MAX_BRISTOL_GATES);
  *out_slot = l->br_out_count;
  l->br_out_src[l->br_out_count++] = src_wire;
  return 1;
}

static int mpc_op_matches_ctx(const MpcLower *l, const Value *v) {
  return v->argc >= 2u && val_is(v->args[0], l->pid) &&
         v->args[1]->kind == VAL_NAT && v->args[1]->nat == (uint64_t)l->n;
}

static int mpc_lower_share(MpcLower *l, const Value *v, uint32_t *out_idx) {
  uint32_t idx = 0u;
  uint8_t is_bool = 0u;
  MpcGate g;
  if (v == NULL)
    return l->m->diag->set ? 0 : diag_fail(l->m->diag, "OOM", l->name, "out of memory");
  if (l->depth >= MPC_LOWER_DEPTH_MAX)
    return diag_fail(l->m->diag, "MPC_LOWER", l->name, "MPC term exceeds depth %u", MPC_LOWER_DEPTH_MAX);
  if (mpc_memo_get(l, v, &idx, &is_bool)) {
    if (is_bool)
      return diag_fail(l->m->diag, "MPC_LOWER", l->name, "expected a Share value, found a Bool wire");
    *out_idx = idx;
    return 1;
  }
  memset(&g, 0, sizeof g);
  if (v->kind == VAL_VAR) {
    uint32_t s_idx;
    if (v->nat >= (uint64_t)l->binder_count || l->binders[v->nat].kind != MPC_BIND_SHARE)
      return diag_fail(l->m->diag, "MPC_LOWER", l->name, "unexpected variable in Share position");
    s_idx = l->binders[v->nat].rank;
    if (l->input_gate[s_idx] >= 0) {
      *out_idx = (uint32_t)l->input_gate[s_idx];
      return 1;
    }
    g.op = MPC_GATE_INPUT;
    g.input = s_idx;
    if (!mpc_emit_gate(l, &g, &idx))
      return 0;
    l->input_gate[s_idx] = (int32_t)idx;
    mpc_memo_put(l, v, idx, 0u);
    *out_idx = idx;
    return 1;
  }
  if (v->kind == VAL_STUCK) {
    if ((v->op == OP_MPC_ADD || v->op == OP_MPC_SUB) && v->argc == 4u && mpc_op_matches_ctx(l, v)) {
      uint32_t a0 = 0u;
      uint32_t a1 = 0u;
      l->depth++;
      if (!mpc_lower_share(l, v->args[2], &a0) || !mpc_lower_share(l, v->args[3], &a1)) {
        l->depth--;
        return 0;
      }
      l->depth--;
      g.op = v->op == OP_MPC_ADD ? MPC_GATE_ADD : MPC_GATE_SUB;
      g.args[0] = a0;
      g.args[1] = a1;
      if (!mpc_emit_gate(l, &g, &idx))
        return 0;
      mpc_memo_put(l, v, idx, 0u);
      *out_idx = idx;
      return 1;
    }
    if (v->op == OP_MPC_SCALE && v->argc == 4u && mpc_op_matches_ctx(l, v)) {
      MpcVal k;
      uint32_t a0 = 0u;
      if (!mpc_read_f_val(l->pid, l->field, v->args[2], &k))
        return diag_fail(l->m->diag, "MPC_LOWER", l->name, "mpcScale requires a closed field constant");
      l->depth++;
      if (!mpc_lower_share(l, v->args[3], &a0)) {
        l->depth--;
        return 0;
      }
      l->depth--;
      g.op = MPC_GATE_SCALE;
      g.k = k;
      g.args[0] = a0;
      if (!mpc_emit_gate(l, &g, &idx))
        return 0;
      mpc_memo_put(l, v, idx, 0u);
      *out_idx = idx;
      return 1;
    }
    if (v->op == OP_MPC_MUL && v->argc == 6u && mpc_op_matches_ctx(l, v)) {
      uint32_t t_idx;
      uint32_t a0 = 0u;
      uint32_t a1 = 0u;
      if (v->args[2]->kind != VAL_VAR || v->args[2]->nat != (uint64_t)l->key_var)
        return diag_fail(l->m->diag, "MPC_LOWER", l->name, "mpcMul must use the entry MacKey variable");
      if (v->args[3]->kind != VAL_VAR || v->args[3]->nat >= (uint64_t)l->binder_count ||
          l->binders[v->args[3]->nat].kind != MPC_BIND_TRIPLE)
        return diag_fail(l->m->diag, "MPC_LOWER", l->name, "mpcMul must use a Triple binder variable");
      t_idx = l->binders[v->args[3]->nat].rank;
      if (l->used_triple[t_idx])
        return diag_fail(l->m->diag, "MPC_LOWER", l->name, "triple %u used by two different mul gates",
                         (unsigned)t_idx);
      l->used_triple[t_idx] = 1u;
      l->depth++;
      if (!mpc_lower_share(l, v->args[4], &a0) || !mpc_lower_share(l, v->args[5], &a1)) {
        l->depth--;
        return 0;
      }
      l->depth--;
      g.op = MPC_GATE_MUL;
      g.triple = t_idx;
      g.args[0] = a0;
      g.args[1] = a1;
      if (!mpc_emit_gate(l, &g, &idx))
        return 0;
      l->mul_count++;
      mpc_memo_put(l, v, idx, 0u);
      *out_idx = idx;
      return 1;
    }
    if (v->op == OP_MPC_CORRUPT && v->argc == 3u && mpc_op_matches_ctx(l, v)) {
      uint32_t a0 = 0u;
      l->depth++;
      if (!mpc_lower_share(l, v->args[2], &a0)) {
        l->depth--;
        return 0;
      }
      l->depth--;
      g.op = MPC_GATE_CORRUPT;
      g.args[0] = a0;
      if (!mpc_emit_gate(l, &g, &idx))
        return 0;
      mpc_memo_put(l, v, idx, 0u);
      *out_idx = idx;
      return 1;
    }
    if (v->op == OP_BOOL_IF && v->argc == 3u) {
      uint32_t cond_wire = 0u;
      uint32_t out_slot = 0u;
      uint32_t a0 = 0u;
      uint32_t a1 = 0u;
      if (l->bit_count == 0u)
        return diag_fail(l->m->diag, "MPC_LOWER", l->name, "select gate requires a Bool binder");
      l->depth++;
      if (!mpc_lower_bool(l, v->args[0], &cond_wire) ||
          !mpc_add_br_output(l, cond_wire, &out_slot) ||
          !mpc_lower_share(l, v->args[1], &a0) ||
          !mpc_lower_share(l, v->args[2], &a1)) {
        l->depth--;
        return 0;
      }
      l->depth--;
      g.op = MPC_GATE_SELECT;
      g.wire = out_slot;
      g.args[0] = a0;
      g.args[1] = a1;
      if (!mpc_emit_gate(l, &g, &idx))
        return 0;
      mpc_memo_put(l, v, idx, 0u);
      *out_idx = idx;
      return 1;
    }
    return diag_fail(l->m->diag, "MPC_LOWER", l->name, "unsupported stuck operation '%s' in MPC circuit",
                     op_name(l->m, v->op, v->inst, v->field));
  }
  return diag_fail(l->m->diag, "MPC_LOWER", l->name, "unsupported Share form in MPC circuit");
}

/* ---- U2 dealer calls via eval_core ---- */

static const Value *mpc_eval_dealer_key(Machine *m, Op pid, uint32_t n, uint64_t seed) {
  Core c_pid;
  Core c_n;
  Core c_seed;
  Core call;
  const Core *args[3];
  memset(&c_pid, 0, sizeof c_pid);
  memset(&c_n, 0, sizeof c_n);
  memset(&c_seed, 0, sizeof c_seed);
  memset(&call, 0, sizeof call);
  c_pid.kind = CORE_OP;
  c_pid.op = pid;
  c_n.kind = CORE_NAT;
  c_n.nat = (uint64_t)n;
  c_seed.kind = CORE_NAT;
  c_seed.nat = seed;
  args[0] = &c_pid;
  args[1] = &c_n;
  args[2] = &c_seed;
  call.kind = CORE_OP;
  call.op = OP_MPC_MAC_KEY;
  call.args = args;
  call.argc = 3u;
  return eval_core(m, NULL, &call);
}

static const Value *mpc_eval_dealer_triple(Machine *m, Op pid, uint32_t n,
                                           const Value *key_val, uint64_t seed) {
  const Env *env = env_push(m, NULL, key_val);
  Core c_pid;
  Core c_n;
  Core c_key;
  Core c_seed;
  Core call;
  const Core *args[4];
  if (env == NULL)
    return NULL;
  memset(&c_pid, 0, sizeof c_pid);
  memset(&c_n, 0, sizeof c_n);
  memset(&c_key, 0, sizeof c_key);
  memset(&c_seed, 0, sizeof c_seed);
  memset(&call, 0, sizeof call);
  c_pid.kind = CORE_OP;
  c_pid.op = pid;
  c_n.kind = CORE_NAT;
  c_n.nat = (uint64_t)n;
  c_key.kind = CORE_VAR;
  c_key.index = 0u;
  c_seed.kind = CORE_NAT;
  c_seed.nat = seed;
  args[0] = &c_pid;
  args[1] = &c_n;
  args[2] = &c_key;
  args[3] = &c_seed;
  call.kind = CORE_OP;
  call.op = OP_MPC_TRIPLE;
  call.args = args;
  call.argc = 4u;
  return eval_core(m, env, &call);
}

static const Value *mpc_eval_dealer_share(Machine *m, Op pid, uint32_t n,
                                          const Value *key_val, uint64_t seed, uint64_t x_u64) {
  const Env *env = env_push(m, NULL, key_val);
  Core c_pid;
  Core c_n;
  Core c_key;
  Core c_seed;
  Core c_xu;
  Core c_x;
  Core call;
  const Core *fargs[2];
  const Core *args[5];
  if (env == NULL)
    return NULL;
  memset(&c_pid, 0, sizeof c_pid);
  memset(&c_n, 0, sizeof c_n);
  memset(&c_key, 0, sizeof c_key);
  memset(&c_seed, 0, sizeof c_seed);
  memset(&c_xu, 0, sizeof c_xu);
  memset(&c_x, 0, sizeof c_x);
  memset(&call, 0, sizeof call);
  c_pid.kind = CORE_OP;
  c_pid.op = pid;
  c_n.kind = CORE_NAT;
  c_n.nat = (uint64_t)n;
  c_key.kind = CORE_VAR;
  c_key.index = 0u;
  c_seed.kind = CORE_NAT;
  c_seed.nat = seed;
  c_xu.kind = CORE_NAT;
  c_xu.nat = x_u64;
  fargs[0] = &c_pid;
  fargs[1] = &c_xu;
  c_x.kind = CORE_OP;
  c_x.op = OP_F_FROM_U64;
  c_x.args = fargs;
  c_x.argc = 2u;
  args[0] = &c_pid;
  args[1] = &c_n;
  args[2] = &c_key;
  args[3] = &c_seed;
  args[4] = &c_x;
  call.kind = CORE_OP;
  call.op = OP_MPC_SHARE;
  call.args = args;
  call.argc = 5u;
  return eval_core(m, env, &call);
}

static int mpc_extract_key(Op pid, MpcField field, uint32_t n, const Value *v,
                           MpcVal out[MPC_MAX_PARTIES]) {
  uint32_t p;
  if (!val_is(v, OP_MAC_KEY_VAL) || v->argc != 2u + n ||
      !val_is(v->args[0], pid) || v->args[1]->kind != VAL_NAT || v->args[1]->nat != (uint64_t)n)
    return 0;
  for (p = 0u; p < n; p++) {
    if (!mpc_read_f_val(pid, field, v->args[2u + p], &out[p]))
      return 0;
  }
  return 1;
}

static int mpc_extract_share(Op pid, MpcField field, uint32_t n, const Value *v,
                             MpcShareParts *out) {
  uint32_t p;
  if (!val_is(v, OP_SHARE_VAL) || v->argc != 3u + 2u * n ||
      !val_is(v->args[0], pid) || v->args[1]->kind != VAL_NAT || v->args[1]->nat != (uint64_t)n)
    return 0;
  out->x_len = n;
  out->m_len = n;
  for (p = 0u; p < n; p++) {
    if (!mpc_read_f_val(pid, field, v->args[3u + p], &out->x[p]) ||
        !mpc_read_f_val(pid, field, v->args[3u + n + p], &out->m[p]))
      return 0;
  }
  return 1;
}

/* ---- Entry filter and program lowering ---- */

/* Returns 1 when TY is a Pi chain (1+ binders) ending in Sum Abort (F p) with
 * concrete p, setting *out_pid; 0 when not; -1 on error. */
static int type_ends_in_mpc_open(Machine *m, const Value *ty, Op *out_pid) {
  uint32_t level = 1000000u;
  uint32_t steps = 0u;
  if (ty == NULL || ty->kind != VAL_PI)
    return 0;
  while (ty != NULL && ty->kind == VAL_PI && steps < MPC_PI_SCAN_MAX) {
    const Value *var = val_var(m, level++);
    ty = var == NULL ? NULL : closure_apply(m, ty, var);
    steps++;
  }
  if (ty == NULL)
    return m->diag->set ? -1 : 0;
  if (!val_is(ty, OP_SUM) || ty->argc != 2u)
    return 0;
  if (!val_is(ty->args[0], OP_ABORT))
    return 0;
  if (!val_is(ty->args[1], OP_F) || ty->args[1]->argc != 1u)
    return 0;
  if (val_is(ty->args[1]->args[0], OP_FIELD_BN254)) {
    *out_pid = OP_FIELD_BN254;
    return 1;
  }
  if (val_is(ty->args[1]->args[0], OP_FIELD_GOLDILOCKS)) {
    *out_pid = OP_FIELD_GOLDILOCKS;
    return 1;
  }
  return 0;
}

static int lower_mpc_entry(Machine *m, uint32_t def_idx, Op res_pid, MpcLower *low,
                           MpcCircuit *out) {
  const DefInfo *def = &m->defs[def_idx];
  const Value *ty = def->type;
  const Value *v;
  const Value *v_true;
  const Value *v_false;
  uint32_t i;
  uint32_t key_count = 0u;
  uint32_t key_n = 0u;
  uint32_t out_gate = 0u;
  uint32_t row_count;
  uint32_t r;
  uint32_t level = 1000000u;
  MpcGateVal *eval_vals = NULL;
  uint8_t *eval_br = NULL;

  m->def = def->name;
  m->fuel = EVAL_FUEL_STEPS;
  if (def->law_only)
    return diag_fail(m->diag, "MPC_ENTRY", def->name, "law-only definition cannot be lowered to an MPC circuit");

  memset(low, 0, sizeof *low);
  low->m = m;
  low->name = def->name;
  low->pid = res_pid;
  low->field = res_pid == OP_FIELD_BN254 ? MPC_FIELD_BN254 : MPC_FIELD_GOLDILOCKS;
  for (i = 0u; i < MPC_MAX_SHARES; i++)
    low->input_gate[i] = -1;

  /* 1. Scan binders: check binder types and field first (MPC_ENTRY). */
  while (ty != NULL && ty->kind == VAL_PI) {
    const Value *dom = ty->dom;
    const Value *var;
    MpcBinder b;
    memset(&b, 0, sizeof b);
    if (low->binder_count >= MPC_MAX_BINDERS)
      return diag_fail(m->diag, "MPC_LOWER", def->name, "MPC entry exceeds %u binders", MPC_MAX_BINDERS);
    if (val_is(dom, OP_MAC_KEY) && dom->argc == 2u) {
      if (!val_is(dom->args[0], res_pid))
        return diag_fail(m->diag, "MPC_ENTRY", def->name, "MacKey field differs from result field");
      if (dom->args[1]->kind != VAL_NAT)
        return diag_fail(m->diag, "MPC_ENTRY", def->name, "MacKey party count must be concrete");
      b.kind = MPC_BIND_KEY;
      b.n = (uint32_t)dom->args[1]->nat;
      low->key_var = low->binder_count;
      key_n = b.n;
      key_count++;
    } else if (val_is(dom, OP_TRIPLE) && dom->argc == 2u) {
      if (!val_is(dom->args[0], res_pid))
        return diag_fail(m->diag, "MPC_ENTRY", def->name, "Triple field differs from result field");
      if (dom->args[1]->kind != VAL_NAT)
        return diag_fail(m->diag, "MPC_ENTRY", def->name, "Triple party count must be concrete");
      b.kind = MPC_BIND_TRIPLE;
      b.rank = low->triple_count++;
      b.n = (uint32_t)dom->args[1]->nat;
    } else if (val_is(dom, OP_SHARE) && dom->argc == 2u) {
      if (!val_is(dom->args[0], res_pid))
        return diag_fail(m->diag, "MPC_ENTRY", def->name, "Share field differs from result field");
      if (dom->args[1]->kind != VAL_NAT)
        return diag_fail(m->diag, "MPC_ENTRY", def->name, "Share party count must be concrete");
      b.kind = MPC_BIND_SHARE;
      b.rank = low->share_count++;
      b.n = (uint32_t)dom->args[1]->nat;
    } else if (val_is(dom, OP_BOOL) && dom->argc == 0u) {
      b.kind = MPC_BIND_BOOL;
      b.rank = low->bit_count++;
    } else {
      return diag_fail(m->diag, "MPC_ENTRY", def->name,
                       "MPC entry binder must be MacKey, Triple, Share, or Bool");
    }
    low->binders[low->binder_count++] = b;
    var = val_var(m, level++);
    ty = var == NULL ? NULL : closure_apply(m, ty, var);
  }
  if (ty == NULL)
    return m->diag->set ? 0 : diag_fail(m->diag, "OOM", def->name, "out of memory");
  if (key_count != 1u)
    return diag_fail(m->diag, "MPC_ENTRY", def->name, "MPC entry must have exactly 1 MacKey binder");

  /* 2. Check party count consistency (MPC_PARTIES, after field test). */
  if (key_n < MPC_MIN_PARTIES || key_n > MPC_MAX_PARTIES)
    return diag_fail(m->diag, "MPC_PARTIES", def->name, "party count %u not in %u..%u",
                     (unsigned)key_n, (unsigned)MPC_MIN_PARTIES, (unsigned)MPC_MAX_PARTIES);
  low->n = key_n;
  for (i = 0u; i < low->binder_count; i++) {
    switch (low->binders[i].kind) {
      case MPC_BIND_KEY:
      case MPC_BIND_TRIPLE:
      case MPC_BIND_SHARE:
        if (low->binders[i].n != key_n)
          return diag_fail(m->diag, "MPC_PARTIES", def->name,
                           "binder %u party count %u differs from MacKey party count %u",
                           (unsigned)i, (unsigned)low->binders[i].n, (unsigned)key_n);
        break;
      case MPC_BIND_BOOL:
        break;
    }
  }

  /* 3. Check binder count limits (MPC_LOWER). */
  if (low->share_count > MPC_MAX_SHARES)
    return diag_fail(m->diag, "MPC_LOWER", def->name, "MPC entry exceeds %u shares", MPC_MAX_SHARES);
  if (low->triple_count > MPC_MAX_TRIPLES)
    return diag_fail(m->diag, "MPC_LOWER", def->name, "MPC entry exceeds %u triples", MPC_MAX_TRIPLES);
  if (low->bit_count > MPC_MAX_BITS)
    return diag_fail(m->diag, "MPC_LOWER", def->name, "MPC entry exceeds %u bits", MPC_MAX_BITS);

  /* 4. Evaluate entry on fresh variables and walk the stuck mpcOpen result. */
  m->fuel = EVAL_FUEL_STEPS;
  v = def_value(m, def_idx);
  for (i = 0u; i < low->binder_count && v != NULL; i++) {
    const Value *arg = val_var(m, i);
    v = arg == NULL ? NULL : apply_value(m, v, arg);
  }
  if (v == NULL)
    return m->diag->set ? 0 : diag_fail(m->diag, "OOM", def->name, "out of memory");

  if (v->kind != VAL_STUCK || v->op != OP_MPC_OPEN || v->argc != 4u ||
      !mpc_op_matches_ctx(low, v) ||
      v->args[2]->kind != VAL_VAR || v->args[2]->nat != (uint64_t)low->key_var)
    return diag_fail(m->diag, "MPC_LOWER", def->name,
                     "MPC entry result must be a stuck mpcOpen using the MacKey variable");

  if (!mpc_lower_share(low, v->args[3], &out_gate))
    return 0;

  if (low->bit_count > 0u && low->br_out_count == 0u)
    return diag_fail(m->diag, "MPC_LOWER", def->name, "Bool binder in circuit with 0 select gates");
  if (low->bit_count == 0u && low->br_out_count > 0u)
    return diag_fail(m->diag, "MPC_LOWER", def->name, "select gate in circuit with 0 Bool binders");

  /* Append 1 EQW gate per Bristol output so outputs are the last O wires. */
  if (low->bit_count > 0u) {
    for (i = 0u; i < low->br_out_count; i++) {
      uint32_t ow = 0u;
      if (!mpc_emit_br(low, MPC_BR_EQW, low->br_out_src[i], 0u, &ow))
        return 0;
    }
  }

  /* 5. Assemble MpcCircuit in arena. */
  memset(out, 0, sizeof *out);
  out->name = def->name;
  out->field = low->field;
  out->n = low->n;
  out->shares = low->share_count;
  out->triples = low->triple_count;
  out->bits = low->bit_count;
  out->gate_count = low->gate_count;
  out->gates = arena_alloc(m->arena, (size_t)low->gate_count * sizeof *out->gates);
  if (out->gates == NULL)
    return diag_fail(m->diag, "OOM", def->name, "out of memory");
  memcpy(out->gates, low->gates, (size_t)low->gate_count * sizeof *out->gates);
  out->output = out_gate;

  if (low->bit_count > 0u) {
    out->has_bristol = 1u;
    out->bristol.gate_count = low->br_gate_count;
    out->bristol.bit_count = low->bit_count;
    out->bristol.wire_count = low->bit_count + low->br_gate_count;
    out->bristol.out_count = low->br_out_count;
    out->bristol.gates = arena_alloc(m->arena, (size_t)low->br_gate_count * sizeof *out->bristol.gates);
    if (out->bristol.gates == NULL)
      return diag_fail(m->diag, "OOM", def->name, "out of memory");
    memcpy(out->bristol.gates, low->br_gates, (size_t)low->br_gate_count * sizeof *out->bristol.gates);
  }

  /* 6. Witness generation from eval (u4-design section 2 schedule). */
  row_count = low->bit_count <= 4u ? (4u << low->bit_count) : MPC_MAX_WITNESS;
  out->witness_count = row_count;
  out->witness = arena_alloc(m->arena, (size_t)row_count * sizeof *out->witness);
  if (out->witness == NULL)
    return diag_fail(m->diag, "OOM", def->name, "out of memory");

  v_true = val_make(m, OP_TRUE, 0u, 0u, NULL, NULL, NULL);
  v_false = val_make(m, OP_FALSE, 0u, 0u, NULL, NULL, NULL);
  if (v_true == NULL || v_false == NULL)
    return m->diag->set ? 0 : diag_fail(m->diag, "OOM", def->name, "out of memory");

  eval_vals = malloc((size_t)out->gate_count * sizeof *eval_vals);
  if (out->has_bristol)
    eval_br = malloc((size_t)out->bristol.wire_count * sizeof *eval_br);
  if (eval_vals == NULL || (out->has_bristol && eval_br == NULL)) {
    free(eval_vals);
    free(eval_br);
    return diag_fail(m->diag, "OOM", def->name, "out of memory");
  }

  for (r = 0u; r < row_count; r++) {
    MpcWitnessRow *row = &out->witness[r];
    const Value *key_val;
    const Value *triple_vals[MPC_MAX_TRIPLES];
    const Value *share_vals[MPC_MAX_SHARES];
    const Value *ev;
    uint64_t pat = ((uint64_t)r + 1u) * 0x9E3779B97F4A7C15ULL;
    uint32_t j;
    uint32_t mac_len = 2u * low->mul_count + 1u;
    uint8_t dummy_abort = 0u;
    MpcVal dummy_val = mpc_val_zero();

    m->fuel = EVAL_FUEL_STEPS;
    key_val = mpc_eval_dealer_key(m, res_pid, low->n, 1000u + (uint64_t)r);
    if (key_val == NULL) {
      free(eval_vals);
      free(eval_br);
      return m->diag->set ? 0 : diag_fail(m->diag, "OOM", def->name, "out of memory");
    }
    row->key_len = low->n;
    if (!mpc_extract_key(res_pid, low->field, low->n, key_val, row->key)) {
      free(eval_vals);
      free(eval_br);
      return diag_fail(m->diag, "MPC_CHECK", def->name, "dealer key eval did not produce a MacKey");
    }

    row->triple_count = low->triple_count;
    if (low->triple_count > 0u) {
      row->triples = arena_alloc(m->arena, (size_t)low->triple_count * sizeof *row->triples);
      if (row->triples == NULL) {
        free(eval_vals);
        free(eval_br);
        return diag_fail(m->diag, "OOM", def->name, "out of memory");
      }
      for (j = 0u; j < low->triple_count; j++) {
        unsigned k;
        triple_vals[j] = mpc_eval_dealer_triple(m, res_pid, low->n, key_val,
                                                2000u + 100u * (uint64_t)r + (uint64_t)j);
        if (triple_vals[j] == NULL) {
          free(eval_vals);
          free(eval_br);
          return m->diag->set ? 0 : diag_fail(m->diag, "OOM", def->name, "out of memory");
        }
        if (!val_is(triple_vals[j], OP_TRIPLE_VAL) || triple_vals[j]->argc != 3u) {
          free(eval_vals);
          free(eval_br);
          return diag_fail(m->diag, "MPC_CHECK", def->name, "dealer triple eval did not produce a Triple");
        }
        for (k = 0u; k < 3u; k++) {
          if (!mpc_extract_share(res_pid, low->field, low->n, triple_vals[j]->args[k],
                                 &row->triples[j].sh[k])) {
            free(eval_vals);
            free(eval_br);
            return diag_fail(m->diag, "MPC_CHECK", def->name, "dealer triple share extraction failed");
          }
        }
      }
    }

    row->share_count = low->share_count;
    if (low->share_count > 0u) {
      row->shares = arena_alloc(m->arena, (size_t)low->share_count * sizeof *row->shares);
      if (row->shares == NULL) {
        free(eval_vals);
        free(eval_br);
        return diag_fail(m->diag, "OOM", def->name, "out of memory");
      }
      for (j = 0u; j < low->share_count; j++) {
        uint64_t x_u64 = 3u + 7u * (uint64_t)r + 5u * (uint64_t)j;
        share_vals[j] = mpc_eval_dealer_share(m, res_pid, low->n, key_val,
                                              3000u + 100u * (uint64_t)r + (uint64_t)j, x_u64);
        if (share_vals[j] == NULL) {
          free(eval_vals);
          free(eval_br);
          return m->diag->set ? 0 : diag_fail(m->diag, "OOM", def->name, "out of memory");
        }
        if (!mpc_extract_share(res_pid, low->field, low->n, share_vals[j], &row->shares[j])) {
          free(eval_vals);
          free(eval_br);
          return diag_fail(m->diag, "MPC_CHECK", def->name, "dealer share eval did not produce a Share");
        }
      }
    }

    row->bits_len = low->bit_count;
    for (j = 0u; j < low->bit_count; j++) {
      uint8_t b = low->bit_count <= 4u
                      ? (uint8_t)((r >> j) & 1u)
                      : (uint8_t)((pat >> (63u - j)) & 1u);
      row->bits[j] = (char)('0' + b);
    }
    row->bits[low->bit_count] = '\0';

    m->fuel = EVAL_FUEL_STEPS;
    ev = def_value(m, def_idx);
    for (i = 0u; i < low->binder_count && ev != NULL; i++) {
      const Value *arg = NULL;
      switch (low->binders[i].kind) {
        case MPC_BIND_KEY:
          arg = key_val;
          break;
        case MPC_BIND_TRIPLE:
          arg = triple_vals[low->binders[i].rank];
          break;
        case MPC_BIND_SHARE:
          arg = share_vals[low->binders[i].rank];
          break;
        case MPC_BIND_BOOL:
          arg = row->bits[low->binders[i].rank] == '1' ? v_true : v_false;
          break;
      }
      ev = apply_value(m, ev, arg);
    }
    if (ev == NULL) {
      free(eval_vals);
      free(eval_br);
      return m->diag->set ? 0 : diag_fail(m->diag, "OOM", def->name, "out of memory");
    }
    if (val_is(ev, OP_INL) && ev->argc == 1u && val_is(ev->args[0], OP_ABORT_VAL)) {
      row->out_ok = 0u;
      row->out_val = mpc_val_zero();
    } else if (val_is(ev, OP_INR) && ev->argc == 1u &&
               mpc_read_f_val(res_pid, low->field, ev->args[0], &row->out_val)) {
      row->out_ok = 1u;
    } else {
      free(eval_vals);
      free(eval_br);
      return diag_fail(m->diag, "MPC_CHECK", def->name,
                       "witness[%u]: eval did not reduce to Sum Abort (F p)", (unsigned)r);
    }

    row->mac_count = mac_len;
    row->mac = arena_alloc(m->arena, (size_t)mac_len * sizeof *row->mac);
    if (row->mac == NULL) {
      free(eval_vals);
      free(eval_br);
      return diag_fail(m->diag, "OOM", def->name, "out of memory");
    }
    mpc_eval_row(out, row, eval_vals, eval_br, row->mac, &dummy_abort, &dummy_val);
  }

  free(eval_vals);
  free(eval_br);
  return mpc_check(out, m->diag);
}

int mpc_lower_program(Machine *m, MpcProgram *prog) {
  MpcCircuit *circuits = arena_alloc(m->arena, ((size_t)m->def_count + 1u) * sizeof *circuits);
  MpcLower *low;
  size_t count = 0u;
  uint32_t i;

  prog->circuits = circuits;
  prog->circuit_count = 0u;
  if (circuits == NULL)
    return diag_fail(m->diag, "OOM", NULL, "out of memory");

  low = malloc(sizeof *low);
  if (low == NULL)
    return diag_fail(m->diag, "OOM", NULL, "out of memory");

  for (i = 0u; i < m->def_count; i++) {
    const DefInfo *def = &m->defs[i];
    Op res_pid = OP_FIELD_BN254;
    int cand;
    if (def->origin != ORIGIN_PROGRAM)
      continue;
    m->def = def->name;
    m->fuel = EVAL_FUEL_STEPS;
    cand = type_ends_in_mpc_open(m, def->type, &res_pid);
    if (cand < 0) {
      free(low);
      return 0;
    }
    if (!cand)
      continue;
    if (count >= MPC_MAX_CIRCUITS) {
      free(low);
      return diag_fail(m->diag, "MPC_LOWER", def->name, "program exceeds %u MPC circuits", MPC_MAX_CIRCUITS);
    }
    if (!lower_mpc_entry(m, i, res_pid, low, &circuits[count])) {
      free(low);
      return 0;
    }
    count++;
  }
  free(low);

  if (count == 0u)
    return diag_fail(m->diag, "MPC_ENTRY", NULL, "program has no MPC circuit entry");
  prog->circuit_count = count;
  return 1;
}

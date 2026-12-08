/* Governance CLI driver (notary-lang S9 U3). See src/front/gov.h.
 * Pure integer C99, TinyCC clean, integers only, no 128-bit integers,
 * exhaustive enum switches. */
#include "front/gov.h"

#include <stdlib.h>
#include <string.h>

#include "cir.h"
#include "front/front.h"
#include "gov/proof.h"
#include "plonkish.h"

#define GOV_SCRATCH_ARENA_BYTES ((size_t)64 << 20)
#define GOV_PROOF_ARENA_BYTES ((size_t)128 << 20)
#define GOV_SCORER_MAX_BYTES \
  (GA_SCORER_HEADER_BYTES + GA_H_MAX * GA_DIN_MAX + 3u * GA_H_MAX + 2u)
#define GOV_RESOLVE_MAX_STEPS 64u

/* ---- Core and Value binding helpers (Item 0) ---- */

static const Core *gov_resolve_core(const Machine *m, const Core *c) {
  uint32_t steps = 0u;
  while (c != NULL && c->kind == CORE_GLOBAL && steps < GOV_RESOLVE_MAX_STEPS) {
    if (c->index >= m->def_count)
      return NULL;
    c = m->defs[c->index].body;
    steps++;
  }
  return c;
}

static int gov_unpack_bytes_val(const Value *v, unsigned char *buf,
                                size_t max_len, size_t *len_out) {
  uint64_t len;
  uint32_t words;
  uint32_t i;
  uint64_t k;
  if (!val_is(v, OP_BYTES_VAL) || v->argc < 1u || v->args[0]->kind != VAL_NAT)
    return 0;
  len = v->args[0]->nat;
  if (len > (uint64_t)max_len || len > (uint64_t)BYTES_MAX)
    return 0;
  words = (uint32_t)((len + 7u) / 8u);
  if (v->argc != 1u + words)
    return 0;
  for (i = 1u; i < v->argc; i++) {
    if (v->args[i]->kind != VAL_NAT)
      return 0;
  }
  for (k = 0u; k < len; k++) {
    uint64_t w = v->args[1u + (uint32_t)(k / 8u)]->nat;
    buf[k] = (unsigned char)((w >> (56u - 8u * (unsigned)(k % 8u))) & 0xffu);
  }
  *len_out = (size_t)len;
  return 1;
}

static int gov_unpack_digest4(const Value *v, Op expect_op,
                              unsigned char out[SHA256_DIGEST]) {
  uint32_t i;
  uint32_t j;
  if (!val_is(v, expect_op) || v->argc != 4u)
    return 0;
  for (i = 0u; i < 4u; i++) {
    if (v->args[i]->kind != VAL_NAT)
      return 0;
  }
  for (i = 0u; i < 4u; i++) {
    uint64_t w = v->args[i]->nat;
    for (j = 0u; j < 8u; j++)
      out[8u * i + j] = (unsigned char)((w >> (56u - 8u * j)) & 0xffu);
  }
  return 1;
}

static int gov_compute_mem(uint64_t model_bytes, uint32_t max_tok,
                           uint32_t pop, GovMem *out) {
  out->model = model_bytes;
  out->infer = GOV_INFER_FIXED_BYTES +
               (GOV_CTX_BASE + (uint64_t)max_tok) * GOV_INFER_TOKEN_BYTES;
  out->pop = (uint64_t)pop * GOV_GENOME_SLOT_BYTES;
  out->scorer = GOV_SCORER_SCRATCH_BYTES;
  out->max = GOV_PEAK_MEM_MAX;
  if (model_bytes > GOV_PEAK_MEM_MAX) {
    out->peak = GOV_PEAK_MEM_MAX + 1ULL;
    return 0;
  }
  out->peak = out->model + out->infer + out->pop + out->scorer;
  return out->peak <= GOV_PEAK_MEM_MAX;
}

/* Evaluates the 9 arguments of OP_GOV_EVOLVE into OUT.
 * Returns 0 on success, 1 on GOV_* or eval refusal, 2 on USAGE. */
static int gov_bind_evolve(Machine *m, const char *def_name, const Core *ev,
                           uint64_t floor_u64, GovEntry *out, Diag *diag) {
  const Value *vb;
  const Value *vt;
  const Value *vpop;
  const Value *vgens;
  const Value *vmod;
  const Value *vseed;
  const Value *vbase;

  memset(out, 0, sizeof *out);
  out->def_name = def_name;
  out->floor_u64 = floor_u64;

  if (ev == NULL || ev->kind != CORE_OP || ev->op != OP_GOV_EVOLVE || ev->argc != 9u)
    return diag_fail(diag, "USAGE", def_name, "governance entry genome must be a govEvolve call") + 2;

  m->def = def_name;
  m->fuel = EVAL_FUEL_STEPS;
  vb = eval_core(m, NULL, ev->args[0]);
  vt = vb == NULL ? NULL : eval_core(m, NULL, ev->args[1]);
  vpop = vt == NULL ? NULL : eval_core(m, NULL, ev->args[3]);
  vgens = vpop == NULL ? NULL : eval_core(m, NULL, ev->args[4]);
  vmod = vgens == NULL ? NULL : eval_core(m, NULL, ev->args[5]);
  vseed = vmod == NULL ? NULL : eval_core(m, NULL, ev->args[7]);
  vbase = vseed == NULL ? NULL : eval_core(m, NULL, ev->args[8]);
  if (vbase == NULL)
    return 1;

  if (vb->kind != VAL_NAT || vb->nat == 0u || vb->nat > GOV_MODEL_BYTES_MAX)
    return diag_fail(diag, "GOV_MODEL_SIZE", def_name, "model bytes out of range 1..%llu",
                     (unsigned long long)GOV_MODEL_BYTES_MAX) + 1;
  if (vt->kind != VAL_NAT || vt->nat == 0u || vt->nat > GOV_MAX_TOKENS)
    return diag_fail(diag, "GOV_LIMIT", def_name, "max_tok out of range 1..%u", GOV_MAX_TOKENS) + 1;
  if (vpop->kind != VAL_NAT || vpop->nat == 0u || vpop->nat > GOV_POP_MAX)
    return diag_fail(diag, "GOV_LIMIT", def_name, "pop out of range 1..%u", GOV_POP_MAX) + 1;
  if (vgens->kind != VAL_NAT || vgens->nat == 0u || vgens->nat > GOV_GENS_MAX)
    return diag_fail(diag, "GOV_LIMIT", def_name, "gens out of range 1..%u", GOV_GENS_MAX) + 1;

  if (!val_is(vmod, OP_MODEL_VAL) || vmod->argc != 6u ||
      vmod->args[0]->kind != VAL_NAT || vmod->args[1]->kind != VAL_NAT ||
      vmod->args[0]->nat != vb->nat || vmod->args[1]->nat != vt->nat)
    return diag_fail(diag, "USAGE", def_name, "govEvolve model argument is not a canonical Model") + 2;

  if (!gov_unpack_digest4(vseed, OP_SEED_VAL, out->seed))
    return diag_fail(diag, "USAGE", def_name, "govEvolve seed argument is not a canonical Seed") + 2;

  if (!val_is(vbase, OP_GENOME_VAL) || vbase->argc != 2u ||
      !gov_unpack_bytes_val(vbase->args[0], out->base.src, GA_SRC_MAX, &out->base.src_len) ||
      !gov_unpack_bytes_val(vbase->args[1], out->base.name, GA_NAME_MAX, &out->base.name_len) ||
      out->base.name_len == 0u)
    return diag_fail(diag, "USAGE", def_name, "govEvolve base argument is not a canonical Genome") + 2;

  out->model_bytes = vb->nat;
  out->max_tok = (uint32_t)vt->nat;
  out->pop = (uint32_t)vpop->nat;
  out->gens = (uint32_t)vgens->nat;

  if (!gov_compute_mem(out->model_bytes, out->max_tok, out->pop, &out->mem))
    return diag_fail(diag, "GOV_MEM", def_name, "peak memory %llu exceeds %llu bytes",
                     (unsigned long long)out->mem.peak,
                     (unsigned long long)GOV_PEAK_MEM_MAX) + 1;
  return 0;
}

static int gov_bind_prove_entry(Machine *m, const DefInfo *def, GovEntry *out, Diag *diag) {
  const Core *body = def->body;
  const Core *ev;
  const Value *vfloor;
  if (def->law_only)
    return diag_fail(diag, "USAGE", def->name, "law-only definition cannot be a governance entry") + 2;
  m->def = def->name;
  m->fuel = EVAL_FUEL_STEPS;
  vfloor = eval_core(m, NULL, body->args[3]);
  if (vfloor == NULL)
    return 1;
  if (vfloor->kind != VAL_NAT)
    return diag_fail(diag, "USAGE", def->name, "govProve floor is not a closed integer") + 2;
  ev = gov_resolve_core(m, body->args[2]);
  return gov_bind_evolve(m, def->name, ev, vfloor->nat, out, diag);
}

static int gov_bind_amend_entry(Machine *m, const DefInfo *def, GovEntry *out, Diag *diag) {
  const Core *body = def->body;
  const Core *ev;
  const Value *vfloor;
  if (def->law_only)
    return diag_fail(diag, "USAGE", def->name, "law-only definition cannot be an amend entry") + 2;
  m->def = def->name;
  m->fuel = EVAL_FUEL_STEPS;
  vfloor = eval_core(m, NULL, body->args[5]);
  if (vfloor == NULL)
    return 1;
  if (vfloor->kind != VAL_NAT)
    return diag_fail(diag, "USAGE", def->name, "govAmend floor is not a closed integer") + 2;
  ev = gov_resolve_core(m, body->args[4]);
  return gov_bind_evolve(m, def->name, ev, vfloor->nat, out, diag);
}

/* ---- File loading and validation (--model and --scorer) ---- */

static int gov_file_size(const char *path, uint64_t *size_out, Diag *diag) {
  FILE *f = fopen(path, "rb");
  long sz;
  if (f == NULL)
    return diag_fail(diag, "IO", NULL, "cannot open %s", path) + 2;
  if (fseek(f, 0L, SEEK_END) != 0) {
    fclose(f);
    return diag_fail(diag, "IO", NULL, "cannot seek %s", path) + 2;
  }
  sz = ftell(f);
  fclose(f);
  if (sz < 0L)
    return diag_fail(diag, "IO", NULL, "cannot size %s", path) + 2;
  *size_out = (uint64_t)sz;
  return 0;
}

static int gov_read_exact(const char *path, size_t size, unsigned char **buf_out, Diag *diag) {
  FILE *f;
  unsigned char *buf;
  size_t got = 0u;
  int extra;
  int err;
  *buf_out = NULL;
  if (size > (size_t)GOV_SCORER_MAX_BYTES)
    return diag_fail(diag, "IO", NULL, "cannot read %s", path) + 2;
  f = fopen(path, "rb");
  if (f == NULL)
    return diag_fail(diag, "IO", NULL, "cannot open %s", path) + 2;
  buf = malloc(size > 0u ? size : 1u);
  if (buf == NULL) {
    fclose(f);
    return diag_fail(diag, "OOM", NULL, "out of memory reading %s", path) + 1;
  }
  if (size > 0u)
    got = fread(buf, 1u, size, f);
  extra = fgetc(f);
  err = ferror(f);
  fclose(f);
  if (err || got != size || extra != EOF) {
    free(buf);
    return diag_fail(diag, "IO", NULL, "cannot read %s", path) + 2;
  }
  *buf_out = buf;
  return 0;
}

static int gov_load_assets(const GovConfig *cfg, GovEntry *entries, size_t entry_count,
                           NmodModel *model_out, unsigned char model_sha256[SHA256_DIGEST],
                           GaScorer *scorer_out, Diag *diag) {
  uint64_t msize = 0u;
  uint64_t ssize = 0u;
  unsigned char *sbuf = NULL;
  NmodStatus st;
  size_t i;
  int rc;

  memset(model_out, 0, sizeof *model_out);
  memset(model_sha256, 0, SHA256_DIGEST);
  memset(scorer_out, 0, sizeof *scorer_out);

  rc = gov_file_size(cfg->model_path, &msize, diag);
  if (rc != 0)
    return rc;
  if (msize == 0u || msize > GOV_MODEL_BYTES_MAX)
    return diag_fail(diag, "GOV_MODEL_SIZE", NULL, "model file size %llu out of range 1..%llu",
                     (unsigned long long)msize, (unsigned long long)GOV_MODEL_BYTES_MAX) + 1;

  for (i = 0u; i < entry_count; i++) {
    if (msize != entries[i].model_bytes)
      return diag_fail(diag, "GOV_MODEL_SIZE", entries[i].def_name,
                       "model file size %llu does not match static Model bytes %llu",
                       (unsigned long long)msize,
                       (unsigned long long)entries[i].model_bytes) + 1;
    if (!gov_compute_mem(msize, entries[i].max_tok, entries[i].pop, &entries[i].mem))
      return diag_fail(diag, "GOV_MEM", entries[i].def_name,
                       "peak memory %llu exceeds %llu bytes",
                       (unsigned long long)entries[i].mem.peak,
                       (unsigned long long)GOV_PEAK_MEM_MAX) + 1;
  }

  st = nmod_load_file(cfg->model_path, model_out, model_sha256);
  if (st == NMOD_ERR_IO)
    return diag_fail(diag, "IO", NULL, "cannot read %s", cfg->model_path) + 2;
  if (st != NMOD_OK)
    return diag_fail(diag, nmod_code(st), NULL, "invalid NMOD v1 model %s", cfg->model_path) + 1;
  if (model_out->hdr.expected_bytes != msize) {
    nmod_free(model_out);
    return diag_fail(diag, "IO", NULL, "cannot read %s", cfg->model_path) + 2;
  }

  rc = gov_file_size(cfg->scorer_path, &ssize, diag);
  if (rc != 0) {
    nmod_free(model_out);
    return rc;
  }
  if (ssize == 0u || ssize > GOV_SCORER_MAX_BYTES) {
    nmod_free(model_out);
    return diag_fail(diag, "GOV_SCORER", NULL, "invalid SCORER v1 file size %llu",
                     (unsigned long long)ssize) + 1;
  }
  rc = gov_read_exact(cfg->scorer_path, (size_t)ssize, &sbuf, diag);
  if (rc != 0) {
    nmod_free(model_out);
    return rc;
  }
  if (!ga_scorer_load(sbuf, (size_t)ssize, scorer_out, diag)) {
    free(sbuf);
    nmod_free(model_out);
    return 1;
  }
  free(sbuf);
  return 0;
}

/* ---- Pure genome validity callback for ga_run ---- */

typedef struct {
  CheckMode mode;
} GovValidCtx;

static int gov_genome_valid(void *ctx, const GaGenome *g) {
  const GovValidCtx *vctx = (const GovValidCtx *)ctx;
  char target[GA_NAME_MAX + 1u];
  char src_buf[GA_SRC_MAX + 1u];
  Arena scratch;
  Diag sdiag;
  DeclList decls;
  Machine sm;
  uint32_t i;
  int found = 0;

  if (vctx == NULL || g == NULL ||
      g->name_len == 0u || g->name_len > GA_NAME_MAX || g->src_len > GA_SRC_MAX)
    return 0;
  if (memchr(g->name, 0, g->name_len) != NULL ||
      (g->src_len > 0u && memchr(g->src, 0, g->src_len) != NULL))
    return 0;

  memcpy(target, g->name, g->name_len);
  target[g->name_len] = '\0';
  if (g->src_len > 0u)
    memcpy(src_buf, g->src, g->src_len);
  src_buf[g->src_len] = '\0';

  arena_init(&scratch, GOV_SCRATCH_ARENA_BYTES);
  diag_init(&sdiag);
  if (front_load(&scratch, "<genome>", src_buf, g->src_len, &decls, &sdiag) &&
      check_program(&scratch, &decls, &sm, &sdiag, vctx->mode)) {
    for (i = 0u; i < sm.def_count; i++) {
      if (sm.defs[i].origin == ORIGIN_PROGRAM && strcmp(sm.defs[i].name, target) == 0) {
        found = 1;
        break;
      }
    }
  }
  arena_release(&scratch);
  return found;
}

/* ---- JSON output helpers ---- */

static int gov_put_raw(FILE *out, const char *s) {
  return fputs(s, out) != EOF;
}

static int gov_put_ch(FILE *out, char c) {
  return fputc((unsigned char)c, out) != EOF;
}

static int gov_put_json_str(FILE *out, const char *s) {
  const unsigned char *p = (const unsigned char *)(s == NULL ? "" : s);
  if (!gov_put_ch(out, '"'))
    return 0;
  for (; *p != '\0'; p++) {
    unsigned char ch = *p;
    if (ch == '"') {
      if (!gov_put_raw(out, "\\\"")) return 0;
    } else if (ch == '\\') {
      if (!gov_put_raw(out, "\\\\")) return 0;
    } else if (ch == '\b') {
      if (!gov_put_raw(out, "\\b")) return 0;
    } else if (ch == '\f') {
      if (!gov_put_raw(out, "\\f")) return 0;
    } else if (ch == '\n') {
      if (!gov_put_raw(out, "\\n")) return 0;
    } else if (ch == '\r') {
      if (!gov_put_raw(out, "\\r")) return 0;
    } else if (ch == '\t') {
      if (!gov_put_raw(out, "\\t")) return 0;
    } else if (ch < 0x20u) {
      if (fprintf(out, "\\u%04x", (unsigned)ch) < 0) return 0;
    } else {
      if (!gov_put_ch(out, (char)ch)) return 0;
    }
  }
  return gov_put_ch(out, '"');
}

static int gov_put_hex_str(FILE *out, const unsigned char *bytes, size_t len) {
  static const char HEX[] = "0123456789abcdef";
  size_t i;
  if (!gov_put_ch(out, '"'))
    return 0;
  for (i = 0u; i < len; i++) {
    if (!gov_put_ch(out, HEX[(bytes[i] >> 4) & 0xfu]) ||
        !gov_put_ch(out, HEX[bytes[i] & 0xfu]))
      return 0;
  }
  return gov_put_ch(out, '"');
}

static int gov_put_u64(FILE *out, uint64_t v) {
  return fprintf(out, "%llu", (unsigned long long)v) >= 0;
}

static int gov_put_i64(FILE *out, int64_t v) {
  return fprintf(out, "%lld", (long long)v) >= 0;
}

static int gov_write_line1(const GovEmitPlan *plan, const GovEntry *e,
                           const GaResult *res, int64_t floor_i64,
                           const CirCircuit *cir, FILE *out) {
  uint32_t g;
  if (!gov_put_raw(out, "{\"notary-gov\":1,\"name\":") ||
      !gov_put_json_str(out, e->def_name) ||
      !gov_put_raw(out, ",\"model\":{\"sha256\":") ||
      !gov_put_hex_str(out, plan->model_sha256, SHA256_DIGEST) ||
      !gov_put_raw(out, ",\"bytes\":") ||
      !gov_put_u64(out, e->model_bytes) ||
      !gov_put_raw(out, ",\"max_tok\":") ||
      !gov_put_u64(out, (uint64_t)e->max_tok) ||
      !gov_put_raw(out, "},\"scorer\":{\"sha256\":") ||
      !gov_put_hex_str(out, plan->scorer.sha256, SHA256_DIGEST) ||
      !gov_put_raw(out, ",\"d_in\":") ||
      !gov_put_u64(out, (uint64_t)plan->scorer.d_in) ||
      !gov_put_raw(out, ",\"h\":") ||
      !gov_put_u64(out, (uint64_t)plan->scorer.h) ||
      !gov_put_raw(out, "},\"mem\":{\"model\":") ||
      !gov_put_u64(out, e->mem.model) ||
      !gov_put_raw(out, ",\"infer\":") ||
      !gov_put_u64(out, e->mem.infer) ||
      !gov_put_raw(out, ",\"pop\":") ||
      !gov_put_u64(out, e->mem.pop) ||
      !gov_put_raw(out, ",\"scorer\":") ||
      !gov_put_u64(out, e->mem.scorer) ||
      !gov_put_raw(out, ",\"peak\":") ||
      !gov_put_u64(out, e->mem.peak) ||
      !gov_put_raw(out, ",\"max\":") ||
      !gov_put_u64(out, e->mem.max) ||
      !gov_put_raw(out, "},\"seed\":") ||
      !gov_put_hex_str(out, e->seed, GA_SEED_BYTES) ||
      !gov_put_raw(out, ",\"pop\":") ||
      !gov_put_u64(out, (uint64_t)e->pop) ||
      !gov_put_raw(out, ",\"gens\":") ||
      !gov_put_u64(out, (uint64_t)e->gens) ||
      !gov_put_raw(out, ",\"floor\":") ||
      !gov_put_i64(out, floor_i64) ||
      !gov_put_raw(out, ",\"trace\":["))
    return 0;

  for (g = 0u; g < res->gens; g++) {
    if (g > 0u && !gov_put_ch(out, ','))
      return 0;
    if (!gov_put_raw(out, "{\"gen\":") ||
        !gov_put_u64(out, (uint64_t)res->trace[g].gen) ||
        !gov_put_raw(out, ",\"elite\":") ||
        !gov_put_u64(out, (uint64_t)res->trace[g].elite) ||
        !gov_put_raw(out, ",\"score\":") ||
        !gov_put_i64(out, res->trace[g].elite_score) ||
        !gov_put_raw(out, ",\"digest\":") ||
        !gov_put_hex_str(out, res->trace[g].digest, SHA256_DIGEST) ||
        !gov_put_ch(out, '}'))
      return 0;
  }

  return gov_put_raw(out, "],\"winner\":{\"index\":") &&
         gov_put_u64(out, (uint64_t)res->winner) &&
         gov_put_raw(out, ",\"score\":") &&
         gov_put_i64(out, res->winner_score) &&
         gov_put_raw(out, ",\"name\":") &&
         gov_put_hex_str(out, res->winner_genome.name, res->winner_genome.name_len) &&
         gov_put_raw(out, ",\"src\":") &&
         gov_put_hex_str(out, res->winner_genome.src, res->winner_genome.src_len) &&
         gov_put_raw(out, "},\"proof\":{\"k\":") &&
         gov_put_u64(out, (uint64_t)cir->k) &&
         gov_put_raw(out, ",\"rows\":") &&
         gov_put_u64(out, (uint64_t)cir->used_rows) &&
         gov_put_raw(out, ",\"public_count\":") &&
         gov_put_u64(out, (uint64_t)cir->public_count) &&
         gov_put_raw(out, "},\"plonkish\":\n");
}

/* ---- Public API: build --gov ---- */

int gov_plan_emit(Machine *m, const GovConfig *cfg, GovEmitPlan *plan, Diag *diag) {
  size_t count = 0u;
  uint32_t i;
  size_t idx = 0u;
  int rc;

  memset(plan, 0, sizeof *plan);
  plan->mode = cfg->mode;

  for (i = 0u; i < m->def_count; i++) {
    const DefInfo *def = &m->defs[i];
    if (def->origin == ORIGIN_PROGRAM &&
        def->body != NULL && def->body->kind == CORE_OP &&
        def->body->op == OP_GOV_PROVE && def->body->argc == 4u)
      count++;
  }
  if (count == 0u)
    return diag_fail(diag, "USAGE", NULL, "no governance entry") + 2;

  plan->entries = calloc(count, sizeof *plan->entries);
  if (plan->entries == NULL)
    return diag_fail(diag, "OOM", NULL, "out of memory") + 1;
  plan->entry_count = count;

  for (i = 0u; i < m->def_count; i++) {
    const DefInfo *def = &m->defs[i];
    if (def->origin != ORIGIN_PROGRAM ||
        def->body == NULL || def->body->kind != CORE_OP ||
        def->body->op != OP_GOV_PROVE || def->body->argc != 4u)
      continue;
    rc = gov_bind_prove_entry(m, def, &plan->entries[idx], diag);
    if (rc != 0) {
      gov_emit_plan_free(plan);
      return rc;
    }
    idx++;
  }

  rc = gov_load_assets(cfg, plan->entries, plan->entry_count,
                       &plan->model, plan->model_sha256, &plan->scorer, diag);
  if (rc != 0) {
    gov_emit_plan_free(plan);
    return rc;
  }
  return 0;
}

void gov_emit_plan_free(GovEmitPlan *plan) {
  if (plan == NULL)
    return;
  nmod_free(&plan->model);
  free(plan->entries);
  memset(plan, 0, sizeof *plan);
}

int gov_write_emit(const GovEmitPlan *plan, FILE *out, Diag *diag) {
  GovValidCtx vctx;
  GaResult *res;
  size_t i;

  if (plan == NULL || out == NULL)
    return diag_fail(diag, "IO", NULL, "invalid governance emit argument") + 2;

  res = malloc(sizeof *res);
  if (res == NULL)
    return diag_fail(diag, "OOM", NULL, "out of memory") + 1;

  vctx.mode = plan->mode;

  for (i = 0u; i < plan->entry_count; i++) {
    const GovEntry *e = &plan->entries[i];
    GaParams params;
    Arena proof_arena;
    CirCircuit cir;
    CirProgram cprog;
    int64_t floor_i64;
    size_t dlen;
    char *cname;

    memset(&params, 0, sizeof params);
    params.model = &plan->model;
    params.scorer = &plan->scorer;
    params.base = &e->base;
    memcpy(params.seed, e->seed, GA_SEED_BYTES);
    params.max_tok = e->max_tok;
    params.pop = e->pop;
    params.gens = e->gens;
    params.valid = gov_genome_valid;
    params.valid_ctx = &vctx;

    if (!ga_run(&params, res, diag)) {
      free(res);
      return 1;
    }

    floor_i64 = e->floor_u64 > (uint64_t)GOV_PROOF_FLOOR_MAX
                    ? (GOV_PROOF_FLOOR_MAX + 1LL)
                    : (int64_t)e->floor_u64;

    arena_init(&proof_arena, GOV_PROOF_ARENA_BYTES);
    if (!gov_proof_build(&plan->scorer, res, floor_i64, &cir, &proof_arena, diag)) {
      arena_release(&proof_arena);
      free(res);
      return 1;
    }

    dlen = strlen(e->def_name);
    cname = arena_alloc(&proof_arena, 4u + dlen + 1u);
    if (cname == NULL) {
      arena_release(&proof_arena);
      free(res);
      return diag_fail(diag, "OOM", e->def_name, "out of memory") + 1;
    }
    memcpy(cname, "gov.", 4u);
    memcpy(cname + 4u, e->def_name, dlen + 1u);
    cir.name = cname;

    if (!gov_proof_check(&cir, diag)) {
      arena_release(&proof_arena);
      free(res);
      return 1;
    }

    cprog.field = CIR_FIELD_BN254;
    cprog.mode = CIR_MODE_PLONKISH;
    cprog.circuits = &cir;
    cprog.circuit_count = 1u;

    if (!gov_write_line1(plan, e, res, floor_i64, &cir, out)) {
      arena_release(&proof_arena);
      free(res);
      return diag_fail(diag, "IO", e->def_name, "cannot write governance bundle") + 2;
    }
    if (!plonkish_write(&cprog, out, diag)) {
      int io_err = diag != NULL && diag->set && diag->code != NULL && strcmp(diag->code, "IO") == 0;
      arena_release(&proof_arena);
      free(res);
      return io_err ? 2 : 1;
    }
    if (!gov_put_raw(out, "}\n") || ferror(out)) {
      arena_release(&proof_arena);
      free(res);
      return diag_fail(diag, "IO", e->def_name, "cannot write governance bundle") + 2;
    }
    arena_release(&proof_arena);
  }

  free(res);
  return 0;
}

/* ---- Public API: amend (steps 1-3, no DB write) ---- */

static void gov_copy_cstr(char *dst, size_t cap, const char *src) {
  size_t n;
  if (cap == 0u)
    return;
  if (src == NULL) {
    dst[0] = '\0';
    return;
  }
  n = strlen(src);
  if (n >= cap)
    n = cap - 1u;
  memcpy(dst, src, n);
  dst[n] = '\0';
}

static void gov_copy_target_name(char dst[GA_NAME_MAX + 1u], const GaGenome *base,
                                 const char *fallback) {
  size_t i = 0u;
  while (i < base->name_len && i < GA_NAME_MAX && base->name[i] != 0u) {
    dst[i] = (char)base->name[i];
    i++;
  }
  dst[i] = '\0';
  if (i == 0u)
    gov_copy_cstr(dst, GA_NAME_MAX + 1u, fallback);
}

static void gov_set_amend_refusal(GovAmendOut *out, const char *cause) {
  out->refused = 1;
  gov_copy_cstr(out->cause, sizeof out->cause, cause);
}

int gov_amend_run(Machine *m, const GovConfig *cfg, GovAmendOut *out, Diag *diag) {
  const DefInfo *found = NULL;
  size_t count = 0u;
  uint32_t i;
  GovEntry entry;
  NmodModel model;
  unsigned char model_sha256[SHA256_DIGEST];
  GaScorer scorer;
  GovValidCtx vctx;
  GaParams params;
  GaResult *res;
  Arena proof_arena;
  CirCircuit cir;
  Diag proof_diag;
  int64_t floor_i64;
  int rc;

  memset(out, 0, sizeof *out);

  for (i = 0u; i < m->def_count; i++) {
    const DefInfo *def = &m->defs[i];
    if (def->origin == ORIGIN_PROGRAM &&
        def->body != NULL && def->body->kind == CORE_OP &&
        def->body->op == OP_AMEND && def->body->argc == 7u) {
      found = def;
      count++;
    }
  }
  if (count == 0u)
    return diag_fail(diag, "USAGE", NULL, "no amend entry") + 2;
  if (count > 1u)
    return diag_fail(diag, "USAGE", NULL, "amend requires exactly one govAmend entry") + 2;

  rc = gov_bind_amend_entry(m, found, &entry, diag);
  if (rc != 0)
    return rc;

  gov_copy_cstr(out->entry_name, sizeof out->entry_name, found->name);
  gov_copy_target_name(out->target_name, &entry.base, found->name);

  rc = gov_load_assets(cfg, &entry, 1u, &model, model_sha256, &scorer, diag);
  if (rc != 0)
    return rc;

  res = malloc(sizeof *res);
  if (res == NULL) {
    nmod_free(&model);
    return diag_fail(diag, "OOM", found->name, "out of memory") + 1;
  }

  vctx.mode = cfg->mode;
  memset(&params, 0, sizeof params);
  params.model = &model;
  params.scorer = &scorer;
  params.base = &entry.base;
  memcpy(params.seed, entry.seed, GA_SEED_BYTES);
  params.max_tok = entry.max_tok;
  params.pop = entry.pop;
  params.gens = entry.gens;
  params.valid = gov_genome_valid;
  params.valid_ctx = &vctx;

  /* Step 1: GA run and valid winner check. */
  if (!ga_run(&params, res, diag)) {
    free(res);
    nmod_free(&model);
    return 1;
  }
  if (!res->winner_valid) {
    free(res);
    nmod_free(&model);
    gov_set_amend_refusal(out, "no valid candidate");
    diag_fail(diag, "GOV_AMEND", out->entry_name,
              "amend refused: no valid candidate defines %s", out->target_name);
    return 1;
  }

  /* Step 2: floor check (floors above 2^34 go to step 3 for cause GOV_PROOF). */
  if (entry.floor_u64 <= (uint64_t)GOV_PROOF_FLOOR_MAX &&
      res->winner_score < (int64_t)entry.floor_u64) {
    int64_t wscore = res->winner_score;
    free(res);
    nmod_free(&model);
    gov_set_amend_refusal(out, "score below floor");
    diag_fail(diag, "GOV_AMEND", out->entry_name,
              "amend refused: winner score %lld below floor %llu",
              (long long)wscore, (unsigned long long)entry.floor_u64);
    return 1;
  }

  /* Step 3: selection proof build and cir_check. */
  floor_i64 = entry.floor_u64 > (uint64_t)GOV_PROOF_FLOOR_MAX
                  ? (GOV_PROOF_FLOOR_MAX + 1LL)
                  : (int64_t)entry.floor_u64;
  arena_init(&proof_arena, GOV_PROOF_ARENA_BYTES);
  diag_init(&proof_diag);
  if (!gov_proof_build(&scorer, res, floor_i64, &cir, &proof_arena, &proof_diag) ||
      !gov_proof_check(&cir, &proof_diag)) {
    const char *cause = proof_diag.set && proof_diag.code != NULL ? proof_diag.code : "GOV_PROOF";
    arena_release(&proof_arena);
    free(res);
    nmod_free(&model);
    gov_set_amend_refusal(out, cause);
    diag_fail(diag, "GOV_AMEND", out->entry_name, "amend refused: %s: %s",
              cause, proof_diag.set ? proof_diag.msg : "proof failed");
    return 1;
  }

  out->winner_src_len = res->winner_genome.src_len;
  if (out->winner_src_len > 0u)
    memcpy(out->winner_src, res->winner_genome.src, out->winner_src_len);
  out->winner_index = res->winner;
  out->winner_score = res->winner_score;
  out->floor_i64 = floor_i64;
  out->proof_k = cir.k;
  out->proof_rows = cir.used_rows;
  out->proof_public_count = cir.public_count;
  memcpy(out->model_sha256, model_sha256, SHA256_DIGEST);
  memcpy(out->scorer_sha256, scorer.sha256, SHA256_DIGEST);
  memcpy(out->trace_digest, res->trace[res->gens - 1u].digest, SHA256_DIGEST);

  arena_release(&proof_arena);
  free(res);
  nmod_free(&model);
  return 0;
}

int gov_write_amend_line(const GovAmendOut *out, FILE *stream, Diag *diag) {
  int ok = gov_put_raw(stream, "{\"amend\":") &&
           gov_put_json_str(stream, out->target_name) &&
           gov_put_raw(stream, ",\"entry\":") &&
           gov_put_json_str(stream, out->entry_name) &&
           gov_put_raw(stream, ",\"winner\":") &&
           gov_put_u64(stream, (uint64_t)out->winner_index) &&
           gov_put_raw(stream, ",\"score\":") &&
           gov_put_i64(stream, out->winner_score) &&
           gov_put_raw(stream, ",\"floor\":") &&
           gov_put_i64(stream, out->floor_i64) &&
           gov_put_raw(stream, ",\"k\":") &&
           gov_put_u64(stream, (uint64_t)out->proof_k) &&
           gov_put_raw(stream, ",\"rows\":") &&
           gov_put_u64(stream, (uint64_t)out->proof_rows) &&
           gov_put_raw(stream, ",\"public_count\":") &&
           gov_put_u64(stream, (uint64_t)out->proof_public_count) &&
           gov_put_raw(stream, ",\"model_sha256\":") &&
           gov_put_hex_str(stream, out->model_sha256, SHA256_DIGEST) &&
           gov_put_raw(stream, ",\"scorer_sha256\":") &&
           gov_put_hex_str(stream, out->scorer_sha256, SHA256_DIGEST) &&
           gov_put_raw(stream, ",\"trace_digest\":") &&
           gov_put_hex_str(stream, out->trace_digest, SHA256_DIGEST) &&
           gov_put_raw(stream, "}\n") &&
           !ferror(stream);
  if (!ok)
    return diag_fail(diag, "IO", out->entry_name, "cannot write amend receipt");
  return 1;
}

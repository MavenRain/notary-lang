/* Governance genetic algorithm, SHA-256 counter-DRBG, and SCORER v1 MLP (S9 U3).
 * Pure integer C99, no floating-point types or math library, no 128-bit ints,
 * no negative shifts, no struct-cast decoding, every operation total. */
#include "gov/ga.h"

#include <stdlib.h>
#include <string.h>

static int ga_fail(Diag *diag, const char *code, const char *msg) {
  if (diag != NULL)
    return diag_fail(diag, code, NULL, "%s", msg);
  return 0;
}

static uint32_t ga_rd32(const unsigned char *p) {
  return (uint32_t)p[0] |
         ((uint32_t)p[1] << 8) |
         ((uint32_t)p[2] << 16) |
         ((uint32_t)p[3] << 24);
}

static int8_t ga_rdi8(unsigned char u) {
  return u < 128u ? (int8_t)u : (int8_t)((int)u - 256);
}

static int16_t ga_rdi16(const unsigned char *p) {
  uint32_t u = (uint32_t)p[0] | ((uint32_t)p[1] << 8);
  return u < 32768u ? (int16_t)u : (int16_t)((int32_t)u - 65536);
}

static void ga_wr32(unsigned char *p, uint32_t v) {
  p[0] = (unsigned char)(v & 0xffu);
  p[1] = (unsigned char)((v >> 8) & 0xffu);
  p[2] = (unsigned char)((v >> 16) & 0xffu);
  p[3] = (unsigned char)((v >> 24) & 0xffu);
}

static void ga_wr64(unsigned char *p, uint64_t v) {
  ga_wr32(p, (uint32_t)(v & 0xffffffffULL));
  ga_wr32(p + 4u, (uint32_t)(v >> 32));
}

static void ga_wri64(unsigned char *p, int64_t v) {
  uint64_t u;
  if (v >= 0LL) {
    u = (uint64_t)v;
  } else {
    uint64_t mag = (uint64_t)(-(v + 1LL)) + 1ULL;
    u = ~mag + 1ULL;
  }
  ga_wr64(p, u);
}

void ga_drbg_init(GaDrbg *drbg, const unsigned char seed[GA_SEED_BYTES]) {
  if (drbg == NULL)
    return;
  memset(drbg, 0, sizeof *drbg);
  if (seed != NULL)
    memcpy(drbg->seed, seed, GA_SEED_BYTES);
  drbg->counter = 0ULL;
  drbg->pos = SHA256_DIGEST;
}

unsigned char ga_drbg_byte(GaDrbg *drbg) {
  if (drbg == NULL)
    return 0u;
  if (drbg->pos >= SHA256_DIGEST) {
    unsigned char in[GA_SEED_BYTES + 8u];
    memcpy(in, drbg->seed, GA_SEED_BYTES);
    ga_wr64(in + GA_SEED_BYTES, drbg->counter);
    drbg->counter++;
    sha256(in, sizeof in, drbg->block);
    drbg->pos = 0u;
  }
  return drbg->block[drbg->pos++];
}

uint32_t ga_drbg_u32(GaDrbg *drbg) {
  unsigned char b[4];
  b[0] = ga_drbg_byte(drbg);
  b[1] = ga_drbg_byte(drbg);
  b[2] = ga_drbg_byte(drbg);
  b[3] = ga_drbg_byte(drbg);
  return ga_rd32(b);
}

uint32_t ga_below(GaDrbg *drbg, uint32_t n) {
  uint64_t rem;
  uint64_t limit;
  uint32_t draw = 0u;
  unsigned tries;
  if (drbg == NULL || n <= 1u)
    return 0u;
  rem = 0x100000000ULL % (uint64_t)n;
  limit = 0x100000000ULL - rem;
  for (tries = 0u; tries < GA_REJECTION_TRIES; tries++) {
    draw = ga_drbg_u32(drbg);
    if ((uint64_t)draw < limit)
      return draw % n;
  }
  return draw % n;
}

int ga_scorer_load(const unsigned char *bytes, size_t len, GaScorer *out, Diag *diag) {
  uint32_t version;
  uint32_t d_in;
  uint32_t h;
  size_t want;
  size_t off;
  uint32_t j;
  uint32_t i;

  if (out == NULL)
    return ga_fail(diag, "GOV_SCORER", "null scorer output");
  memset(out, 0, sizeof *out);

  if (bytes == NULL || len < GA_SCORER_HEADER_BYTES)
    return ga_fail(diag, "GOV_SCORER", "scorer shorter than 16-byte header");
  if (bytes[0] != (unsigned char)'N' || bytes[1] != (unsigned char)'S' ||
      bytes[2] != (unsigned char)'C' || bytes[3] != (unsigned char)'R')
    return ga_fail(diag, "GOV_SCORER", "scorer magic must be NSCR");

  version = ga_rd32(bytes + 4u);
  if (version != GA_SCORER_VERSION)
    return ga_fail(diag, "GOV_SCORER", "scorer version must be 1");

  d_in = ga_rd32(bytes + 8u);
  if (d_in < 1u || d_in > GA_DIN_MAX)
    return ga_fail(diag, "GOV_SCORER", "scorer D_in out of range 1..64");

  h = ga_rd32(bytes + 12u);
  if (h < 1u || h > GA_H_MAX)
    return ga_fail(diag, "GOV_SCORER", "scorer H out of range 1..64");

  want = (size_t)GA_SCORER_HEADER_BYTES + (size_t)h * (size_t)d_in + 3u * (size_t)h + 2u;
  if (len != want)
    return ga_fail(diag, "GOV_SCORER", "scorer file size mismatch");

  off = GA_SCORER_HEADER_BYTES;
  for (j = 0u; j < h; j++) {
    for (i = 0u; i < d_in; i++)
      out->w1[j][i] = ga_rdi8(bytes[off++]);
  }
  for (j = 0u; j < h; j++) {
    out->b1[j] = ga_rdi16(bytes + off);
    off += 2u;
  }
  for (j = 0u; j < h; j++)
    out->w2[j] = ga_rdi8(bytes[off++]);
  out->b2 = ga_rdi16(bytes + off);
  off += 2u;
  if (off != want)
    return ga_fail(diag, "GOV_SCORER", "scorer decode length mismatch");

  out->d_in = d_in;
  out->h = h;
  sha256(bytes, len, out->sha256);
  return 1;
}

void ga_features(const GaGenome *g, uint32_t d_in, int8_t *x_out) {
  uint32_t counts[GA_DIN_MAX];
  uint32_t i;

  if (x_out == NULL || d_in < 1u || d_in > GA_DIN_MAX)
    return;
  for (i = 0u; i < d_in; i++)
    counts[i] = 0u;

  if (g != NULL) {
    size_t nlen = g->name_len <= GA_NAME_MAX ? g->name_len : GA_NAME_MAX;
    size_t slen = g->src_len <= GA_SRC_MAX ? g->src_len : GA_SRC_MAX;
    size_t k;
    for (k = 0u; k < nlen; k++)
      counts[(uint32_t)g->name[k] % d_in]++;
    /* Separator byte 0x00 always maps to bucket 0. */
    counts[0]++;
    for (k = 0u; k < slen; k++)
      counts[(uint32_t)g->src[k] % d_in]++;
  }

  for (i = 0u; i < d_in; i++)
    x_out[i] = (int8_t)(counts[i] > 127u ? 127u : counts[i]);
}

int64_t ga_score(const GaScorer *scorer, const int8_t *x) {
  int64_t s;
  uint32_t j;
  uint32_t i;

  if (scorer == NULL || x == NULL ||
      scorer->d_in < 1u || scorer->d_in > GA_DIN_MAX ||
      scorer->h < 1u || scorer->h > GA_H_MAX)
    return 0LL;

  s = (int64_t)scorer->b2;
  for (j = 0u; j < scorer->h; j++) {
    int64_t z = (int64_t)scorer->b1[j];
    int64_t hj;
    for (i = 0u; i < scorer->d_in; i++)
      z += (int64_t)scorer->w1[j][i] * (int64_t)x[i];
    hj = z > 0LL ? z : 0LL;
    s += (int64_t)scorer->w2[j] * hj;
  }
  return s;
}

static void ga_append(unsigned char *dst, size_t *len, size_t cap,
                      const unsigned char *src, size_t n) {
  size_t room;
  size_t take;
  if (*len >= cap || n == 0u || src == NULL)
    return;
  room = cap - *len;
  take = n < room ? n : room;
  memcpy(dst + *len, src, take);
  *len += take;
}

static void ga_window(size_t src_len, size_t cut, size_t max_len,
                      size_t *start_out, size_t *len_out) {
  size_t wstart = 0u;
  size_t wlen = src_len;
  if (wlen > max_len) {
    size_t half = max_len / 2u;
    wlen = max_len;
    if (cut > half) {
      wstart = cut - half;
      if (wstart > src_len - wlen)
        wstart = src_len - wlen;
    }
  }
  *start_out = wstart;
  *len_out = wlen;
}

static int ga_mutate(const NmodModel *model, uint32_t max_tok,
                     const GaGenome *parent, size_t cut,
                     GaGenome *child, Diag *diag) {
  static const unsigned char prefix[] = "notary-gov-mutate-v1\n";
  static const unsigned char nl = (unsigned char)'\n';
  unsigned char prompt[GA_SRC_MAX];
  unsigned char out[GA_MAX_TOKENS];
  size_t plen = 0u;
  size_t rem;
  size_t wstart = 0u;
  size_t wlen = 0u;
  size_t out_len = 0u;
  size_t clen = 0u;
  size_t tail;
  NmodStatus st;

  if (cut > parent->src_len)
    cut = parent->src_len;

  ga_append(prompt, &plen, sizeof prompt, prefix, sizeof prefix - 1u);
  ga_append(prompt, &plen, sizeof prompt, parent->name, parent->name_len);
  ga_append(prompt, &plen, sizeof prompt, &nl, 1u);
  rem = sizeof prompt - plen;
  ga_window(parent->src_len, cut, rem, &wstart, &wlen);
  ga_append(prompt, &plen, sizeof prompt, parent->src + wstart, wlen);

  st = nmod_infer(model, prompt, plen, max_tok, out, &out_len);
  if (st != NMOD_OK)
    return ga_fail(diag, nmod_code(st), "model inference failed during mutate");

  memset(child, 0, sizeof *child);
  child->name_len = parent->name_len;
  if (parent->name_len > 0u)
    memcpy(child->name, parent->name, parent->name_len);
  ga_append(child->src, &clen, GA_SRC_MAX, parent->src, cut);
  ga_append(child->src, &clen, GA_SRC_MAX, out, out_len);
  tail = parent->src_len - cut;
  ga_append(child->src, &clen, GA_SRC_MAX, parent->src + cut, tail);
  child->src_len = clen;
  return 1;
}

static int ga_crossover(const NmodModel *model, uint32_t max_tok,
                        const GaGenome *a, const GaGenome *b,
                        size_t ca, size_t cb,
                        GaGenome *child, Diag *diag) {
  static const unsigned char prefix[] = "notary-gov-cross-v1\n";
  static const unsigned char nl = (unsigned char)'\n';
  unsigned char prompt[GA_SRC_MAX];
  unsigned char out[GA_MAX_TOKENS];
  size_t plen = 0u;
  size_t rem;
  size_t rem_a;
  size_t rem_b;
  size_t a_start = 0u;
  size_t a_len = 0u;
  size_t b_start = 0u;
  size_t b_len = 0u;
  size_t out_len = 0u;
  size_t clen = 0u;
  size_t tail;
  NmodStatus st;

  if (ca > a->src_len)
    ca = a->src_len;
  if (cb > b->src_len)
    cb = b->src_len;

  ga_append(prompt, &plen, sizeof prompt, prefix, sizeof prefix - 1u);
  ga_append(prompt, &plen, sizeof prompt, a->name, a->name_len);
  ga_append(prompt, &plen, sizeof prompt, &nl, 1u);
  rem = plen < sizeof prompt ? sizeof prompt - plen : 0u;
  if (rem > 0u)
    rem -= 1u;
  rem_a = rem / 2u;
  rem_b = rem - rem_a;
  ga_window(a->src_len, ca, rem_a, &a_start, &a_len);
  ga_window(b->src_len, cb, rem_b, &b_start, &b_len);
  ga_append(prompt, &plen, sizeof prompt, a->src + a_start, a_len);
  ga_append(prompt, &plen, sizeof prompt, &nl, 1u);
  ga_append(prompt, &plen, sizeof prompt, b->src + b_start, b_len);

  st = nmod_infer(model, prompt, plen, max_tok, out, &out_len);
  if (st != NMOD_OK)
    return ga_fail(diag, nmod_code(st), "model inference failed during crossover");

  memset(child, 0, sizeof *child);
  child->name_len = a->name_len;
  if (a->name_len > 0u)
    memcpy(child->name, a->name, a->name_len);
  ga_append(child->src, &clen, GA_SRC_MAX, a->src, ca);
  ga_append(child->src, &clen, GA_SRC_MAX, out, out_len);
  tail = b->src_len - cb;
  ga_append(child->src, &clen, GA_SRC_MAX, b->src + cb, tail);
  child->src_len = clen;
  return 1;
}

static void ga_trace_digest(const GaGenome *slots, const int64_t *scores,
                            const uint8_t *valid, uint32_t pop,
                            unsigned char *buf,
                            unsigned char digest_out[SHA256_DIGEST]) {
  size_t off = 0u;
  uint32_t i;
  for (i = 0u; i < pop; i++) {
    ga_wr32(buf + off, (uint32_t)slots[i].name_len);
    off += 4u;
    if (slots[i].name_len > 0u) {
      memcpy(buf + off, slots[i].name, slots[i].name_len);
      off += slots[i].name_len;
    }
    ga_wr32(buf + off, (uint32_t)slots[i].src_len);
    off += 4u;
    if (slots[i].src_len > 0u) {
      memcpy(buf + off, slots[i].src, slots[i].src_len);
      off += slots[i].src_len;
    }
    ga_wri64(buf + off, scores[i]);
    off += 8u;
    buf[off++] = valid[i] ? 1u : 0u;
  }
  sha256(buf, off, digest_out);
}

int ga_run(const GaParams *params, GaResult *out, Diag *diag) {
  GaDrbg drbg;
  GaGenome *slots = NULL;
  GaGenome *next = NULL;
  unsigned char *trace_buf = NULL;
  size_t trace_cap;
  uint32_t pop;
  uint32_t gens;
  uint32_t d_in;
  uint32_t i;
  uint32_t g;

  if (params == NULL || out == NULL)
    return ga_fail(diag, "GOV_LIMIT", "null ga_run parameters or result");
  memset(out, 0, sizeof *out);

  if (params->model == NULL)
    return ga_fail(diag, "GOV_MODEL_FMT", "null model in ga_run");
  if (params->scorer == NULL ||
      params->scorer->d_in < 1u || params->scorer->d_in > GA_DIN_MAX ||
      params->scorer->h < 1u || params->scorer->h > GA_H_MAX)
    return ga_fail(diag, "GOV_SCORER", "invalid scorer in ga_run");
  if (params->base == NULL ||
      params->base->name_len < 1u || params->base->name_len > GA_NAME_MAX ||
      params->base->src_len > GA_SRC_MAX)
    return ga_fail(diag, "GOV_LIMIT", "invalid base genome in ga_run");
  if (params->max_tok < 1u || params->max_tok > GA_MAX_TOKENS)
    return ga_fail(diag, "GOV_LIMIT", "max_tok out of range 1..256");
  if (params->pop < 1u || params->pop > GA_POP_MAX)
    return ga_fail(diag, "GOV_LIMIT", "pop out of range 1..32");
  if (params->gens < 1u || params->gens > GA_GENS_MAX)
    return ga_fail(diag, "GOV_LIMIT", "gens out of range 1..64");
  if (params->valid == NULL)
    return ga_fail(diag, "GOV_LIMIT", "null validity callback in ga_run");

  pop = params->pop;
  gens = params->gens;
  d_in = params->scorer->d_in;

  trace_cap = (size_t)pop * (4u + (size_t)GA_NAME_MAX + 4u + (size_t)GA_SRC_MAX + 8u + 1u);
  slots = (GaGenome *)calloc((size_t)pop, sizeof(GaGenome));
  next = (GaGenome *)calloc((size_t)pop, sizeof(GaGenome));
  trace_buf = (unsigned char *)malloc(trace_cap);
  if (slots == NULL || next == NULL || trace_buf == NULL) {
    free(slots);
    free(next);
    free(trace_buf);
    return ga_fail(diag, "GOV_MEM", "out of memory in ga_run");
  }

  ga_drbg_init(&drbg, params->seed);

  /* Initial population: slot 0 = base genome; slots 1..pop-1 = mutate(base). */
  slots[0] = *params->base;
  for (i = 1u; i < pop; i++) {
    uint32_t cut = ga_below(&drbg, (uint32_t)params->base->src_len + 1u);
    if (!ga_mutate(params->model, params->max_tok, params->base, (size_t)cut, &slots[i], diag)) {
      free(slots);
      free(next);
      free(trace_buf);
      return 0;
    }
  }

  out->pop = pop;
  out->gens = gens;
  out->d_in = d_in;

  for (g = 0u; g < gens; g++) {
    uint32_t elite = 0u;
    uint8_t any_valid = 0u;

    for (i = 0u; i < pop; i++) {
      ga_features(&slots[i], d_in, out->x[i]);
      out->scores[i] = ga_score(params->scorer, out->x[i]);
      out->valid[i] = params->valid(params->valid_ctx, &slots[i]) ? 1u : 0u;
      if (out->valid[i]) {
        if (!any_valid || out->scores[i] > out->scores[elite]) {
          elite = i;
          any_valid = 1u;
        }
      }
    }

    out->trace[g].gen = g;
    out->trace[g].elite = elite;
    out->trace[g].elite_score = out->scores[elite];
    ga_trace_digest(slots, out->scores, out->valid, pop, trace_buf, out->trace[g].digest);

    if (g + 1u < gens) {
      GaGenome *tmp;
      next[0] = slots[elite];
      for (i = 1u; i < pop; i++) {
        uint32_t op = ga_below(&drbg, 2u);
        if (op == 0u) {
          uint32_t p = ga_below(&drbg, pop);
          uint32_t cut = ga_below(&drbg, (uint32_t)slots[p].src_len + 1u);
          if (!ga_mutate(params->model, params->max_tok, &slots[p], (size_t)cut, &next[i], diag)) {
            free(slots);
            free(next);
            free(trace_buf);
            return 0;
          }
        } else {
          uint32_t pa = ga_below(&drbg, pop);
          uint32_t pb = ga_below(&drbg, pop);
          uint32_t ca = ga_below(&drbg, (uint32_t)slots[pa].src_len + 1u);
          uint32_t cb = ga_below(&drbg, (uint32_t)slots[pb].src_len + 1u);
          if (!ga_crossover(params->model, params->max_tok, &slots[pa], &slots[pb],
                            (size_t)ca, (size_t)cb, &next[i], diag)) {
            free(slots);
            free(next);
            free(trace_buf);
            return 0;
          }
        }
      }
      tmp = slots;
      slots = next;
      next = tmp;
    } else {
      out->winner = elite;
      out->winner_score = out->scores[elite];
      out->winner_valid = any_valid;
      out->winner_genome = slots[elite];
    }
  }

  free(slots);
  free(next);
  free(trace_buf);
  return 1;
}

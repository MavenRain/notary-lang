/* Deterministic NMOD v1 / SCORER v1 fixture generator and check runner (S9 U2/U3).
 * Usage:
 *   build/govchecktool --gen OUT         write the deterministic 6,924-byte NMOD fixture
 *   build/govchecktool --gen-scorer OUT  write the deterministic 62-byte SCORER fixture
 *   build/govchecktool                   verify fixtures, pins, repeat, DRBG, GA, bad rows
 */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "base/sha256.h"
#include "front/base.h"
#include "front/check.h"
#include "front/front.h"
#include "front/gov.h"
#include "gov/ga.h"
#include "gov/model.h"
#include "gov/proof.h"
#include "plonkish.h"

#define FIX_DIM 8u
#define FIX_HIDDEN 16u
#define FIX_LAYERS 2u
#define FIX_HEADS 2u
#define FIX_SEQ 32u
#define FIX_SHIFT 6u
#define FIX_A_BYTES 5376u
#define FIX_B_COUNT 376u
#define FIX_TOTAL_BYTES 6924u
#define FIX_SCORER_DIN 8u
#define FIX_SCORER_H 4u
#define FIX_SCORER_BYTES 62u
#define GOV_CHECK_ROWS 60u

static const char PIN_FIXTURE_SHA[] = "fd543533801b5df71834d7fc3fefb2138af3a1234c4e7df72796fd4564e11883";
static const char PIN_OUTPUT_SHA[] = "68fed107878137c6443359a4cea63c4062eaf602fa6fdc7e0720bc9001898969";
static const char PIN_SCORER_SHA[] = "a52560703e602489d967adf981bb7e61654051018b9cade4b57b7aa227e23b63";
static const char PIN_GA_TRACE_SHA[] = "165ee391657dea861232a24c12bb20567f309444c2339de67fb8f089b09682f0";

static unsigned gov_ok;
static unsigned gov_fail;

static void wr32(unsigned char *p, uint32_t v) {
  p[0] = (unsigned char)(v & 0xffu);
  p[1] = (unsigned char)((v >> 8) & 0xffu);
  p[2] = (unsigned char)((v >> 16) & 0xffu);
  p[3] = (unsigned char)((v >> 24) & 0xffu);
}

static void wr64(unsigned char *p, uint64_t v) {
  wr32(p, (uint32_t)(v & 0xffffffffULL));
  wr32(p + 4u, (uint32_t)(v >> 32));
}

static void wri32(unsigned char *p, int32_t v) {
  uint32_t u = v >= 0 ? (uint32_t)v : (uint32_t)(4294967296LL + (int64_t)v);
  wr32(p, u);
}

static void hex_of(const unsigned char d[SHA256_DIGEST], char out[65]) {
  static const char digits[] = "0123456789abcdef";
  unsigned i;
  for (i = 0u; i < SHA256_DIGEST; i++) {
    out[2u * i] = digits[(d[i] >> 4) & 0xfu];
    out[2u * i + 1u] = digits[d[i] & 0xfu];
  }
  out[64] = '\0';
}

typedef struct {
  uint64_t ctr;
  unsigned pos;
  unsigned char blk[SHA256_DIGEST];
} FixStream;

static void stream_init(FixStream *s) {
  s->ctr = 0ULL;
  s->pos = SHA256_DIGEST;
  memset(s->blk, 0, sizeof s->blk);
}

static unsigned char stream_byte(FixStream *s) {
  if (s->pos >= SHA256_DIGEST) {
    static const unsigned char tag[] = "notary.gov.fixture.v1";
    unsigned char in[sizeof tag + 8u];
    memcpy(in, tag, sizeof tag);
    wr64(in + sizeof tag, s->ctr++);
    sha256(in, sizeof in, s->blk);
    s->pos = 0u;
  }
  return s->blk[s->pos++];
}

static void build_fixture(unsigned char out[FIX_TOTAL_BYTES]) {
  FixStream st;
  size_t off = 0u;
  unsigned i;
  unsigned l;

  stream_init(&st);
  out[0] = 'N';
  out[1] = 'M';
  out[2] = 'O';
  out[3] = 'D';
  wr32(out + 4u, NMOD_VERSION);
  wr32(out + 8u, FIX_DIM);
  wr32(out + 12u, FIX_HIDDEN);
  wr32(out + 16u, FIX_LAYERS);
  wr32(out + 20u, FIX_HEADS);
  wr32(out + 24u, NMOD_VOCAB_SIZE);
  wr32(out + 28u, FIX_SEQ);
  wr32(out + 32u, FIX_SHIFT);
  wr64(out + 36u, (uint64_t)FIX_TOTAL_BYTES);
  off = NMOD_HEADER_BYTES;

  for (i = 0u; i < FIX_A_BYTES; i++) {
    unsigned b = (unsigned)stream_byte(&st);
    int val = (int)(b % 255u) - 127;
    out[off++] = (unsigned char)(val < 0 ? val + 256 : val);
  }

  for (l = 0u; l < FIX_LAYERS; l++) {
    unsigned n_bias = 5u * FIX_DIM + FIX_HIDDEN;
    for (i = 0u; i < n_bias; i++) {
      unsigned lo = (unsigned)stream_byte(&st);
      unsigned hi = (unsigned)stream_byte(&st);
      unsigned u = lo | (hi << 8);
      int32_t bv = (int32_t)(u % 2049u) - 1024;
      wri32(out + off, bv);
      off += 4u;
    }
    for (i = 0u; i < 4u; i++) {
      wri32(out + off, 64);
      off += 4u;
    }
  }

  for (i = 0u; i < NMOD_VOCAB_SIZE; i++) {
    unsigned lo = (unsigned)stream_byte(&st);
    unsigned hi = (unsigned)stream_byte(&st);
    unsigned u = lo | (hi << 8);
    int32_t bv = (int32_t)(u % 2049u) - 1024;
    wri32(out + off, bv);
    off += 4u;
  }
}

static void check_row(int cond, const char *label, const char *detail) {
  if (cond) {
    printf("ok %s: %s\n", label, detail);
    gov_ok++;
  } else {
    printf("FAIL %s: %s\n", label, detail);
    gov_fail++;
  }
}

static void check_bad_status(const char *label, const unsigned char *buf, size_t len, NmodStatus want) {
  NmodHeader hdr;
  NmodStatus got = nmod_validate(buf, len, &hdr);
  if (got == want) {
    printf("ok %s: %s\n", label, nmod_code(got));
    gov_ok++;
  } else {
    printf("FAIL %s: want %s, got %s\n", label, nmod_code(want), nmod_code(got));
    gov_fail++;
  }
}

static int read_file_exact(const char *path, unsigned char **buf_out, size_t *len_out) {
  FILE *f = fopen(path, "rb");
  long sz;
  unsigned char *buf;
  if (f == NULL)
    return 0;
  if (fseek(f, 0, SEEK_END) != 0) {
    fclose(f);
    return 0;
  }
  sz = ftell(f);
  if (sz < 0) {
    fclose(f);
    return 0;
  }
  rewind(f);
  buf = (unsigned char *)malloc(sz > 0 ? (size_t)sz : 1u);
  if (buf == NULL) {
    fclose(f);
    return 0;
  }
  if (sz > 0 && fread(buf, 1u, (size_t)sz, f) != (size_t)sz) {
    free(buf);
    fclose(f);
    return 0;
  }
  fclose(f);
  *buf_out = buf;
  *len_out = (size_t)sz;
  return 1;
}

static int test_tie_break(void) {
  /* Tiny NMOD: dim=2, hidden=2, layers=1, heads=1, seq=4, shift=0.
   * A = 512*2 + 4*2 + 1*(4*4 + 2*4) = 1024 + 8 + 24 = 1056.
   * Bn = 1*(10 + 2 + 4) + 256 = 272. Total = 44 + 1056 + 1088 = 2188. */
  unsigned char img[2188];
  size_t b_off = NMOD_HEADER_BYTES + 1056u;
  size_t scales_off = b_off + 4u * 12u;
  size_t bout_off = b_off + 4u * 16u;
  NmodModel m;
  unsigned char out1[2];
  unsigned char out2[2];
  size_t len1 = 0u;
  size_t len2 = 0u;
  unsigned i;

  memset(img, 0, sizeof img);
  img[0] = 'N';
  img[1] = 'M';
  img[2] = 'O';
  img[3] = 'D';
  wr32(img + 4u, NMOD_VERSION);
  wr32(img + 8u, 2u);
  wr32(img + 12u, 2u);
  wr32(img + 16u, 1u);
  wr32(img + 20u, 1u);
  wr32(img + 24u, NMOD_VOCAB_SIZE);
  wr32(img + 28u, 4u);
  wr32(img + 32u, 0u);
  wr64(img + 36u, (uint64_t)sizeof img);
  for (i = 0u; i < 4u; i++)
    wri32(img + scales_off + 4u * i, 1);

  if (nmod_load(img, sizeof img, &m) != NMOD_OK)
    return 0;
  if (nmod_infer(&m, NULL, 0u, 2u, out1, &len1) != NMOD_OK || len1 != 2u || out1[0] != 0u || out1[1] != 0u) {
    nmod_free(&m);
    return 0;
  }
  nmod_free(&m);

  wri32(img + bout_off + 4u * 5u, 10);
  wri32(img + bout_off + 4u * 9u, 10);
  if (nmod_load(img, sizeof img, &m) != NMOD_OK)
    return 0;
  if (nmod_infer(&m, NULL, 0u, 2u, out2, &len2) != NMOD_OK || len2 != 2u || out2[0] != 5u || out2[1] != 5u) {
    nmod_free(&m);
    return 0;
  }
  nmod_free(&m);
  return 1;
}

static void wri16(unsigned char *p, int16_t v) {
  uint32_t u = v >= 0 ? (uint32_t)v : (uint32_t)(65536 + (int32_t)v);
  p[0] = (unsigned char)(u & 0xffu);
  p[1] = (unsigned char)((u >> 8) & 0xffu);
}

static void build_scorer_fixture(unsigned char out[FIX_SCORER_BYTES]) {
  static const unsigned char tag[] = "notary.gov.scorer.fixture.v1";
  unsigned char seed[GA_SEED_BYTES];
  GaDrbg drbg;
  size_t off = 0u;
  unsigned i;

  sha256(tag, sizeof tag - 1u, seed);
  ga_drbg_init(&drbg, seed);

  out[0] = 'N';
  out[1] = 'S';
  out[2] = 'C';
  out[3] = 'R';
  wr32(out + 4u, GA_SCORER_VERSION);
  wr32(out + 8u, FIX_SCORER_DIN);
  wr32(out + 12u, FIX_SCORER_H);
  off = GA_SCORER_HEADER_BYTES;

  for (i = 0u; i < FIX_SCORER_H * FIX_SCORER_DIN; i++) {
    int v = (int)((unsigned)ga_drbg_byte(&drbg) % 17u) - 8;
    out[off++] = (unsigned char)(v < 0 ? v + 256 : v);
  }
  for (i = 0u; i < FIX_SCORER_H; i++) {
    unsigned lo = (unsigned)ga_drbg_byte(&drbg);
    unsigned hi = (unsigned)ga_drbg_byte(&drbg);
    int16_t bv = (int16_t)((int)((lo | (hi << 8)) % 129u) - 64);
    wri16(out + off, bv);
    off += 2u;
  }
  for (i = 0u; i < FIX_SCORER_H; i++) {
    int v = (int)((unsigned)ga_drbg_byte(&drbg) % 17u) - 8;
    out[off++] = (unsigned char)(v < 0 ? v + 256 : v);
  }
  {
    unsigned lo = (unsigned)ga_drbg_byte(&drbg);
    unsigned hi = (unsigned)ga_drbg_byte(&drbg);
    int16_t bv = (int16_t)((int)((lo | (hi << 8)) % 129u) - 64);
    wri16(out + off, bv);
    off += 2u;
  }
}

static void check_bad_scorer(const char *label, const unsigned char *buf, size_t len) {
  GaScorer sc;
  Diag d;
  int rc;
  diag_init(&d);
  rc = ga_scorer_load(buf, len, &sc, &d);
  if (rc == 0 && d.set && d.code != NULL && strcmp(d.code, "GOV_SCORER") == 0) {
    printf("ok %s: %s\n", label, d.code);
    gov_ok++;
  } else {
    printf("FAIL %s: want rc=0 GOV_SCORER, got rc=%d code=%s\n",
           label, rc, d.set && d.code != NULL ? d.code : "none");
    gov_fail++;
  }
}

static int valid_always_one(void *ctx, const GaGenome *g) {
  (void)ctx;
  (void)g;
  return 1;
}

static int valid_always_zero(void *ctx, const GaGenome *g) {
  (void)ctx;
  (void)g;
  return 0;
}

static int valid_not_base(void *ctx, const GaGenome *g) {
  const GaGenome *base = (const GaGenome *)ctx;
  if (g->src_len == base->src_len &&
      (base->src_len == 0u || memcmp(g->src, base->src, base->src_len) == 0))
    return 0;
  return 1;
}

static int test_drbg_repeat(void) {
  static const unsigned char tag_a[] = "notary.gov.drbg.seed.a";
  static const unsigned char tag_b[] = "notary.gov.drbg.seed.b";
  static const uint32_t mods[] = {2u, 3u, 7u, 13u, 32u, 4097u};
  unsigned char seed_a[GA_SEED_BYTES];
  unsigned char seed_b[GA_SEED_BYTES];
  GaDrbg a1;
  GaDrbg a2;
  GaDrbg b;
  unsigned char bytes_a1[72];
  unsigned char bytes_a2[72];
  unsigned char bytes_b[72];
  unsigned i;

  sha256(tag_a, sizeof tag_a - 1u, seed_a);
  sha256(tag_b, sizeof tag_b - 1u, seed_b);
  ga_drbg_init(&a1, seed_a);
  ga_drbg_init(&a2, seed_a);
  ga_drbg_init(&b, seed_b);

  for (i = 0u; i < sizeof bytes_a1; i++) {
    bytes_a1[i] = ga_drbg_byte(&a1);
    bytes_a2[i] = ga_drbg_byte(&a2);
    bytes_b[i] = ga_drbg_byte(&b);
  }
  if (memcmp(bytes_a1, bytes_a2, sizeof bytes_a1) != 0)
    return 0;
  if (memcmp(bytes_a1, bytes_b, sizeof bytes_a1) == 0)
    return 0;

  if (ga_below(&a1, 0u) != 0u || ga_below(&a1, 1u) != 0u)
    return 0;
  for (i = 0u; i < 64u; i++) {
    uint32_t n = mods[i % (unsigned)(sizeof mods / sizeof mods[0])];
    uint32_t v1 = ga_below(&a1, n);
    uint32_t v2 = ga_below(&a2, n);
    if (v1 != v2 || v1 >= n)
      return 0;
  }
  return 1;
}

static int test_features_score(void) {
  GaGenome g;
  int8_t x[GA_DIN_MAX];
  static const int8_t want_x[8] = {127, 1, 1, 3, 0, 0, 0, 1};
  GaScorer sc;
  int8_t x2[2] = {5, 1};
  int8_t x64[GA_DIN_MAX];
  uint32_t i;
  uint32_t j;

  memset(&g, 0, sizeof g);
  g.name[0] = (unsigned char)'a'; /* 97 % 8 = 1 */
  g.name[1] = (unsigned char)'b'; /* 98 % 8 = 2 */
  g.name_len = 2u;
  for (i = 0u; i < 130u; i++)
    g.src[i] = 8u; /* 8 % 8 = 0, saturates bucket 0 with separator 0x00 */
  g.src[130] = 3u;
  g.src[131] = 3u;
  g.src[132] = 3u;
  g.src[133] = 255u; /* 255 % 8 = 7 */
  g.src_len = 134u;

  ga_features(&g, 8u, x);
  for (i = 0u; i < 8u; i++) {
    if (x[i] != want_x[i])
      return 0;
  }

  /* Hand-computed 2-layer ReLU MLP:
   * z0 = -10 + 3*5 + (-2)*1 = 3 -> h0 = 3
   * z1 = -20 + 1*5 + 2*1 = -13 -> h1 = 0
   * s = 100 + (-4)*3 + 7*0 = 88 */
  memset(&sc, 0, sizeof sc);
  sc.d_in = 2u;
  sc.h = 2u;
  sc.w1[0][0] = 3;
  sc.w1[0][1] = -2;
  sc.w1[1][0] = 1;
  sc.w1[1][1] = 2;
  sc.b1[0] = -10;
  sc.b1[1] = -20;
  sc.w2[0] = -4;
  sc.w2[1] = 7;
  sc.b2 = 100;
  if (ga_score(&sc, x2) != 88LL)
    return 0;

  /* 64-bit score range check (> 2^33, < 2^34, no int32 truncation). */
  memset(&sc, 0, sizeof sc);
  sc.d_in = 64u;
  sc.h = 64u;
  sc.b2 = 32767;
  for (j = 0u; j < 64u; j++) {
    sc.b1[j] = 32767;
    sc.w2[j] = 127;
    for (i = 0u; i < 64u; i++)
      sc.w1[j][i] = 127;
  }
  for (i = 0u; i < 64u; i++)
    x64[i] = 127;
  if (ga_score(&sc, x64) != 8656539711LL)
    return 0;

  return 1;
}

static int ga_results_equal(const GaResult *a, const GaResult *b) {
  uint32_t i;
  uint32_t g;
  if (a->pop != b->pop || a->gens != b->gens || a->d_in != b->d_in ||
      a->winner != b->winner || a->winner_score != b->winner_score ||
      a->winner_valid != b->winner_valid)
    return 0;
  if (a->winner_genome.name_len != b->winner_genome.name_len ||
      a->winner_genome.src_len != b->winner_genome.src_len)
    return 0;
  if (a->winner_genome.name_len > 0u &&
      memcmp(a->winner_genome.name, b->winner_genome.name, a->winner_genome.name_len) != 0)
    return 0;
  if (a->winner_genome.src_len > 0u &&
      memcmp(a->winner_genome.src, b->winner_genome.src, a->winner_genome.src_len) != 0)
    return 0;
  for (i = 0u; i < a->pop; i++) {
    if (a->valid[i] != b->valid[i] || a->scores[i] != b->scores[i] ||
        memcmp(a->x[i], b->x[i], a->d_in) != 0)
      return 0;
  }
  for (g = 0u; g < a->gens; g++) {
    if (a->trace[g].gen != b->trace[g].gen ||
        a->trace[g].elite != b->trace[g].elite ||
        a->trace[g].elite_score != b->trace[g].elite_score ||
        memcmp(a->trace[g].digest, b->trace[g].digest, SHA256_DIGEST) != 0)
      return 0;
  }
  return 1;
}

static int test_ga_select_valid_tie(const NmodModel *model, const GaScorer *scorer,
                                    const GaGenome *base, const unsigned char seed[GA_SEED_BYTES]) {
  GaParams p;
  GaResult r;
  GaScorer zero_sc;
  Diag d;
  uint32_t i;

  /* 1. Reject base genome: slot 0 invalid in gen 0, winner must be valid and argmax. */
  memset(&p, 0, sizeof p);
  p.model = model;
  p.scorer = scorer;
  p.base = base;
  memcpy(p.seed, seed, GA_SEED_BYTES);
  p.max_tok = 8u;
  p.pop = 4u;
  p.gens = 2u;
  p.valid = valid_not_base;
  p.valid_ctx = (void *)(uintptr_t)base;
  diag_init(&d);
  if (!ga_run(&p, &r, &d) || !r.winner_valid || !r.valid[r.winner])
    return 0;
  for (i = 0u; i < r.pop; i++) {
    if (r.valid[i]) {
      if (i < r.winner && r.scores[i] >= r.winner_score)
        return 0;
      if (i >= r.winner && r.scores[i] > r.winner_score)
        return 0;
    }
  }

  /* 2. All invalid: elite falls back to slot 0 with winner_valid == 0. */
  p.valid = valid_always_zero;
  p.valid_ctx = NULL;
  diag_init(&d);
  if (!ga_run(&p, &r, &d) || r.winner != 0u || r.winner_valid != 0u ||
      r.trace[0].elite != 0u || r.trace[1].elite != 0u)
    return 0;

  /* 3. All scores tied at 0: lowest valid index breaks ties. */
  memset(&zero_sc, 0, sizeof zero_sc);
  zero_sc.d_in = 8u;
  zero_sc.h = 1u;
  p.scorer = &zero_sc;
  p.gens = 1u;
  p.valid = valid_always_one;
  p.valid_ctx = NULL;
  diag_init(&d);
  if (!ga_run(&p, &r, &d) || r.winner != 0u || !r.winner_valid || r.winner_score != 0LL)
    return 0;

  p.valid = valid_not_base;
  p.valid_ctx = (void *)(uintptr_t)base;
  diag_init(&d);
  if (!ga_run(&p, &r, &d) || r.winner != 1u || !r.winner_valid || r.valid[0] != 0u)
    return 0;

  return 1;
}

static int check_ga_limit_refusal(const GaParams *p) {
  GaResult r;
  Diag d;
  diag_init(&d);
  return ga_run(p, &r, &d) == 0 && d.set && d.code != NULL && strcmp(d.code, "GOV_LIMIT") == 0;
}

static int test_ga_bad_limits(const NmodModel *model, const GaScorer *scorer,
                              const GaGenome *base, const unsigned char seed[GA_SEED_BYTES]) {
  GaParams p;
  GaGenome bad_base;

  memset(&p, 0, sizeof p);
  p.model = model;
  p.scorer = scorer;
  p.base = base;
  memcpy(p.seed, seed, GA_SEED_BYTES);
  p.max_tok = 8u;
  p.pop = 4u;
  p.gens = 2u;
  p.valid = valid_always_one;

  p.pop = 0u;
  if (!check_ga_limit_refusal(&p))
    return 0;
  p.pop = GA_POP_MAX + 1u;
  if (!check_ga_limit_refusal(&p))
    return 0;
  p.pop = 4u;

  p.gens = 0u;
  if (!check_ga_limit_refusal(&p))
    return 0;
  p.gens = GA_GENS_MAX + 1u;
  if (!check_ga_limit_refusal(&p))
    return 0;
  p.gens = 2u;

  p.max_tok = 0u;
  if (!check_ga_limit_refusal(&p))
    return 0;
  p.max_tok = GA_MAX_TOKENS + 1u;
  if (!check_ga_limit_refusal(&p))
    return 0;
  p.max_tok = 8u;

  bad_base = *base;
  bad_base.name_len = 0u;
  p.base = &bad_base;
  if (!check_ga_limit_refusal(&p))
    return 0;
  p.base = base;

  p.valid = NULL;
  if (!check_ga_limit_refusal(&p))
    return 0;

  return 1;
}

/* ---- Selection proof (S9 U3): gov_proof_build, cir_check, plonkish_write ---- */

#define PROOF_ARENA_LIMIT ((size_t)64u << 20)
#define PROOF_FIX_POP 4u
#define PROOF_FIX_COPIES 241u
#define PROOF_FIX_DIGEST "d3e51b251f8c87ec183b64a0a8fccf9826a85bdb0a46b4bb111e9e6503465050"
#define PROOF_SPREAD 31u
#define PROOF_FLOOR_GAP 1000
#define PROOF_BIG_DIN 64u
#define PROOF_BIG_H 29u

static unsigned char proof_colbuf[GOV_PROOF_TABLE_ROWS * 32u];

/* Sets the winner of RES to the valid argmax with the lowest index. */
static void proof_pick(const GaScorer *sc, GaResult *res) {
  uint32_t i;
  res->winner = 0u;
  res->winner_score = 0;
  res->winner_valid = 0;
  for (i = 0; i < res->pop; i++) {
    int64_t s = ga_score(sc, res->x[i]);
    res->scores[i] = s;
    if (res->valid[i] == 1 && (res->winner_valid == 0 || s > res->winner_score)) {
      res->winner = i;
      res->winner_score = s;
      res->winner_valid = 1;
    }
  }
}

/* POP valid slots of fixed features. SPREAD 0 gives equal slots. */
static void proof_fill(const GaScorer *sc, uint32_t pop, uint32_t spread, GaResult *res) {
  uint32_t i, k;
  memset(res, 0, sizeof *res);
  res->pop = pop;
  res->d_in = sc->d_in;
  for (i = 0; i < pop; i++) {
    for (k = 0; k < sc->d_in; k++)
      res->x[i][k] = (int8_t)((int)((i * spread + k * 17u + 3u) % 255u) - 127);
    res->valid[i] = 1;
  }
  proof_pick(sc, res);
}

/* A scorer of 64 inputs and H hidden units with fixed weights. */
static void proof_big_scorer(uint32_t h, GaScorer *sc) {
  uint32_t j, k;
  memset(sc, 0, sizeof *sc);
  sc->d_in = PROOF_BIG_DIN;
  sc->h = h;
  for (j = 0; j < h; j++) {
    for (k = 0; k < PROOF_BIG_DIN; k++)
      sc->w1[j][k] = (int8_t)((int)((j * 7u + k * 13u + 5u) % 255u) - 127);
    sc->b1[j] = (int16_t)((int)((j * 1021u) % 2001u) - 1000);
    sc->w2[j] = (int8_t)((int)((j * 29u + 11u) % 255u) - 127);
  }
  sc->b2 = 77;
}

/* 1 = build and check pass, 0 = the build refuses, -1 = the check refuses.
 * CODE gets the diagnostic code, USED the arena bytes after the build. */
static int proof_try(const GaScorer *sc, const GaResult *res, int64_t floor, const char **code, size_t *used) {
  Arena arena;
  Diag diag;
  CirCircuit c;
  int built;
  int rc = 0;
  arena_init(&arena, PROOF_ARENA_LIMIT);
  diag_init(&diag);
  memset(&c, 0, sizeof c);
  built = gov_proof_build(sc, res, floor, &c, &arena, &diag);
  *used = arena.used_bytes;
  if (built)
    rc = gov_proof_check(&c, &diag) ? 1 : -1;
  *code = diag.set ? diag.code : "";
  arena_release(&arena);
  return rc;
}

static void proof_col_digest(const CirVal *col, uint32_t n, unsigned char *out) {
  uint32_t r, w, b;
  for (r = 0; r < n; r++)
    for (w = 0; w < 4u; w++)
      for (b = 0; b < 8u; b++)
        proof_colbuf[r * 32u + w * 8u + b] = (unsigned char)(col[r].w[w] >> (8u * b));
  sha256(proof_colbuf, (size_t)n * 32u, out);
}

/* SHA-256 over the column digests of all advice, fixed and public values of
 * a circuit of the fixture size. Returns 0 for any other size. */
static int proof_digest(const CirCircuit *c, char hex[65]) {
  unsigned char all[(GOV_PROOF_ADVICE + GOV_PROOF_FIXED + 1u) * SHA256_DIGEST];
  unsigned char d[SHA256_DIGEST];
  uint32_t col;
  hex[0] = '\0';
  if (c->used_rows != GOV_PROOF_TABLE_ROWS || c->advice_count != GOV_PROOF_ADVICE ||
      c->fixed_count != GOV_PROOF_FIXED || c->public_count > GOV_PROOF_TABLE_ROWS)
    return 0;
  for (col = 0; col < GOV_PROOF_ADVICE; col++)
    proof_col_digest(c->advice[col], c->used_rows, all + col * SHA256_DIGEST);
  for (col = 0; col < GOV_PROOF_FIXED; col++)
    proof_col_digest(c->fixed[col], c->used_rows, all + (GOV_PROOF_ADVICE + col) * SHA256_DIGEST);
  proof_col_digest(c->instance[0], c->public_count, all + (GOV_PROOF_ADVICE + GOV_PROOF_FIXED) * SHA256_DIGEST);
  sha256(all, sizeof all, d);
  hex_of(d, hex);
  return 1;
}

/* Writes the PLONKish JSON of the fixture proof to PATH. */
static int proof_emit(const unsigned char *sc_bytes, const char *path) {
  static GaScorer sc;
  static GaResult res;
  Arena arena;
  Diag diag;
  CirCircuit c;
  CirProgram prog;
  FILE *f;
  int ok;
  diag_init(&diag);
  if (!ga_scorer_load(sc_bytes, FIX_SCORER_BYTES, &sc, &diag)) {
    fprintf(stderr, "govchecktool: scorer fixture does not load\n");
    return 0;
  }
  proof_fill(&sc, PROOF_FIX_POP, PROOF_SPREAD, &res);
  arena_init(&arena, PROOF_ARENA_LIMIT);
  memset(&c, 0, sizeof c);
  memset(&prog, 0, sizeof prog);
  ok = gov_proof_build(&sc, &res, res.winner_score - PROOF_FLOOR_GAP, &c, &arena, &diag) &&
       gov_proof_check(&c, &diag);
  prog.field = CIR_FIELD_BN254;
  prog.mode = CIR_MODE_PLONKISH;
  prog.circuits = &c;
  prog.circuit_count = 1u;
  f = ok ? fopen(path, "wb") : NULL;
  ok = f != NULL && plonkish_write(&prog, f, &diag);
  if (f != NULL && fclose(f) != 0)
    ok = 0;
  arena_release(&arena);
  if (!ok)
    fprintf(stderr, "govchecktool: failed to write %s: %s\n", path, diag.set ? diag.msg : "file error");
  return ok;
}

static void test_proof(const unsigned char *sc_bytes) {
  static GaScorer sc;
  static GaScorer big;
  static GaResult res;
  static GaResult alt;
  Arena arena;
  Diag diag;
  CirCircuit c;
  const char *code = "";
  size_t used = 0u;
  char detail[200];
  char hex[65];
  int64_t floor_v;
  uint32_t lo, i;
  int built, rc, ok;

  hex[0] = '\0';
  check_row(gov_proof_rows(8u, 4u, 4u) == 237u && gov_proof_rows(64u, 29u, 32u) == 63429u &&
            gov_proof_rows(64u, 30u, 32u) == 65605u && gov_proof_rows(0u, 4u, 4u) == 0u &&
            gov_proof_rows(65u, 4u, 4u) == 0u && gov_proof_rows(8u, 0u, 4u) == 0u &&
            gov_proof_rows(8u, 65u, 4u) == 0u && gov_proof_rows(8u, 4u, 0u) == 0u &&
            gov_proof_rows(8u, 4u, 33u) == 0u && gov_proof_public_count(8u, 4u) == 40u,
            "proof-rows", "237 / 63429 / 65605");

  diag_init(&diag);
  if (!ga_scorer_load(sc_bytes, FIX_SCORER_BYTES, &sc, &diag)) {
    check_row(0, "proof-fixture-build", "scorer load");
    return;
  }
  proof_fill(&sc, PROOF_FIX_POP, PROOF_SPREAD, &res);
  floor_v = res.winner_score - PROOF_FLOOR_GAP;
  lo = 0u;
  for (i = 1u; i < res.pop; i++)
    lo = res.scores[i] < res.scores[lo] ? i : lo;

  /* Fixture point: D_in 8, H 4, pop 4. */
  arena_init(&arena, PROOF_ARENA_LIMIT);
  diag_init(&diag);
  memset(&c, 0, sizeof c);
  built = gov_proof_build(&sc, &res, floor_v, &c, &arena, &diag);
  snprintf(detail, sizeof detail, "used_rows %u k %u rows %u public %u copies %u bytes %lu",
           (unsigned)c.used_rows, (unsigned)c.k, (unsigned)c.rows, (unsigned)c.public_count,
           (unsigned)c.copy_count, (unsigned long)arena.used_bytes);
  check_row(built && c.used_rows == 4096u && c.k == 13u && c.rows == 8192u && c.public_count == 40u &&
            c.advice_count == GOV_PROOF_ADVICE && c.fixed_count == GOV_PROOF_FIXED &&
            c.instance_count == 1u && c.gate_count == 9u && c.lookup_count == 3u &&
            c.copy_count == PROOF_FIX_COPIES,
            "proof-fixture-build", detail);
  check_row(built && gov_proof_check(&c, &diag), "proof-fixture-check", diag.set ? diag.msg : "cir_check PASS");
  check_row(built && proof_digest(&c, hex) && strcmp(hex, PROOF_FIX_DIGEST) == 0, "proof-fixture-digest", hex);
  ok = 0;
  if (built) {
    c.advice[0][0] = cir_val_u64(CIR_FIELD_BN254, 70000u);
    diag_init(&diag);
    ok = !gov_proof_check(&c, &diag) && diag.set && strcmp(diag.code, "GOV_PROOF") == 0;
  }
  check_row(ok, "proof-witness-tamper", "GOV_PROOF");
  arena_release(&arena);

  rc = proof_try(&sc, &res, res.winner_score, &code, &used);
  check_row(rc == 1, "proof-floor-equal", "floor == score");

  alt = res;
  alt.valid[alt.winner] = 0;
  proof_pick(&sc, &alt);
  rc = proof_try(&sc, &alt, alt.winner_score, &code, &used);
  check_row(rc == 1 && alt.winner_valid == 1 && alt.winner != res.winner && alt.winner_score < res.winner_score,
            "proof-invalid-top-skipped", "top score with validity 0");

  proof_fill(&sc, PROOF_FIX_POP, 0u, &alt);
  rc = proof_try(&sc, &alt, alt.winner_score, &code, &used);
  check_row(rc == 1 && alt.winner == 0u, "proof-tie-lowest", "equal scores, winner 0");
  alt.winner = 2u;
  rc = proof_try(&sc, &alt, alt.winner_score, &code, &used);
  check_row(rc == -1 && strcmp(code, "GOV_PROOF") == 0, "proof-tie-higher-refused", "GOV_PROOF");

  alt = res;
  alt.winner = lo;
  alt.winner_score = res.scores[lo];
  rc = proof_try(&sc, &alt, alt.winner_score, &code, &used);
  check_row(res.scores[lo] < res.winner_score && rc == -1 && strcmp(code, "GOV_PROOF") == 0,
            "proof-wrong-winner", "GOV_PROOF");

  alt = res;
  alt.winner_score = res.winner_score + 1;
  rc = proof_try(&sc, &alt, floor_v, &code, &used);
  check_row(rc == -1 && strcmp(code, "GOV_PROOF") == 0, "proof-tampered-score", "GOV_PROOF");

  alt = res;
  alt.winner = lo;
  rc = proof_try(&sc, &alt, floor_v, &code, &used);
  check_row(lo != res.winner && rc == -1 && strcmp(code, "GOV_PROOF") == 0, "proof-tampered-winner", "GOV_PROOF");

  alt = res;
  alt.winner_valid = 0;
  rc = proof_try(&sc, &alt, floor_v, &code, &used);
  ok = rc == 0 && used == 0u && strcmp(code, "GOV_PROOF") == 0;
  alt = res;
  alt.valid[alt.winner] = 0;
  rc = proof_try(&sc, &alt, floor_v, &code, &used);
  check_row(ok && rc == 0 && used == 0u && strcmp(code, "GOV_PROOF") == 0, "proof-winner-not-valid", "GOV_PROOF");

  rc = proof_try(&sc, &res, res.winner_score + 1, &code, &used);
  check_row(rc == 0 && used == 0u && strcmp(code, "GOV_PROOF") == 0, "proof-below-floor", "GOV_PROOF");

  rc = proof_try(&sc, &res, -GOV_PROOF_FLOOR_MAX - 1, &code, &used);
  ok = rc == 0 && used == 0u && strcmp(code, "GOV_PROOF") == 0;
  rc = proof_try(&sc, &res, GOV_PROOF_FLOOR_MAX + 1, &code, &used);
  ok = ok && rc == 0 && used == 0u && strcmp(code, "GOV_PROOF") == 0;
  rc = proof_try(&sc, &res, -GOV_PROOF_FLOOR_MAX, &code, &used);
  check_row(ok && rc == 1, "proof-floor-range", "|floor| <= 2^34");

  /* Largest fit: D_in 64, H 29, pop 32. */
  proof_big_scorer(PROOF_BIG_H, &big);
  proof_fill(&big, GA_POP_MAX, PROOF_SPREAD, &alt);
  arena_init(&arena, PROOF_ARENA_LIMIT);
  diag_init(&diag);
  memset(&c, 0, sizeof c);
  built = gov_proof_build(&big, &alt, alt.winner_score, &c, &arena, &diag);
  snprintf(detail, sizeof detail, "used_rows %u k %u rows %u copies %u bytes %lu",
           (unsigned)c.used_rows, (unsigned)c.k, (unsigned)c.rows, (unsigned)c.copy_count,
           (unsigned long)arena.used_bytes);
  check_row(built && c.used_rows == 63429u && c.k == 16u && c.rows == 65536u &&
            c.used_rows + CIR_PLONKISH_BLINDING <= c.rows && arena.used_bytes <= PROOF_ARENA_LIMIT,
            "proof-largest-build", detail);
  check_row(built && gov_proof_check(&c, &diag), "proof-largest-check", diag.set ? diag.msg : "cir_check PASS");
  arena_release(&arena);

  /* Over by 1 hidden unit: D_in 64, H 30, pop 32. */
  proof_big_scorer(PROOF_BIG_H + 1u, &big);
  proof_fill(&big, GA_POP_MAX, PROOF_SPREAD, &alt);
  rc = proof_try(&big, &alt, alt.winner_score, &code, &used);
  check_row(rc == 0 && used == 0u && strcmp(code, "GOV_PROOF") == 0, "proof-over-by-one",
            "GOV_PROOF before any allocation");
}

/* ---- S9 U4: --check-rows in-process driver & E-8/E-9 boundary checks ---- */

#define GOV_U4_CHECK_ROWS 25u
#define GOV_U4_ARENA_BYTES ((size_t)64u << 20)

static int u4_check_src(const char *src, const char *want_code) {
  Arena arena;
  Diag diag;
  DeclList decls;
  Machine m;
  int ok;

  arena_init(&arena, GOV_U4_ARENA_BYTES);
  diag_init(&diag);
  ok = front_load(&arena, "<govcheck>", src, strlen(src), &decls, &diag) &&
       check_program(&arena, &decls, &m, &diag, CHECK_GUEST);
  if (want_code == NULL) {
    arena_release(&arena);
    return ok && !diag.set;
  }
  ok = !ok && diag.set && diag.code != NULL && strcmp(diag.code, want_code) == 0;
  arena_release(&arena);
  return ok;
}

static int u4_load_machine(const char *path, Arena *arena, Machine *m) {
  unsigned char *buf = NULL;
  size_t len = 0u;
  Diag diag;
  DeclList decls;
  int ok;

  if (!read_file_exact(path, &buf, &len))
    return 0;
  diag_init(&diag);
  ok = front_load(arena, path, (const char *)buf, len, &decls, &diag) &&
       check_program(arena, &decls, m, &diag, CHECK_GUEST);
  free(buf);
  return ok;
}

static int u4_check_plan_rc(const char *lang_path, const char *mod_path, const char *sc_path,
                            int want_rc, const char *want_code, size_t *entries_out,
                            uint64_t *peak_out, char msha[65], char ssha[65]) {
  Arena arena;
  Machine m;
  GovConfig cfg;
  GovEmitPlan plan;
  Diag diag;
  int rc;
  int ok;

  arena_init(&arena, GOV_U4_ARENA_BYTES);
  if (!u4_load_machine(lang_path, &arena, &m)) {
    arena_release(&arena);
    return 0;
  }
  cfg.model_path = mod_path;
  cfg.scorer_path = sc_path;
  cfg.mode = CHECK_GUEST;
  diag_init(&diag);
  rc = gov_plan_emit(&m, &cfg, &plan, &diag);
  if (want_rc == 0) {
    ok = rc == 0 && !diag.set;
    if (ok && entries_out != NULL)
      *entries_out = plan.entry_count;
    if (ok && peak_out != NULL && plan.entry_count > 0u)
      *peak_out = plan.entries[0].mem.peak;
    if (ok && msha != NULL)
      hex_of(plan.model_sha256, msha);
    if (ok && ssha != NULL)
      hex_of(plan.scorer.sha256, ssha);
    gov_emit_plan_free(&plan);
  } else {
    ok = rc == want_rc && diag.set && diag.code != NULL && strcmp(diag.code, want_code) == 0;
  }
  arena_release(&arena);
  return ok;
}

static int u4_check_amend(const char *lang_path, int want_rc, const char *want_code,
                          const char *want_cause, GovAmendOut *out_opt) {
  Arena arena;
  Machine m;
  GovConfig cfg;
  GovAmendOut out;
  Diag diag;
  int rc;
  int ok;

  arena_init(&arena, GOV_U4_ARENA_BYTES);
  if (!u4_load_machine(lang_path, &arena, &m)) {
    arena_release(&arena);
    return 0;
  }
  cfg.model_path = "test/gov/fixture.nmod";
  cfg.scorer_path = "test/gov/fixture.scorer";
  cfg.mode = CHECK_GUEST;
  diag_init(&diag);
  rc = gov_amend_run(&m, &cfg, &out, &diag);
  if (want_rc == 0) {
    ok = rc == 0 && !out.refused && !diag.set;
  } else if (want_cause != NULL) {
    ok = rc == want_rc && out.refused == 1 && diag.set &&
         diag.code != NULL && strcmp(diag.code, want_code) == 0 &&
         strcmp(out.cause, want_cause) == 0;
  } else {
    ok = rc == want_rc && diag.set &&
         diag.code != NULL && strcmp(diag.code, want_code) == 0;
  }
  if (ok && out_opt != NULL)
    *out_opt = out;
  arena_release(&arena);
  return ok;
}

static int u4_check_stream_load(void) {
  static const unsigned char prompt[] = "notary-gov-stream";
  unsigned char *buf = NULL;
  size_t len = 0u;
  unsigned char sha_b[SHA256_DIGEST];
  unsigned char sha_f[SHA256_DIGEST];
  unsigned char sha_c[SHA256_DIGEST];
  unsigned char out_b[8];
  unsigned char out_f[8];
  size_t out_bn = 0u;
  size_t out_fn = 0u;
  NmodModel mb;
  NmodModel mf;
  NmodModel mc;
  NmodModel m_bad;
  uint64_t peak_f;
  uint64_t peak_c;
  uint64_t peak_plan;
  uint64_t cap_f;
  uint64_t cap_c;
  FILE *tf = NULL;
  FILE *tf_trunc = NULL;
  FILE *tf_short = NULL;
  FILE *tf_scale = NULL;
  unsigned char bad_scale[FIX_TOTAL_BYTES];
  size_t scale_off;
  int ok = 0;

  memset(&mb, 0, sizeof mb);
  memset(&mf, 0, sizeof mf);
  memset(&mc, 0, sizeof mc);
  memset(&m_bad, 0, sizeof m_bad);

  if (!read_file_exact("test/gov/fixture.nmod", &buf, &len) || len != FIX_TOTAL_BYTES) {
    free(buf);
    return 0;
  }
  sha256(buf, len, sha_b);
  if (nmod_load(buf, len, &mb) != NMOD_OK) {
    free(buf);
    return 0;
  }

  cap_f = (uint64_t)FIX_TOTAL_BYTES + (uint64_t)FIX_LAYERS * (uint64_t)sizeof(NmodLayer) +
          (uint64_t)NMOD_IO_CHUNK_BYTES;
  cap_c = (uint64_t)FIX_TOTAL_BYTES + (uint64_t)FIX_LAYERS * (uint64_t)sizeof(NmodLayer) + 512ULL;

  ok = nmod_load_file("test/gov/fixture.nmod", &mf, sha_f) == NMOD_OK;
  peak_f = nmod_last_load_peak();
  if (ok) {
    ok = mf.hdr.expected_bytes == mb.hdr.expected_bytes &&
         mf.hdr.weights_bytes == FIX_A_BYTES &&
         mf.hdr.biases_count == FIX_B_COUNT &&
         memcmp(mf.weights, mb.weights, FIX_A_BYTES) == 0 &&
         memcmp(mf.biases, mb.biases, FIX_B_COUNT * sizeof(int32_t)) == 0 &&
         memcmp(sha_f, sha_b, SHA256_DIGEST) == 0 &&
         peak_f > 0ULL && peak_f <= cap_f &&
         nmod_infer(&mb, prompt, sizeof prompt - 1u, 8u, out_b, &out_bn) == NMOD_OK &&
         nmod_infer(&mf, prompt, sizeof prompt - 1u, 8u, out_f, &out_fn) == NMOD_OK &&
         out_bn == 8u && out_fn == 8u && memcmp(out_b, out_f, 8u) == 0;
  }

  if (ok) {
    tf = tmpfile();
    ok = tf != NULL && fwrite(buf, 1u, len, tf) == len &&
         nmod_load_fp(tf, 512u, &mc, sha_c) == NMOD_OK;
    peak_c = nmod_last_load_peak();
    if (ok) {
      ok = memcmp(mc.weights, mb.weights, FIX_A_BYTES) == 0 &&
           memcmp(mc.biases, mb.biases, FIX_B_COUNT * sizeof(int32_t)) == 0 &&
           memcmp(sha_c, sha_b, SHA256_DIGEST) == 0 &&
           peak_c > 0ULL && peak_c <= cap_c && peak_c < 2ULL * (uint64_t)FIX_TOTAL_BYTES;
    }
  }

  if (ok) {
    tf_trunc = tmpfile();
    tf_short = tmpfile();
    tf_scale = tmpfile();
    memcpy(bad_scale, buf, FIX_TOTAL_BYTES);
    scale_off = (size_t)NMOD_HEADER_BYTES + (size_t)FIX_A_BYTES +
                4u * (5u * (size_t)FIX_DIM + (size_t)FIX_HIDDEN);
    wri32(bad_scale + scale_off, 0);
    ok = tf_trunc != NULL && tf_short != NULL && tf_scale != NULL &&
         fwrite(buf, 1u, len - 1u, tf_trunc) == len - 1u &&
         fwrite(buf, 1u, NMOD_HEADER_BYTES - 1u, tf_short) == NMOD_HEADER_BYTES - 1u &&
         fwrite(bad_scale, 1u, FIX_TOTAL_BYTES, tf_scale) == FIX_TOTAL_BYTES &&
         nmod_load_fp(tf_trunc, 512u, &m_bad, sha_c) == NMOD_ERR_FMT &&
         nmod_last_load_peak() == 0ULL && m_bad.weights == NULL &&
         nmod_load_fp(tf_short, 512u, &m_bad, sha_c) == NMOD_ERR_FMT &&
         nmod_load_fp(tf_scale, 512u, &m_bad, sha_c) == NMOD_ERR_FMT &&
         m_bad.weights == NULL &&
         nmod_load_fp(tf, 0u, &m_bad, sha_c) == NMOD_ERR_LIMIT &&
         nmod_load_fp(tf, 3u, &m_bad, sha_c) == NMOD_ERR_LIMIT &&
         nmod_load_fp(tf, 6u, &m_bad, sha_c) == NMOD_ERR_LIMIT &&
         nmod_load_fp(tf, (size_t)NMOD_IO_CHUNK_BYTES + 4u, &m_bad, sha_c) == NMOD_ERR_LIMIT &&
         nmod_load_file("test/gov/no-such.nmod", &m_bad, sha_c) == NMOD_ERR_IO &&
         nmod_last_load_peak() == 0ULL;
  }

  /* Verify gov_plan_emit routes through single-copy nmod_load_file. */
  if (ok) {
    ok = u4_check_plan_rc("test/gov/emit1.lang", "test/gov/fixture.nmod",
                          "test/gov/fixture.scorer", 0, NULL, NULL, NULL, NULL, NULL);
    peak_plan = nmod_last_load_peak();
    ok = ok && peak_plan > 0ULL && peak_plan <= cap_f;
  }

  if (tf != NULL) fclose(tf);
  if (tf_trunc != NULL) fclose(tf_trunc);
  if (tf_short != NULL) fclose(tf_short);
  if (tf_scale != NULL) fclose(tf_scale);
  nmod_free(&mb);
  nmod_free(&mf);
  nmod_free(&mc);
  nmod_free(&m_bad);
  free(buf);
  return ok;
}

static int run_check_rows(void) {
  static const char WANT_AMEND_LINE[] =
      "{\"amend\":\"g\",\"entry\":\"amMain\",\"winner\":0,\"score\":209,\"floor\":0,"
      "\"k\":13,\"rows\":4096,\"public_count\":40,"
      "\"model_sha256\":\"fd543533801b5df71834d7fc3fefb2138af3a1234c4e7df72796fd4564e11883\","
      "\"scorer_sha256\":\"a52560703e602489d967adf981bb7e61654051018b9cade4b57b7aa227e23b63\","
      "\"trace_digest\":\"956485a0c76c8cf17d31477bb51be1c6d69670d39975c5318214cbf595173e39\"}\n";
  size_t cnt = 0u;
  uint64_t peak = 0u;
  char msha[65];
  char ssha[65];
  GovAmendOut aout;
  Diag diag;
  int ok;

  gov_ok = 0u;
  gov_fail = 0u;

  /* 1-4: E-8 static peak memory boundaries (4,000,000,000 bytes). */
  check_row(u4_check_src(
                "def f : Model 2998904832 256 -> Bytes 4 -> Seed -> Genome -> Genome := "
                "fun m => fun sc => fun s => fun g => govEvolve 2998904832 256 4 32 1 m sc s g\n",
                NULL),
            "e8-mem-at-limit", "peak == 4,000,000,000 accepted");
  check_row(u4_check_src(
                "def f : Model 2998904833 256 -> Bytes 4 -> Seed -> Genome -> Genome := "
                "fun m => fun sc => fun s => fun g => govEvolve 2998904833 256 4 32 1 m sc s g\n",
                "GOV_MEM"),
            "e8-mem-over-by-one", "GOV_MEM at 4,000,000,001");
  check_row(u4_check_src(
                "def f : Model 3000000000 1 -> Bytes 4 -> Seed -> Genome -> Genome := "
                "fun m => fun sc => fun s => fun g => govEvolve 3000000000 1 4 1 1 m sc s g\n",
                NULL),
            "e8-mem-3gb-min-ok", "3 GB + tok 1 + pop 1 accepted");
  check_row(u4_check_src(
                "def f : Model 3000000000 256 -> Bytes 4 -> Seed -> Genome -> Genome := "
                "fun m => fun sc => fun s => fun g => govEvolve 3000000000 256 4 32 1 m sc s g\n",
                "GOV_MEM"),
            "e8-mem-3gb-max-refuse", "GOV_MEM for 3 GB + tok 256 + pop 32");

  /* 5-6: E-8 model size boundaries (1..3,000,000,000). */
  check_row(u4_check_src("def f : Model 0 8 -> Model 0 8 := fun m => m\n", "GOV_MODEL_SIZE"),
            "e8-model-size-zero", "GOV_MODEL_SIZE");
  check_row(u4_check_src("def f : Model 3000000001 8 -> Model 3000000001 8 := fun m => m\n", "GOV_MODEL_SIZE"),
            "e8-model-size-over", "GOV_MODEL_SIZE");

  /* 7-14: E-9 static bounds (max_tok 1..256, pop 1..32, gens 1..64, name 1..255). */
  check_row(u4_check_src("def f : Model 6924 0 -> Model 6924 0 := fun m => m\n", "GOV_LIMIT"),
            "e9-tok-zero", "GOV_LIMIT");
  check_row(u4_check_src("def f : Model 6924 257 -> Model 6924 257 := fun m => m\n", "GOV_LIMIT"),
            "e9-tok-over", "GOV_LIMIT");
  check_row(u4_check_src(
                "def f : Model 6924 8 -> Bytes 4 -> Seed -> Genome -> Genome := "
                "fun m => fun sc => fun s => fun g => govEvolve 6924 8 4 0 1 m sc s g\n",
                "GOV_LIMIT"),
            "e9-pop-zero", "GOV_LIMIT");
  check_row(u4_check_src(
                "def f : Model 6924 8 -> Bytes 4 -> Seed -> Genome -> Genome := "
                "fun m => fun sc => fun s => fun g => govEvolve 6924 8 4 33 1 m sc s g\n",
                "GOV_LIMIT"),
            "e9-pop-over", "GOV_LIMIT");
  check_row(u4_check_src(
                "def f : Model 6924 8 -> Bytes 4 -> Seed -> Genome -> Genome := "
                "fun m => fun sc => fun s => fun g => govEvolve 6924 8 4 4 0 m sc s g\n",
                "GOV_LIMIT"),
            "e9-gens-zero", "GOV_LIMIT");
  check_row(u4_check_src(
                "def f : Model 6924 8 -> Bytes 4 -> Seed -> Genome -> Genome := "
                "fun m => fun sc => fun s => fun g => govEvolve 6924 8 4 4 65 m sc s g\n",
                "GOV_LIMIT"),
            "e9-gens-over", "GOV_LIMIT");
  check_row(u4_check_src(
                "def f : Bytes 1 -> Bytes 0 -> Genome := fun s => fun n => mkGenome 1 0 s n\n",
                "GOV_LIMIT"),
            "e9-name-zero", "GOV_LIMIT");
  check_row(u4_check_src(
                "def f : Bytes 1 -> Bytes 256 -> Genome := fun s => fun n => mkGenome 1 256 s n\n",
                "GOV_LIMIT"),
            "e9-name-over", "GOV_LIMIT");

  /* 15-20: Driver gov_plan_emit and gov_write_emit checks. */
  ok = u4_check_plan_rc("test/gov/emit1.lang", "test/gov/fixture.nmod", "test/gov/fixture.scorer",
                        0, NULL, &cnt, &peak, msha, ssha) &&
       cnt == 1u && peak == 943758092ULL &&
       strcmp(msha, PIN_FIXTURE_SHA) == 0 && strcmp(ssha, PIN_SCORER_SHA) == 0;
  check_row(ok, "driver-plan-emit1", "1 entry, peak 943758092, hashes match");

  cnt = 0u;
  ok = u4_check_plan_rc("test/gov/emit2.lang", "test/gov/fixture.nmod", "test/gov/fixture.scorer",
                        0, NULL, &cnt, NULL, NULL, NULL) &&
       cnt == 2u;
  check_row(ok, "driver-plan-emit2", "2 entries");

  check_row(u4_check_plan_rc("test/gov/no-entry.lang", "test/gov/fixture.nmod", "test/gov/fixture.scorer",
                             2, "USAGE", NULL, NULL, NULL, NULL),
            "driver-plan-no-entry", "USAGE");

  check_row(u4_check_plan_rc("test/gov/wrong-size.lang", "test/gov/fixture.nmod", "test/gov/fixture.scorer",
                             1, "GOV_MODEL_SIZE", NULL, NULL, NULL, NULL),
            "driver-plan-wrong-size", "GOV_MODEL_SIZE");

  ok = u4_check_plan_rc("test/gov/emit1.lang", "test/gov/no-such.nmod", "test/gov/fixture.scorer",
                        2, "IO", NULL, NULL, NULL, NULL) &&
       u4_check_plan_rc("test/gov/emit1.lang", "test/gov/fixture.nmod", "test/gov/no-such.scorer",
                        2, "IO", NULL, NULL, NULL, NULL);
  check_row(ok, "driver-plan-missing-assets", "IO");

  diag_init(&diag);
  ok = gov_write_emit(NULL, NULL, &diag) == 2 && diag.set && strcmp(diag.code, "IO") == 0;
  check_row(ok, "driver-write-null", "IO");

  /* 21-23: Driver gov_amend_run and gov_write_amend_line checks. */
  memset(&aout, 0, sizeof aout);
  ok = u4_check_amend("test/gov/emit1.lang", 0, NULL, NULL, &aout) &&
       aout.winner_index == 0u && aout.winner_score == 209LL &&
       aout.proof_k == 13u && aout.proof_rows == 4096u && aout.proof_public_count == 40u;
  if (ok) {
    FILE *tf = tmpfile();
    char line[512];
    size_t nread = 0u;
    diag_init(&diag);
    ok = tf != NULL && gov_write_amend_line(&aout, tf, &diag) && !diag.set;
    if (ok) {
      rewind(tf);
      nread = fread(line, 1u, sizeof line - 1u, tf);
      line[nread] = '\0';
      ok = nread == strlen(WANT_AMEND_LINE) && memcmp(line, WANT_AMEND_LINE, nread) == 0;
    }
    if (tf != NULL)
      fclose(tf);
  }
  check_row(ok, "driver-amend-good", "winner 0, score 209, exact JSON line");

  ok = u4_check_amend("test/gov/bad-invalid.lang", 1, "GOV_AMEND", "no valid candidate", NULL) &&
       u4_check_amend("test/gov/bad-floor.lang", 1, "GOV_AMEND", "score below floor", NULL) &&
       u4_check_amend("test/gov/bad-proof.lang", 1, "GOV_AMEND", "GOV_PROOF", NULL);
  check_row(ok, "driver-amend-bad-steps", "GOV_AMEND steps 1..3");

  ok = u4_check_amend("test/gov/no-entry.lang", 2, "USAGE", NULL, NULL) &&
       u4_check_amend("test/gov/emit2.lang", 2, "USAGE", NULL, NULL);
  check_row(ok, "driver-amend-arity", "USAGE for 0 and 2 entries");

  /* 24: Static PLONKish GovProof row and public_count formulas. */
  ok = gov_proof_rows(8u, 4u, 4u) == 237u &&
       gov_proof_rows(64u, 29u, 32u) == 63429u &&
       gov_proof_rows(64u, 29u, 32u) <= GOV_PROOF_ROWS_MAX &&
       gov_proof_rows(64u, 30u, 32u) == 65605u &&
       gov_proof_rows(64u, 30u, 32u) > GOV_PROOF_ROWS_MAX &&
       gov_proof_rows(0u, 4u, 4u) == 0u &&
       gov_proof_rows(65u, 4u, 4u) == 0u &&
       gov_proof_rows(8u, 4u, 33u) == 0u &&
       gov_proof_public_count(8u, 4u) == 40u &&
       gov_proof_public_count(64u, 32u) == 2084u &&
       gov_proof_public_count(0u, 4u) == 0u &&
       gov_proof_public_count(8u, 33u) == 0u;
  check_row(ok, "proof-static-formulas", "k<=16 rows and public_count bounds");

  /* 25: Single-copy streaming NMOD file loader parity and peak bound (S9 U5 F1). */
  check_row(u4_check_stream_load(), "model-stream-load",
            "chunked file load matches nmod_load/sha256 without 2-copy buffer");

  printf("gov check rows: %u checked\n", gov_ok);
  return gov_fail == 0u && gov_ok == GOV_U4_CHECK_ROWS ? 0 : 1;
}

int main(int argc, char **argv) {
  unsigned char gen[FIX_TOTAL_BYTES];
  unsigned char sc_gen[FIX_SCORER_BYTES];
  unsigned char *disk = NULL;
  size_t disk_len = 0u;
  unsigned char sha[SHA256_DIGEST];
  char hex[65];
  NmodModel model;
  NmodStatus st;
  GaScorer scorer;
  Diag diag;
  static const unsigned char prompt[] = "notary-gov-prompt-v1";
  unsigned char out1[16];
  unsigned char out2[16];
  unsigned char out_empty[8];
  unsigned char out_trunc[16];
  unsigned char out_pref[16];
  unsigned char out_clamp[16];
  unsigned char long_prompt[40];
  size_t len1 = 0u;
  size_t len2 = 0u;
  size_t len_empty = 0u;
  size_t len_trunc = 0u;
  size_t len_pref = 0u;
  size_t len_clamp = 0u;
  unsigned char mut[FIX_TOTAL_BYTES + 1u];
  unsigned char sc_mut[FIX_SCORER_BYTES + 1u];
  size_t layer0_scale_off = NMOD_HEADER_BYTES + FIX_A_BYTES + 4u * (5u * FIX_DIM + FIX_HIDDEN);
  unsigned i;

  build_fixture(gen);
  build_scorer_fixture(sc_gen);

  if (argc == 3 && strcmp(argv[1], "--gen") == 0) {
    FILE *f = fopen(argv[2], "wb");
    if (f == NULL || fwrite(gen, 1u, sizeof gen, f) != sizeof gen || fclose(f) != 0) {
      fprintf(stderr, "govchecktool: failed to write %s\n", argv[2]);
      return 1;
    }
    return 0;
  }

  if (argc == 3 && strcmp(argv[1], "--gen-scorer") == 0) {
    FILE *f = fopen(argv[2], "wb");
    if (f == NULL || fwrite(sc_gen, 1u, sizeof sc_gen, f) != sizeof sc_gen || fclose(f) != 0) {
      fprintf(stderr, "govchecktool: failed to write %s\n", argv[2]);
      return 1;
    }
    return 0;
  }

  if (argc == 3 && strcmp(argv[1], "--emit-proof") == 0)
    return proof_emit(sc_gen, argv[2]) ? 0 : 1;

  if (argc == 2 && strcmp(argv[1], "--check-rows") == 0)
    return run_check_rows();

  if (argc != 1) {
    fprintf(stderr, "usage: govchecktool [--gen OUT | --gen-scorer OUT | --emit-proof OUT | --check-rows]\n");
    return 2;
  }

  /* 1. Generated bytes equal file in R. */
  if (!read_file_exact("test/gov/fixture.nmod", &disk, &disk_len)) {
    check_row(0, "fixture-match", "cannot read test/gov/fixture.nmod");
  } else {
    check_row(disk_len == sizeof gen && memcmp(disk, gen, sizeof gen) == 0,
              "fixture-match", "6924 bytes");
  }

  /* 2. SHA-256 pin of fixture file. */
  sha256(gen, sizeof gen, sha);
  hex_of(sha, hex);
  if (strcmp(hex, PIN_FIXTURE_SHA) == 0) {
    check_row(1, "fixture-sha256", hex);
  } else {
    printf("FAIL fixture-sha256: want %s, got %s\n", PIN_FIXTURE_SHA, hex);
    gov_fail++;
  }

  /* 3. Load fixture and verify header fields. */
  st = nmod_load(gen, sizeof gen, &model);
  check_row(st == NMOD_OK &&
            model.hdr.dim == FIX_DIM && model.hdr.hidden_dim == FIX_HIDDEN &&
            model.hdr.n_layers == FIX_LAYERS && model.hdr.n_heads == FIX_HEADS &&
            model.hdr.vocab_size == NMOD_VOCAB_SIZE && model.hdr.seq_len == FIX_SEQ &&
            model.hdr.quant_shift == FIX_SHIFT && model.hdr.expected_bytes == FIX_TOTAL_BYTES,
            "load-ok", nmod_code(st));

  /* 4. SHA-256 pin of deterministic output. */
  st = nmod_infer(&model, prompt, sizeof prompt - 1u, 8u, out1, &len1);
  if (st == NMOD_OK && len1 == 8u) {
    sha256(out1, len1, sha);
    hex_of(sha, hex);
    if (strcmp(hex, PIN_OUTPUT_SHA) == 0) {
      check_row(1, "infer-sha256", hex);
    } else {
      printf("FAIL infer-sha256: want %s, got %s\n", PIN_OUTPUT_SHA, hex);
      gov_fail++;
    }
  } else {
    check_row(0, "infer-sha256", nmod_code(st));
  }

  /* 5. Two independent runs are bit-exact. */
  st = nmod_infer(&model, prompt, sizeof prompt - 1u, 8u, out2, &len2);
  check_row(st == NMOD_OK && len2 == len1 && memcmp(out1, out2, len1) == 0,
            "infer-repeat", "bit-exact");

  /* 6. Empty prompt (BOS only). */
  st = nmod_infer(&model, NULL, 0u, 4u, out_empty, &len_empty);
  check_row(st == NMOD_OK && len_empty == 4u, "infer-empty-prompt", "4 bytes");

  /* 7. Prompt truncation at seq_len - 1 (40 > 31 => 1 byte, equals 31-byte prefix). */
  for (i = 0u; i < sizeof long_prompt; i++)
    long_prompt[i] = (unsigned char)((i * 7u + 3u) & 0xffu);
  st = nmod_infer(&model, long_prompt, sizeof long_prompt, 8u, out_trunc, &len_trunc);
  check_row(st == NMOD_OK && len_trunc == 1u &&
            nmod_infer(&model, long_prompt, FIX_SEQ - 1u, 8u, out_pref, &len_pref) == NMOD_OK &&
            len_pref == 1u && out_trunc[0] == out_pref[0],
            "infer-truncation", "1 byte equals prefix");

  /* 8. Output length clamps to seq_len - n_in (28 in => 4 out when max_tok=8). */
  st = nmod_infer(&model, long_prompt, 28u, 8u, out_clamp, &len_clamp);
  check_row(st == NMOD_OK && len_clamp == 4u, "infer-max-tok-clamp", "4 bytes");

  /* 9. max_tok == 0 refused with GOV_LIMIT. */
  st = nmod_infer(&model, prompt, 4u, 0u, out_clamp, &len_clamp);
  check_row(st == NMOD_ERR_LIMIT, "infer-zero-max-tok", nmod_code(st));

  /* 10. Lowest-id argmax tie-break invariant. */
  check_row(test_tie_break(), "infer-tie-break", "lowest-id wins");

  free(disk);
  disk = NULL;
  disk_len = 0u;

  /* 11..25: Bad NMOD header, size, limit, and scale rows. */
  check_bad_status("bad-short-header", gen, NMOD_HEADER_BYTES - 1u, NMOD_ERR_FMT);

  memcpy(mut, gen, sizeof gen);
  mut[0] = 'X';
  check_bad_status("bad-magic", mut, sizeof gen, NMOD_ERR_FMT);

  memcpy(mut, gen, sizeof gen);
  wr32(mut + 4u, 2u);
  check_bad_status("bad-version", mut, sizeof gen, NMOD_ERR_FMT);

  memcpy(mut, gen, sizeof gen);
  mut[sizeof gen] = 0u;
  check_bad_status("bad-size-plus1", mut, sizeof gen + 1u, NMOD_ERR_FMT);

  check_bad_status("bad-size-minus1", gen, sizeof gen - 1u, NMOD_ERR_FMT);

  memcpy(mut, gen, sizeof gen);
  wr32(mut + 20u, 3u);
  check_bad_status("bad-dim-heads", mut, sizeof gen, NMOD_ERR_FMT);

  memcpy(mut, gen, sizeof gen);
  wr32(mut + 24u, 255u);
  check_bad_status("bad-vocab", mut, sizeof gen, NMOD_ERR_FMT);

  memcpy(mut, gen, sizeof gen);
  wr32(mut + 28u, 1u);
  check_bad_status("bad-seq-len", mut, sizeof gen, NMOD_ERR_FMT);

  memcpy(mut, gen, sizeof gen);
  wr32(mut + 28u, 4354u);
  check_bad_status("bad-seq-over", mut, sizeof gen, NMOD_ERR_FMT);

  memcpy(mut, gen, sizeof gen);
  wr32(mut + 32u, 32u);
  check_bad_status("bad-quant-shift", mut, sizeof gen, NMOD_ERR_FMT);

  {
    unsigned char hdr_cap[NMOD_HEADER_BYTES];
    NmodHeader cap_h;
    uint64_t cap_a;
    uint64_t cap_b;
    uint64_t cap_want;
    int cap_ok;
    memcpy(hdr_cap, gen, NMOD_HEADER_BYTES);
    wr32(hdr_cap + 8u, 3823u);
    wr32(hdr_cap + 12u, 1u);
    wr32(hdr_cap + 16u, 15u);
    wr32(hdr_cap + 20u, 1u);
    wr32(hdr_cap + 28u, 2u);
    wr32(hdr_cap + 32u, 0u);
    cap_a = 512ULL * 3823ULL + 2ULL * 3823ULL + 15ULL * (4ULL * 3823ULL * 3823ULL + 2ULL * 3823ULL);
    cap_b = 15ULL * (5ULL * 3823ULL + 5ULL) + 256ULL;
    cap_want = (uint64_t)NMOD_HEADER_BYTES + cap_a + 4ULL * cap_b;
    wr64(hdr_cap + 36u, cap_want);
    cap_ok = nmod_validate_header(hdr_cap, cap_want, &cap_h) == NMOD_ERR_FMT;
    wr32(hdr_cap + 8u, 896u);
    wr32(hdr_cap + 16u, 64u);
    cap_a = 512ULL * 896ULL + 2ULL * 896ULL + 64ULL * (4ULL * 896ULL * 896ULL + 2ULL * 896ULL);
    cap_b = 64ULL * (5ULL * 896ULL + 5ULL) + 256ULL;
    cap_want = (uint64_t)NMOD_HEADER_BYTES + cap_a + 4ULL * cap_b;
    wr64(hdr_cap + 36u, cap_want);
    cap_ok = cap_ok && nmod_validate_header(hdr_cap, cap_want, &cap_h) == NMOD_OK;
    check_row(cap_ok, "bad-layer-dim-cap", "57345 refused, 57344 accepted");
  }

  memcpy(mut, gen, sizeof gen);
  wri32(mut + layer0_scale_off, 0);
  check_bad_status("bad-scale-zero", mut, sizeof gen, NMOD_ERR_FMT);

  memcpy(mut, gen, sizeof gen);
  wri32(mut + layer0_scale_off, 65537);
  check_bad_status("bad-scale-over", mut, sizeof gen, NMOD_ERR_FMT);

  memcpy(mut, gen, sizeof gen);
  wr64(mut + 36u, 3000000001ULL);
  check_bad_status("bad-declared-size", mut, sizeof gen, NMOD_ERR_SIZE);

  check_bad_status("bad-actual-size", gen, (size_t)3000000001ULL, NMOD_ERR_SIZE);

  /* 26. Generated scorer bytes equal test/gov/fixture.scorer in R. */
  if (!read_file_exact("test/gov/fixture.scorer", &disk, &disk_len)) {
    check_row(0, "scorer-match", "cannot read test/gov/fixture.scorer");
  } else {
    check_row(disk_len == sizeof sc_gen && memcmp(disk, sc_gen, sizeof sc_gen) == 0,
              "scorer-match", "62 bytes");
  }
  free(disk);
  disk = NULL;

  /* 27. SHA-256 pin of fixture.scorer. */
  sha256(sc_gen, sizeof sc_gen, sha);
  hex_of(sha, hex);
  if (strcmp(hex, PIN_SCORER_SHA) == 0) {
    check_row(1, "scorer-sha256", hex);
  } else {
    printf("FAIL scorer-sha256: want %s, got %s\n", PIN_SCORER_SHA, hex);
    gov_fail++;
  }

  /* 28. Load fixture.scorer and verify dimensions and embedded digest. */
  diag_init(&diag);
  check_row(ga_scorer_load(sc_gen, sizeof sc_gen, &scorer, &diag) &&
            scorer.d_in == FIX_SCORER_DIN && scorer.h == FIX_SCORER_H &&
            memcmp(scorer.sha256, sha, SHA256_DIGEST) == 0,
            "scorer-load-ok", "D_in=8 H=4");

  /* 29..37: Bad SCORER v1 rows give GOV_SCORER. */
  check_bad_scorer("scorer-bad-short", sc_gen, GA_SCORER_HEADER_BYTES - 1u);

  memcpy(sc_mut, sc_gen, sizeof sc_gen);
  sc_mut[0] = 'X';
  check_bad_scorer("scorer-bad-magic", sc_mut, sizeof sc_gen);

  memcpy(sc_mut, sc_gen, sizeof sc_gen);
  wr32(sc_mut + 4u, 2u);
  check_bad_scorer("scorer-bad-version", sc_mut, sizeof sc_gen);

  memcpy(sc_mut, sc_gen, sizeof sc_gen);
  wr32(sc_mut + 8u, 0u);
  check_bad_scorer("scorer-bad-din-zero", sc_mut, sizeof sc_gen);

  {
    unsigned char sc_over_din[GA_SCORER_HEADER_BYTES + 1u * (GA_DIN_MAX + 1u) + 3u * 1u + 2u];
    memset(sc_over_din, 0, sizeof sc_over_din);
    memcpy(sc_over_din, sc_gen, GA_SCORER_HEADER_BYTES);
    wr32(sc_over_din + 8u, GA_DIN_MAX + 1u);
    wr32(sc_over_din + 12u, 1u);
    check_bad_scorer("scorer-bad-din-over", sc_over_din, sizeof sc_over_din);
  }

  memcpy(sc_mut, sc_gen, sizeof sc_gen);
  wr32(sc_mut + 12u, 0u);
  check_bad_scorer("scorer-bad-h-zero", sc_mut, sizeof sc_gen);

  {
    unsigned char sc_over_h[GA_SCORER_HEADER_BYTES + (GA_H_MAX + 1u) * 1u + 3u * (GA_H_MAX + 1u) + 2u];
    memset(sc_over_h, 0, sizeof sc_over_h);
    memcpy(sc_over_h, sc_gen, GA_SCORER_HEADER_BYTES);
    wr32(sc_over_h + 8u, 1u);
    wr32(sc_over_h + 12u, GA_H_MAX + 1u);
    check_bad_scorer("scorer-bad-h-over", sc_over_h, sizeof sc_over_h);
  }

  memcpy(sc_mut, sc_gen, sizeof sc_gen);
  sc_mut[sizeof sc_gen] = 0u;
  check_bad_scorer("scorer-bad-size-plus1", sc_mut, sizeof sc_gen + 1u);

  check_bad_scorer("scorer-bad-size-minus1", sc_gen, sizeof sc_gen - 1u);

  /* 38. DRBG determinism, multi-block repeat, and ga_below bounds. */
  check_row(test_drbg_repeat(), "drbg-repeat", "bit-exact");

  /* 39. Features (separator + saturation) and 2-layer ReLU MLP score (incl. 64-bit). */
  check_row(test_features_score(), "features-score-exact", "exact int64");

  /* 40..42: GA bit-exact repeat + pin, selection/validity/tie-break, and GOV_LIMIT rows. */
  {
    static const unsigned char ga_tag[] = "notary.gov.ga.check.v1";
    static const unsigned char base_name[] = "foo";
    static const unsigned char base_src[] = "def foo : Nat := 1\n";
    GaGenome base;
    GaParams params;
    GaResult r1;
    GaResult r2;
    Diag d1;
    Diag d2;
    int ok1;
    int ok2;

    memset(&base, 0, sizeof base);
    memcpy(base.name, base_name, sizeof base_name - 1u);
    base.name_len = sizeof base_name - 1u;
    memcpy(base.src, base_src, sizeof base_src - 1u);
    base.src_len = sizeof base_src - 1u;

    memset(&params, 0, sizeof params);
    params.model = &model;
    params.scorer = &scorer;
    params.base = &base;
    sha256(ga_tag, sizeof ga_tag - 1u, params.seed);
    params.max_tok = 8u;
    params.pop = 4u;
    params.gens = 2u;
    params.valid = valid_always_one;
    params.valid_ctx = NULL;

    diag_init(&d1);
    diag_init(&d2);
    ok1 = ga_run(&params, &r1, &d1);
    ok2 = ga_run(&params, &r2, &d2);
    if (ok1 && ok2 && ga_results_equal(&r1, &r2) &&
        r1.winner_valid == 1u && r1.trace[1].elite == r1.winner &&
        r1.trace[1].elite_score == r1.winner_score) {
      hex_of(r1.trace[1].digest, hex);
      if (strcmp(hex, PIN_GA_TRACE_SHA) == 0) {
        check_row(1, "ga-run-repeat", hex);
      } else {
        printf("FAIL ga-run-repeat: want %s, got %s\n", PIN_GA_TRACE_SHA, hex);
        gov_fail++;
      }
    } else {
      check_row(0, "ga-run-repeat", d1.set ? d1.code : "mismatch");
    }

    check_row(test_ga_select_valid_tie(&model, &scorer, &base, params.seed),
              "ga-select-valid-tie", "valid argmax + lowest-id");

    check_row(test_ga_bad_limits(&model, &scorer, &base, params.seed),
              "ga-bad-limits", "GOV_LIMIT");
  }

  test_proof(sc_gen);

  nmod_free(&model);

  printf("gov model: %u checks\n", gov_ok);
  return gov_fail == 0u && gov_ok == GOV_CHECK_ROWS ? 0 : 1;
}

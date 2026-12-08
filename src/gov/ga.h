/* Governance genetic algorithm, SHA-256 counter-DRBG, and SCORER v1 MLP (S9 U3).
 * Pure integer C99, no floating-point types or math library, no 128-bit ints,
 * no front-end parser/checker dependency (validity is supplied as a callback). */
#ifndef NOTARY_GOV_GA_H
#define NOTARY_GOV_GA_H

#include <stddef.h>
#include <stdint.h>

#include "base/sha256.h"
#include "front/base.h"
#include "gov/model.h"

#define GA_SEED_BYTES SHA256_DIGEST
#define GA_SRC_MAX 4096u
#define GA_NAME_MAX 255u
#define GA_POP_MAX 32u
#define GA_GENS_MAX 64u
#define GA_MAX_TOKENS NMOD_MAX_TOKENS
#define GA_DIN_MAX 64u
#define GA_H_MAX 64u
#define GA_SCORER_HEADER_BYTES 16u
#define GA_SCORER_VERSION 1u
#define GA_REJECTION_TRIES 64u

/* Counter-DRBG: block n = SHA256(seed32 || n_le64), n from 0, bytes in order. */
typedef struct {
  unsigned char seed[GA_SEED_BYTES];
  uint64_t counter;
  unsigned char block[SHA256_DIGEST];
  unsigned pos;
} GaDrbg;

/* Candidate amendment genome: target definition name (1..255 bytes) and source
 * bytes (0..4096 bytes). */
typedef struct {
  unsigned char src[GA_SRC_MAX];
  size_t src_len;
  unsigned char name[GA_NAME_MAX];
  size_t name_len;
} GaGenome;

/* Distilled quantized 2-layer integer MLP scorer (SCORER v1, magic "NSCR").
 * Exact byte size: 16 + H * D_in + 3 * H + 2. */
typedef struct {
  uint32_t d_in;
  uint32_t h;
  int8_t w1[GA_H_MAX][GA_DIN_MAX];
  int16_t b1[GA_H_MAX];
  int8_t w2[GA_H_MAX];
  int16_t b2;
  unsigned char sha256[SHA256_DIGEST];
} GaScorer;

/* Pure validity predicate for a genome: returns non-zero iff valid. */
typedef int (*GaValidFn)(void *ctx, const GaGenome *genome);

typedef struct {
  const NmodModel *model;
  const GaScorer *scorer;
  const GaGenome *base;
  unsigned char seed[GA_SEED_BYTES];
  uint32_t max_tok;
  uint32_t pop;
  uint32_t gens;
  GaValidFn valid;
  void *valid_ctx;
} GaParams;

/* Trace record emitted once per generation before elitist move/breeding.
 * digest = SHA256 over all pop slots of (name_len_le32 || name ||
 * src_len_le32 || src || s_i_le64 || v_i_u8). */
typedef struct {
  uint32_t gen;
  uint32_t elite;
  int64_t elite_score;
  unsigned char digest[SHA256_DIGEST];
} GaGenTrace;

/* Final generation state, full generation trace, and winning genome. */
typedef struct {
  uint32_t pop;
  uint32_t gens;
  uint32_t d_in;
  uint32_t winner;
  int64_t winner_score;
  uint8_t winner_valid;
  uint8_t valid[GA_POP_MAX];
  int8_t x[GA_POP_MAX][GA_DIN_MAX];
  int64_t scores[GA_POP_MAX];
  GaGenTrace trace[GA_GENS_MAX];
  GaGenome winner_genome;
} GaResult;

/* Initializes DRBG with SEED (or 32 zero bytes when SEED is NULL). */
void ga_drbg_init(GaDrbg *drbg, const unsigned char seed[GA_SEED_BYTES]);

/* Draws the next byte from DRBG. */
unsigned char ga_drbg_byte(GaDrbg *drbg);

/* Draws a 4-byte little-endian uint32 from DRBG. */
uint32_t ga_drbg_u32(GaDrbg *drbg);

/* Uniform integer in [0, n): 0 when n <= 1; otherwise 4-byte LE rejection
 * sampling with at most 64 tries, falling back to draw % n (total). */
uint32_t ga_below(GaDrbg *drbg, uint32_t n);

/* Validates and loads SCORER v1 bytes into OUT. Returns 1 on success, or 0
 * after recording GOV_SCORER in DIAG (when DIAG is non-NULL). */
int ga_scorer_load(const unsigned char *bytes, size_t len, GaScorer *out, Diag *diag);

/* Computes D_in bag-of-bytes features in 0..127 from (name || 0x00 || src):
 * x[i] = min(127, count of bytes b with b % D_in == i). */
void ga_features(const GaGenome *g, uint32_t d_in, int8_t *x_out);

/* Evaluates the 2-layer integer ReLU MLP scorer without shifting:
 * z_j = b1[j] + sum_i W1[j][i] * x[i], h_j = max(z_j, 0),
 * s = b2 + sum_j W2[j] * h_j. Bounds: |z_j| < 2^21, |s| < 2^34. */
int64_t ga_score(const GaScorer *scorer, const int8_t *x);

/* Runs the deterministic genetic algorithm. Returns 1 on success, or 0 after
 * recording GOV_LIMIT / GOV_SCORER / GOV_MODEL_* / GOV_MEM in DIAG. */
int ga_run(const GaParams *params, GaResult *out, Diag *diag);

#endif

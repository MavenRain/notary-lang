/* Governance CLI driver (notary-lang S9 U3): binds top-level govProve and
 * govAmend entries to NMOD v1 models and SCORER v1 MLPs, runs the integer GA
 * and BN254 PLONKish selection proof, and emits notary-gov v1 bundles or
 * verified amend results. C99 and TinyCC safe: integers only, no SQLite
 * dependency. */
#ifndef NOTARY_FRONT_GOV_H
#define NOTARY_FRONT_GOV_H

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#include "base/sha256.h"
#include "front/base.h"
#include "front/check.h"
#include "gov/ga.h"
#include "gov/model.h"

typedef struct {
  const char *model_path;
  const char *scorer_path;
  CheckMode mode;
} GovConfig;

typedef struct {
  uint64_t model;
  uint64_t infer;
  uint64_t pop;
  uint64_t scorer;
  uint64_t peak;
  uint64_t max;
} GovMem;

typedef struct {
  const char *def_name;
  uint64_t model_bytes;
  uint32_t max_tok;
  uint32_t pop;
  uint32_t gens;
  uint64_t floor_u64;
  unsigned char seed[GA_SEED_BYTES];
  GaGenome base;
  GovMem mem;
} GovEntry;

typedef struct {
  CheckMode mode;
  NmodModel model;
  unsigned char model_sha256[SHA256_DIGEST];
  GaScorer scorer;
  GovEntry *entries;
  size_t entry_count;
} GovEmitPlan;

typedef struct {
  int refused;
  char entry_name[GA_NAME_MAX + 1u];
  char target_name[GA_NAME_MAX + 1u];
  char cause[64];
  unsigned char winner_src[GA_SRC_MAX];
  size_t winner_src_len;
  uint32_t winner_index;
  int64_t winner_score;
  int64_t floor_i64;
  uint32_t proof_k;
  uint32_t proof_rows;
  uint32_t proof_public_count;
  unsigned char model_sha256[SHA256_DIGEST];
  unsigned char scorer_sha256[SHA256_DIGEST];
  unsigned char trace_digest[SHA256_DIGEST];
} GovAmendOut;

/* Plans a `build --gov` run: locates top-level govProve entries, validates
 * --model size/format, E-8 peak memory, and --scorer format.
 * Returns 0 on success (caller frees PLAN with gov_emit_plan_free), 1 on a
 * GOV_* or OOM refusal, or 2 on USAGE or IO. */
int gov_plan_emit(Machine *m, const GovConfig *cfg, GovEmitPlan *plan, Diag *diag);

/* Releases all heap allocations held by PLAN and zeroes the struct. */
void gov_emit_plan_free(GovEmitPlan *plan);

/* Executes GA + GovProof for every entry in PLAN and writes 3 lines per
 * notary-gov v1 bundle to OUT (line 2 is notary-plonkish v1).
 * Returns 0 on success, 1 on GOV_* or OOM refusal, or 2 on IO. */
int gov_write_emit(const GovEmitPlan *plan, FILE *out, Diag *diag);

/* Runs steps 1-3 of `amend` (without opening the DB): locates the single
 * top-level govAmend entry, loads model/scorer, runs GA, checks winner
 * validity and floor, builds and checks GovProof.
 * Returns 0 on success, 1 on refusal (OUT->refused is 1 for GOV_AMEND steps
 * 1-3 so the caller prints store_fault_line), or 2 on USAGE or IO. */
int gov_amend_run(Machine *m, const GovConfig *cfg, GovAmendOut *out, Diag *diag);

/* Writes the deterministic single-line {"amend":...} JSON receipt to OUT.
 * Returns 1 on success, or 0 after recording an IO diagnostic. */
int gov_write_amend_line(const GovAmendOut *out, FILE *stream, Diag *diag);

#endif

/* Governance selection proof (notary-lang S9 U3): ONE BN254 PLONKish circuit
 * that binds the scorer weights (fixed columns), the features and validity
 * bits of every final candidate (public values), and proves that the public
 * winner is the valid argmax with the lowest index and that its score is not
 * below the public floor. C99 and TinyCC safe: integers only, every op total. */
#ifndef NOTARY_GOV_PROOF_H
#define NOTARY_GOV_PROOF_H

#include <stdint.h>

#include "cir.h"
#include "front/base.h"
#include "gov/ga.h"

#define GOV_PROOF_ADVICE 3u
#define GOV_PROOF_FIXED 13u
#define GOV_PROOF_K_MIN 13u
#define GOV_PROOF_TABLE_ROWS 4096u
/* Largest row count that leaves the blinding rows free at k = 16. */
#define GOV_PROOF_ROWS_MAX (CIR_MAX_ROWS - CIR_PLONKISH_BLINDING)
/* |floor| <= 2^34. */
#define GOV_PROOF_FLOOR_MAX 17179869184LL

/* Exact row count of the circuit: pop * (h * (d_in + 4) + 10) + 5.
 * Returns 0 when d_in or h is not in 1..64 or pop is not in 1..32. */
uint32_t gov_proof_rows(uint32_t d_in, uint32_t h, uint32_t pop);

/* Count of public values: pop * d_in features, pop validity bits, then the
 * winner index, the winner score, the floor, and r4_ok = 1. */
uint32_t gov_proof_public_count(uint32_t d_in, uint32_t pop);

/* Builds the circuit and its witness from the final generation of RES.
 * Refuses with GOV_PROOF, before any allocation, when the static bound does
 * not hold, when the winner is not valid, or when its score is below FLOOR.
 * Returns 1, or 0 after a diagnostic. OUT->name is "gov". */
int gov_proof_build(const GaScorer *scorer, const GaResult *res, int64_t floor,
                    CirCircuit *out, Arena *arena, Diag *diag);

/* cir_check with the failure re-coded to GOV_PROOF. */
int gov_proof_check(const CirCircuit *c, Diag *diag);

#endif

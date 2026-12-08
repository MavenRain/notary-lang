/* The evaluator, the conversion test, quote and the printer (see
   front/core.h). SHARED by the tcc kits. */
#include "base/field.h"
#include "base/merkle.h"
#include "base/sha256.h"
#include "db/tree.h"
#include "front/core.h"

#include <stdlib.h>
#include <string.h>

#define PRINT_DEPTH_MAX 200u
#define PRINT_NAMES_MAX PRINT_DEPTH_MAX
#define VARIES 0xffu

static const char *const OP_NAMES[] = {
  [OP_NAT] = "Nat", [OP_FLAG] = "Flag", [OP_UNIT] = "Unit", [OP_PROD] = "Prod",
  [OP_SUM] = "Sum", [OP_OPTION] = "Option", [OP_LIST] = "List",
  [OP_FAMILY] = "?", [OP_UNIT_VAL] = "unit", [OP_FLAG_YES] = "flagYes",
  [OP_FLAG_NO] = "flagNo", [OP_PAIR] = "pair", [OP_INL] = "inl", [OP_INR] = "inr",
  [OP_NONE] = "none", [OP_SOME] = "some", [OP_NIL] = "nil", [OP_CONS] = "cons",
  [OP_PACK] = "pack", [OP_CTOR] = "?", [OP_FIRST] = "first",
  [OP_SECOND] = "second", [OP_EITHER] = "either", [OP_OPTION_ELIM] = "option", [OP_ELIM] = "elim",
  [OP_PURE] = "pure", [OP_MAP] = "map", [OP_BIND] = "bind", [OP_FOLD_NAT] = "fold",
  [OP_FOLD_LIST] = "fold", [OP_FOLD_FAMILY] = "fold", [OP_UNFOLD] = "unfold",
  [OP_FILTER] = "filter", [OP_WITNESS] = "witness", [OP_PAYLOAD] = "payload",
  [OP_NAT_ADD] = "natAdd", [OP_NAT_SUB] = "natSub",
  [OP_NAT_EQ] = "natEq", [OP_NAT_LE] = "natLe",
  [OP_FLAG_IF] = "flagIf",
  [OP_NAT_DIV] = "natDiv", [OP_NAT_MOD] = "natMod", [OP_FM_LEN] = "len",
  [OP_PROJ] = "?", [OP_KMAP] = "Map", [OP_KMAP_OF] = "mapOf",
  [OP_KMAP_GET] = "mapGet", [OP_KMAP_SET] = "mapSet",
  [OP_INTERVAL] = "I", [OP_TRANSP] = "transp",
  [OP_SYSTEM] = "system", [OP_HCOMP] = "hcomp", [OP_FIN] = "Fin",
  [OP_FIN_ADD] = "finAdd", [OP_FIN_NEG] = "finNeg", [OP_FIN_CASE] = "finCase",
  [OP_GLUE] = "Glue", [OP_GLUE_ELEM] = "glue", [OP_UNGLUE] = "unglue",
  [OP_NONZERO] = "NonZero", [OP_NONZERO_OF] = "nonZero", [OP_NONZERO_VALUE] = "nonZeroValue",
  [OP_ADD_FITS] = "AddFits", [OP_MUL_FITS] = "MulFits", [OP_FITS] = "fits",
  [OP_ADD_FITS_OF] = "addFits", [OP_MUL_FITS_OF] = "mulFits", [OP_NAT_MUL] = "natMul",
  [OP_BOOL] = "Bool", [OP_TRUE] = "true", [OP_FALSE] = "false",
  [OP_BOOL_IF] = "boolIf", [OP_BOOL_NOT] = "boolNot", [OP_BOOL_AND] = "boolAnd",
  [OP_BOOL_OR] = "boolOr", [OP_BOOL_XOR] = "boolXor", [OP_BOOL_EQ] = "boolEq",
  [OP_U32] = "U32", [OP_U32_ADD] = "u32Add", [OP_U32_MUL] = "u32Mul",
  [OP_U32_SUB] = "u32Sub", [OP_U32_DIV] = "u32Div", [OP_U32_MOD] = "u32Mod",
  [OP_U32_EQ] = "u32Eq", [OP_U32_LE] = "u32Le", [OP_U32_LT] = "u32Lt",
  [OP_U32_TO_U64] = "u32ToU64", [OP_U64_TO_U32] = "u64ToU32",
  [OP_U64] = "U64", [OP_U64_ADD] = "u64Add", [OP_U64_MUL] = "u64Mul",
  [OP_U64_SUB] = "u64Sub", [OP_U64_DIV] = "u64Div", [OP_U64_MOD] = "u64Mod",
  [OP_U64_EQ] = "u64Eq", [OP_U64_LE] = "u64Le", [OP_U64_LT] = "u64Lt",
  [OP_BYTES] = "Bytes", [OP_BYTES_VAL] = "bytesVal", [OP_BYTES_ZERO] = "bytesZero",
  [OP_BYTES_EQ] = "bytesEq", [OP_BYTES_CONCAT] = "bytesConcat", [OP_BYTES_AT] = "bytesAt",
  [OP_SLICE_FITS] = "SliceFits", [OP_SLICE_FITS_OF] = "sliceFits", [OP_BYTES_SLICE] = "bytesSlice",
  [OP_FIN_TO_U64] = "finToU64", [OP_FIN_OF] = "finOf", [OP_FIN_EQ] = "finEq", [OP_FIN_LT] = "finLt",
  [OP_FIELD_ID] = "FieldId", [OP_FIELD_BN254] = "BN254", [OP_FIELD_GOLDILOCKS] = "Goldilocks",
  [OP_F] = "F", [OP_F_VAL] = "fVal", [OP_F_ZERO] = "fZero", [OP_F_ONE] = "fOne",
  [OP_F_ADD] = "fAdd", [OP_F_SUB] = "fSub", [OP_F_MUL] = "fMul", [OP_F_NEG] = "fNeg",
  [OP_F_INV] = "fInv", [OP_F_EQ] = "fEq", [OP_F_FROM_U64] = "fFromU64",
  [OP_F_FROM_BYTES] = "fFromBytes", [OP_F_TO_BYTES] = "fToBytes",
  [OP_HASH_ID] = "HashId", [OP_HASH_SHA256] = "Sha256", [OP_HASH_POSEIDON2] = "Poseidon2",
  [OP_DIGEST] = "Digest", [OP_DIGEST_VAL] = "digestVal", [OP_ROOT] = "Root", [OP_ROOT_VAL] = "rootVal",
  [OP_LOG] = "Log", [OP_LOG_VAL] = "logVal",
  [OP_INCLUSION] = "Inclusion", [OP_INCLUSION_VAL] = "mkInclusion",
  [OP_CONSISTENCY] = "Consistency", [OP_CONSISTENCY_VAL] = "mkConsistency",
  [OP_DIGEST_OF] = "digestOf", [OP_DIGEST_BYTES] = "digestBytes", [OP_DIGEST_EQ] = "digestEq",
  [OP_ROOT_OF] = "rootOf", [OP_ROOT_BYTES] = "rootBytes", [OP_ROOT_EQ] = "rootEq",
  [OP_HASH_LEAF] = "hashLeaf", [OP_HASH_NODE] = "hashNode",
  [OP_LOG_EMPTY] = "logEmpty", [OP_LOG_SIZE] = "logSize", [OP_LOG_APPEND] = "logAppend", [OP_LOG_ROOT] = "logRoot",
  [OP_VERIFY_INCLUSION] = "verifyInclusion", [OP_VERIFY_CONSISTENCY] = "verifyConsistency",
  [OP_STMT] = "Stmt", [OP_STMT_VAL] = "mkStmt", [OP_STMT_PUB] = "stmtPub",
  [OP_ZK_WITNESS] = "Witness", [OP_WITNESS_VAL] = "mkWitness", [OP_WITNESS_GET] = "witnessVal",
  [OP_PROOF] = "Proof", [OP_PROOF_VAL] = "proofVal",
  [OP_PROOF_BYTES] = "proofBytes", [OP_PROOF_FROM_BYTES] = "proofFromBytes", [OP_PROOF_EQ] = "proofEq",
  [OP_ZK_PROVE] = "zkProve", [OP_ZK_VERIFY] = "zkVerify",
  [OP_PK] = "Pk", [OP_SK] = "Sk", [OP_BK] = "Bk", [OP_CT] = "Ct",
  [OP_SK_VAL] = "skVal", [OP_PK_VAL] = "pkVal", [OP_BK_VAL] = "bkVal", [OP_CT_VAL] = "ctVal",
  [OP_FHE_SK] = "fheSk", [OP_FHE_PK] = "fhePk", [OP_FHE_BK] = "fheBk",
  [OP_FHE_ENCRYPT] = "fheEncrypt", [OP_FHE_DECRYPT] = "fheDecrypt",
  [OP_FHE_NOT] = "fheNot", [OP_FHE_AND] = "fheAnd", [OP_FHE_OR] = "fheOr",
  [OP_FHE_XOR] = "fheXor", [OP_FHE_MUX] = "fheMux",
  [OP_SHARE] = "Share", [OP_MAC_KEY] = "MacKey", [OP_TRIPLE] = "Triple",
  [OP_ABORT] = "Abort", [OP_ABORT_VAL] = "abort",
  [OP_MAC_KEY_VAL] = "macKeyVal", [OP_SHARE_VAL] = "shareVal", [OP_TRIPLE_VAL] = "tripleVal",
  [OP_MPC_MAC_KEY] = "mpcMacKey", [OP_MPC_TRIPLE] = "mpcTriple", [OP_MPC_SHARE] = "mpcShare",
  [OP_MPC_ADD] = "mpcAdd", [OP_MPC_SUB] = "mpcSub", [OP_MPC_SCALE] = "mpcScale",
  [OP_MPC_MUL] = "mpcMul", [OP_MPC_CORRUPT] = "mpcCorrupt", [OP_MPC_OPEN] = "mpcOpen",
  [OP_MODEL] = "Model", [OP_PROMPT] = "Prompt", [OP_GENOME] = "Genome",
  [OP_FITNESS] = "Fitness", [OP_SEED] = "Seed",
  [OP_GOV_PROOF] = "GovProof", [OP_GOV_REFUSAL] = "GovRefusal",
  [OP_MODEL_VAL] = "modelVal", [OP_PROMPT_VAL] = "promptVal",
  [OP_GENOME_VAL] = "genomeVal", [OP_FITNESS_VAL] = "fitnessVal",
  [OP_SEED_VAL] = "seedVal", [OP_GOV_PROOF_VAL] = "govProofVal",
  [OP_GOV_REFUSAL_VAL] = "govRefusalVal",
  [OP_MK_MODEL] = "mkModel", [OP_MK_PROMPT] = "mkPrompt",
  [OP_PROMPT_BYTES] = "promptBytes", [OP_MK_GENOME] = "mkGenome",
  [OP_GENOME_BYTES] = "genomeBytes", [OP_GENOME_NAME] = "genomeName",
  [OP_SEED_FROM_ROOT] = "seedFromRoot", [OP_INFER] = "infer",
  [OP_SCORE] = "score", [OP_GOV_SELECT] = "govSelect",
  [OP_GOV_CROSSOVER] = "govCrossover", [OP_GOV_MUTATE] = "govMutate",
  [OP_GOV_EVOLVE] = "govEvolve", [OP_GOV_PROVE] = "govProve",
  [OP_GOV_VERIFY] = "govVerify", [OP_AMEND] = "govAmend"
};

/* The number of arguments of each operation. VARIES: it comes from the
   family tables. */
static const unsigned char OP_ARITY[] = {
  [OP_NAT] = 0, [OP_FLAG] = 0, [OP_UNIT] = 0, [OP_PROD] = 2, [OP_SUM] = 2,
  [OP_OPTION] = 1, [OP_LIST] = 1, [OP_FAMILY] = VARIES,
  [OP_UNIT_VAL] = 0, [OP_FLAG_YES] = 0, [OP_FLAG_NO] = 0, [OP_PAIR] = 2,
  [OP_INL] = 1, [OP_INR] = 1, [OP_NONE] = 0, [OP_SOME] = 1, [OP_NIL] = 0,
  [OP_CONS] = 2, [OP_PACK] = 2, [OP_CTOR] = VARIES, [OP_FIRST] = 1,
  [OP_SECOND] = 1, [OP_EITHER] = 3, [OP_OPTION_ELIM] = 3, [OP_ELIM] = VARIES, [OP_PURE] = 1,
  [OP_MAP] = 2, [OP_BIND] = 2, [OP_FOLD_NAT] = 3, [OP_FOLD_LIST] = 3,
  [OP_FOLD_FAMILY] = VARIES, [OP_UNFOLD] = 3, [OP_FILTER] = 2, [OP_WITNESS] = 1,
  [OP_PAYLOAD] = 1, [OP_NAT_ADD] = 3, [OP_NAT_SUB] = 2,
  [OP_NAT_EQ] = 2, [OP_NAT_LE] = 2, [OP_FLAG_IF] = 3,
  [OP_NAT_DIV] = 2, [OP_NAT_MOD] = 2, [OP_FM_LEN] = 2,
  [OP_PROJ] = 1, [OP_KMAP] = 2, [OP_KMAP_OF] = VARIES, [OP_KMAP_GET] = 3, [OP_KMAP_SET] = 4,
  [OP_INTERVAL] = 0, [OP_TRANSP] = 3,
  [OP_SYSTEM] = VARIES, [OP_HCOMP] = 4, [OP_FIN] = 1, [OP_FIN_ADD] = 3,
  [OP_FIN_NEG] = 2, [OP_FIN_CASE] = VARIES, [OP_GLUE] = 3, [OP_GLUE_ELEM] = 3,
  [OP_UNGLUE] = 4,
  [OP_NONZERO] = 1, [OP_NONZERO_OF] = 1, [OP_NONZERO_VALUE] = 1,
  [OP_ADD_FITS] = 3, [OP_MUL_FITS] = 3, [OP_FITS] = 0, [OP_ADD_FITS_OF] = 3,
  [OP_MUL_FITS_OF] = 3, [OP_NAT_MUL] = 3,
  [OP_BOOL] = 0, [OP_TRUE] = 0, [OP_FALSE] = 0,
  [OP_BOOL_IF] = 3, [OP_BOOL_NOT] = 1, [OP_BOOL_AND] = 2,
  [OP_BOOL_OR] = 2, [OP_BOOL_XOR] = 2, [OP_BOOL_EQ] = 2,
  [OP_U32] = 0, [OP_U32_ADD] = 3, [OP_U32_MUL] = 3,
  [OP_U32_SUB] = 2, [OP_U32_DIV] = 2, [OP_U32_MOD] = 2,
  [OP_U32_EQ] = 2, [OP_U32_LE] = 2, [OP_U32_LT] = 2,
  [OP_U32_TO_U64] = 1, [OP_U64_TO_U32] = 1,
  [OP_U64] = 0, [OP_U64_ADD] = 3, [OP_U64_MUL] = 3,
  [OP_U64_SUB] = 2, [OP_U64_DIV] = 2, [OP_U64_MOD] = 2,
  [OP_U64_EQ] = 2, [OP_U64_LE] = 2, [OP_U64_LT] = 2,
  [OP_BYTES] = 1, [OP_BYTES_VAL] = VARIES, [OP_BYTES_ZERO] = 1, [OP_BYTES_EQ] = 3,
  [OP_BYTES_CONCAT] = 5, [OP_BYTES_AT] = 3, [OP_SLICE_FITS] = 3, [OP_SLICE_FITS_OF] = 3,
  [OP_BYTES_SLICE] = 5, [OP_FIN_TO_U64] = 2, [OP_FIN_OF] = 2, [OP_FIN_EQ] = 3, [OP_FIN_LT] = 3,
  [OP_FIELD_ID] = 0, [OP_FIELD_BN254] = 0, [OP_FIELD_GOLDILOCKS] = 0,
  [OP_F] = 1, [OP_F_VAL] = 5, [OP_F_ZERO] = 1, [OP_F_ONE] = 1,
  [OP_F_ADD] = 3, [OP_F_SUB] = 3, [OP_F_MUL] = 3, [OP_F_NEG] = 2,
  [OP_F_INV] = 2, [OP_F_EQ] = 3, [OP_F_FROM_U64] = 2,
  [OP_F_FROM_BYTES] = 2, [OP_F_TO_BYTES] = 2,
  [OP_HASH_ID] = 0, [OP_HASH_SHA256] = 0, [OP_HASH_POSEIDON2] = 0,
  [OP_DIGEST] = 1, [OP_DIGEST_VAL] = 5, [OP_ROOT] = 1, [OP_ROOT_VAL] = 5,
  [OP_LOG] = 1, [OP_LOG_VAL] = VARIES,
  [OP_INCLUSION] = 1, [OP_INCLUSION_VAL] = 4,
  [OP_CONSISTENCY] = 1, [OP_CONSISTENCY_VAL] = 4,
  [OP_DIGEST_OF] = 2, [OP_DIGEST_BYTES] = 2, [OP_DIGEST_EQ] = 3,
  [OP_ROOT_OF] = 2, [OP_ROOT_BYTES] = 2, [OP_ROOT_EQ] = 3,
  [OP_HASH_LEAF] = 3, [OP_HASH_NODE] = 3,
  [OP_LOG_EMPTY] = 1, [OP_LOG_SIZE] = 2, [OP_LOG_APPEND] = 5, [OP_LOG_ROOT] = 2,
  [OP_VERIFY_INCLUSION] = 5, [OP_VERIFY_CONSISTENCY] = 4,
  [OP_STMT] = 1, [OP_STMT_VAL] = 2, [OP_STMT_PUB] = 2,
  [OP_ZK_WITNESS] = 1, [OP_WITNESS_VAL] = 2, [OP_WITNESS_GET] = 2,
  [OP_PROOF] = 0, [OP_PROOF_VAL] = 4,
  [OP_PROOF_BYTES] = 1, [OP_PROOF_FROM_BYTES] = 1, [OP_PROOF_EQ] = 2,
  [OP_ZK_PROVE] = 6, [OP_ZK_VERIFY] = 5,
  [OP_PK] = 0, [OP_SK] = 0, [OP_BK] = 0, [OP_CT] = 0,
  [OP_SK_VAL] = 1, [OP_PK_VAL] = 1, [OP_BK_VAL] = 1, [OP_CT_VAL] = 2,
  [OP_FHE_SK] = 1, [OP_FHE_PK] = 1, [OP_FHE_BK] = 1,
  [OP_FHE_ENCRYPT] = 2, [OP_FHE_DECRYPT] = 2,
  [OP_FHE_NOT] = 1, [OP_FHE_AND] = 3, [OP_FHE_OR] = 3,
  [OP_FHE_XOR] = 3, [OP_FHE_MUX] = 4,
  [OP_SHARE] = 2, [OP_MAC_KEY] = 2, [OP_TRIPLE] = 2,
  [OP_ABORT] = 0, [OP_ABORT_VAL] = 0,
  [OP_MAC_KEY_VAL] = VARIES, [OP_SHARE_VAL] = VARIES, [OP_TRIPLE_VAL] = 3,
  [OP_MPC_MAC_KEY] = 3, [OP_MPC_TRIPLE] = 4, [OP_MPC_SHARE] = 5,
  [OP_MPC_ADD] = 4, [OP_MPC_SUB] = 4, [OP_MPC_SCALE] = 4,
  [OP_MPC_MUL] = 6, [OP_MPC_CORRUPT] = 3, [OP_MPC_OPEN] = 4,
  [OP_MODEL] = 2, [OP_PROMPT] = 0, [OP_GENOME] = 0,
  [OP_FITNESS] = 0, [OP_SEED] = 0, [OP_GOV_PROOF] = 0, [OP_GOV_REFUSAL] = 0,
  [OP_MODEL_VAL] = 6, [OP_PROMPT_VAL] = 1, [OP_GENOME_VAL] = 2,
  [OP_FITNESS_VAL] = 2, [OP_SEED_VAL] = 4, [OP_GOV_PROOF_VAL] = 4,
  [OP_GOV_REFUSAL_VAL] = 1,
  [OP_MK_MODEL] = 3, [OP_MK_PROMPT] = 2, [OP_PROMPT_BYTES] = 2,
  [OP_MK_GENOME] = 4, [OP_GENOME_BYTES] = 2, [OP_GENOME_NAME] = 2,
  [OP_SEED_FROM_ROOT] = 2, [OP_INFER] = 4, [OP_SCORE] = 3,
  [OP_GOV_SELECT] = 4, [OP_GOV_CROSSOVER] = 6, [OP_GOV_MUTATE] = 5,
  [OP_GOV_EVOLVE] = 9, [OP_GOV_PROVE] = 4, [OP_GOV_VERIFY] = 5,
  [OP_AMEND] = 7
};

typedef enum {
  SCRUT_VALUE,
  SCRUT_NEUTRAL
} Scrut;

typedef struct {
  const Value **items;
  uint32_t count;
  uint32_t cap;
} ValBuf;

/* A list value: its cons cells, then the end (nil or a neutral). */
typedef struct {
  const Value *const *cells;
  uint32_t count;
  const Value *tail;
} Spine;

static const Value *oom(Machine *m) {
  diag_fail(m->diag, "OOM", m->def, "the arena limit is reached");
  return NULL;
}

static const Value *internal(Machine *m, const char *what) {
  diag_fail(m->diag, "INTERNAL", m->def, "the evaluator found %s", what);
  return NULL;
}

static int spend(Machine *m, uint64_t steps) {
  if (m->fuel >= steps) {
    m->fuel -= steps;
    return 1;
  }
  m->fuel = 0;
  return diag_fail(m->diag, "EVAL_FUEL", m->def, "the evaluation takes more than %u steps", EVAL_FUEL_STEPS);
}

static int enter(Machine *m) {
  if (m->depth < EVAL_DEPTH_LIMIT) {
    m->depth++;
    return 1;
  }
  return diag_fail(m->diag, "EVAL_DEPTH", m->def, "the evaluation nests deeper than %u levels", EVAL_DEPTH_LIMIT);
}

static Value *new_value(Machine *m, ValKind kind) {
  Value *v = arena_alloc(m->arena, sizeof *v);
  if (v == NULL) {
    oom(m);
    return NULL;
  }
  v->kind = kind;
  v->tag = CLOS_CORE;
  return v;
}

const Value *val_nat(Machine *m, uint64_t n) {
  Value *v = new_value(m, VAL_NAT);
  if (v != NULL)
    v->nat = n;
  return v;
}

const Value *val_var(Machine *m, uint32_t level) {
  Value *v = new_value(m, VAL_VAR);
  if (v != NULL)
    v->nat = level;
  return v;
}

const Value *val_univ(Machine *m, uint64_t level) {
  Value *v = new_value(m, VAL_UNIV);
  if (v != NULL)
    v->nat = level;
  return v;
}

/* The interval is the free De Morgan algebra (R4 (a)). A value is a join
   of conjunctions of literals, in a canonical order (length, then the
   literals), with absorption. ~~i = i, and ~ swaps meet and join. There is
   no rule i /\ ~i = i0: the interval is not Boolean. */

/* 1 when each literal of A is in B. */
static int conj_subset(const IConj *a, const IConj *b) {
  uint32_t i = 0;
  uint32_t j = 0;
  while (i < a->count && j < b->count && a->lits[i] >= b->lits[j]) {
    i += a->lits[i] == b->lits[j];
    j++;
  }
  return i == a->count;
}

static int conj_cmp(const IConj *a, const IConj *b) {
  uint32_t i;
  if (a->count != b->count)
    return a->count < b->count ? -1 : 1;
  for (i = 0; i < a->count; i++)
    if (a->lits[i] != b->lits[i])
      return a->lits[i] < b->lits[i] ? -1 : 1;
  return 0;
}

static int conj_union(Machine *m, const IConj *a, const IConj *b, IConj *out) {
  uint32_t *lits = arena_alloc(m->arena, ((size_t)a->count + b->count + 1u) * sizeof *lits);
  uint32_t i = 0;
  uint32_t j = 0;
  uint32_t k = 0;
  if (lits == NULL) {
    oom(m);
    return 0;
  }
  while (i < a->count || j < b->count) {
    int take_a = j == b->count || (i < a->count && a->lits[i] <= b->lits[j]);
    int take_b = i == a->count || (j < b->count && b->lits[j] <= a->lits[i]);
    lits[k++] = take_a ? a->lits[i] : b->lits[j];
    i += take_a;
    j += take_b;
  }
  out->lits = lits;
  out->count = k;
  return 1;
}

/* The normal form of the join of the N conjunctions CS: absorption, then
   the canonical order. */
static const Value *ival_make(Machine *m, const IConj *cs, uint32_t n) {
  IConj *out = arena_alloc(m->arena, ((size_t)n + 1u) * sizeof *out);
  Value *v;
  uint32_t i;
  uint32_t j;
  uint32_t k = 0;
  int drop;
  if (out == NULL)
    return oom(m);
  for (i = 0; i < n; i++) {
    drop = 0;
    for (j = 0; j < n && !drop; j++)
      drop = j != i && conj_subset(&cs[j], &cs[i]) && (cs[j].count < cs[i].count || j < i);
    for (j = k; j > 0 && !drop && conj_cmp(&out[j - 1u], &cs[i]) > 0; j--)
      out[j] = out[j - 1u];
    out[j] = drop ? out[j] : cs[i];
    k += !drop;
  }
  v = new_value(m, VAL_IVAL);
  if (v == NULL)
    return NULL;
  v->conj = out;
  v->conj_count = k;
  return v;
}

static const Value *ival_lit(Machine *m, uint32_t lit) {
  uint32_t *lits = arena_alloc(m->arena, sizeof *lits);
  IConj c;
  if (lits == NULL)
    return oom(m);
  lits[0] = lit;
  c.lits = lits;
  c.count = 1;
  return ival_make(m, &c, 1);
}

const Value *val_ivar(Machine *m, uint32_t level) {
  return ival_lit(m, level * 2u);
}

const Value *val_iend(Machine *m, int side) {
  IConj c;
  c.lits = NULL;
  c.count = 0;
  return ival_make(m, &c, side != 0 ? 1u : 0u);
}

static const Value *ival_join(Machine *m, const Value *a, const Value *b) {
  IConj *cs;
  uint32_t i;
  if (a == NULL || b == NULL)
    return NULL;
  cs = arena_alloc(m->arena, ((size_t)a->conj_count + b->conj_count + 1u) * sizeof *cs);
  if (cs == NULL)
    return oom(m);
  for (i = 0; i < a->conj_count; i++)
    cs[i] = a->conj[i];
  for (i = 0; i < b->conj_count; i++)
    cs[a->conj_count + i] = b->conj[i];
  return ival_make(m, cs, a->conj_count + b->conj_count);
}

static const Value *ival_meet(Machine *m, const Value *a, const Value *b) {
  IConj *cs;
  uint32_t i;
  uint32_t j;
  if (a == NULL || b == NULL)
    return NULL;
  cs = arena_alloc(m->arena, ((size_t)a->conj_count * b->conj_count + 1u) * sizeof *cs);
  if (cs == NULL)
    return oom(m);
  for (i = 0; i < a->conj_count; i++)
    for (j = 0; j < b->conj_count; j++)
      if (!conj_union(m, &a->conj[i], &b->conj[j], &cs[i * b->conj_count + j]))
        return NULL;
  return ival_make(m, cs, a->conj_count * b->conj_count);
}

/* De Morgan: ~(c1 \/ c2) = ~c1 /\ ~c2 and ~(l1 /\ l2) = ~l1 \/ ~l2. */
static const Value *ival_neg(Machine *m, const Value *a) {
  const Value *out = val_iend(m, 1);
  const Value *flipped;
  uint32_t i;
  uint32_t j;
  if (a == NULL)
    return NULL;
  for (i = 0; i < a->conj_count && out != NULL; i++) {
    flipped = val_iend(m, 0);
    for (j = 0; j < a->conj[i].count; j++)
      flipped = ival_join(m, flipped, ival_lit(m, a->conj[i].lits[j] ^ 1u));
    out = ival_meet(m, out, flipped);
  }
  return out;
}

static int ival_equal(const Value *a, const Value *b) {
  uint32_t i;
  if (a->conj_count != b->conj_count)
    return 0;
  for (i = 0; i < a->conj_count; i++)
    if (conj_cmp(&a->conj[i], &b->conj[i]) != 0)
      return 0;
  return 1;
}

int ival_is_end(const Value *v, int side) {
  if (v == NULL || v->kind != VAL_IVAL)
    return 0;
  return side != 0 ? v->conj_count == 1 && v->conj[0].count == 0 : v->conj_count == 0;
}

/* A literal and its negation are adjacent in a sorted conjunction, and the
   literal is the even one. */
static int conj_empty_face(const IConj *c) {
  uint32_t j;
  for (j = 1; j < c->count; j++)
    if ((c->lits[j - 1u] ^ 1u) == c->lits[j])
      return 1;
  return 0;
}

const Value *face_norm(Machine *m, const Value *phi) {
  IConj *cs;
  uint32_t i;
  uint32_t k = 0;
  if (phi == NULL)
    return NULL;
  cs = arena_alloc(m->arena, ((size_t)phi->conj_count + 1u) * sizeof *cs);
  if (cs == NULL)
    return oom(m);
  for (i = 0; i < phi->conj_count; i++)
    if (!conj_empty_face(&phi->conj[i]))
      cs[k++] = phi->conj[i];
  return ival_make(m, cs, k);
}

const Value *face_join(Machine *m, const Value *a, const Value *b) {
  return face_norm(m, ival_join(m, a, b));
}

const Value *face_meet(Machine *m, const Value *a, const Value *b) {
  return face_norm(m, ival_meet(m, a, b));
}

static int face_implies(Machine *m, const Value *a, const Value *b) {
  const Value *face = face_norm(m, a);
  const Value *meet = face == NULL ? NULL : face_meet(m, face, b);
  return face != NULL && meet != NULL && ival_equal(face, meet);
}

const Value *ival_face(Machine *m, const Value *r, uint32_t level, int side) {
  /* The literal that the map makes true, and the one it makes false. */
  uint32_t keep = level * 2u + (side != 0 ? 0u : 1u);
  uint32_t kill = keep ^ 1u;
  IConj *cs;
  uint32_t *lits;
  uint32_t i;
  uint32_t j;
  uint32_t n;
  uint32_t k = 0;
  int dead;
  if (r == NULL)
    return NULL;
  cs = arena_alloc(m->arena, ((size_t)r->conj_count + 1u) * sizeof *cs);
  if (cs == NULL)
    return oom(m);
  for (i = 0; i < r->conj_count; i++) {
    lits = arena_alloc(m->arena, ((size_t)r->conj[i].count + 1u) * sizeof *lits);
    if (lits == NULL)
      return oom(m);
    dead = 0;
    n = 0;
    for (j = 0; j < r->conj[i].count; j++) {
      dead |= r->conj[i].lits[j] == kill;
      lits[n] = r->conj[i].lits[j];
      n += r->conj[i].lits[j] != keep && r->conj[i].lits[j] != kill;
    }
    cs[k].lits = lits;
    cs[k].count = n;
    k += !dead;
  }
  return ival_make(m, cs, k);
}

int env_face(Machine *m, const Env *env, const IConj *c, const Env **out) {
  const Value **vals;
  const Value *v;
  const Env *e;
  uint32_t n = 0;
  uint32_t i;
  uint32_t j;
  for (e = env; e != NULL; e = e->next)
    n++;
  vals = arena_alloc(m->arena, ((size_t)n + 1u) * sizeof *vals);
  if (vals == NULL) {
    oom(m);
    return 0;
  }
  for (e = env, i = 0; e != NULL; e = e->next, i++) {
    v = e->value;
    for (j = 0; j < c->count && v != NULL && v->kind == VAL_IVAL; j++)
      v = ival_face(m, v, c->lits[j] >> 1u, (c->lits[j] & 1u) == 0u);
    if (v == NULL)
      return 0;
    vals[i] = v;
  }
  *out = NULL;
  for (i = n; i > 0; i--) {
    *out = env_push(m, *out, vals[i - 1u]);
    if (*out == NULL)
      return 0;
  }
  return 1;
}

const Value *val_op(Machine *m, ValKind kind, Op op, uint32_t inst, uint32_t field, const Value *const *args, uint32_t argc) {
  const Value **copy;
  Value *v;
  uint32_t i;
  for (i = 0; i < argc; i++)
    if (args[i] == NULL)
      return NULL;
  copy = arena_alloc(m->arena, ((size_t)argc + 1u) * sizeof *copy);
  if (copy == NULL)
    return oom(m);
  v = new_value(m, kind);
  if (v == NULL)
    return NULL;
  for (i = 0; i < argc; i++)
    copy[i] = args[i];
  v->op = op;
  v->inst = inst;
  v->field = field;
  v->args = copy;
  v->argc = argc;
  return v;
}

static const Value *make(Machine *m, ValKind kind, Op op, uint32_t inst, uint32_t argc, const Value *a, const Value *b, const Value *c) {
  const Value *args[3];
  args[0] = a;
  args[1] = b;
  args[2] = c;
  return val_op(m, kind, op, inst, 0, args, argc);
}

const Value *val_make(Machine *m, Op op, uint32_t inst, uint32_t argc, const Value *a, const Value *b, const Value *c) {
  return make(m, VAL_OP, op, inst, argc, a, b, c);
}

static const Value *constant(Machine *m, Op op) {
  return make(m, VAL_OP, op, 0, 0, NULL, NULL, NULL);
}

static const Value *flag(Machine *m, int yes) {
  return constant(m, yes ? OP_FLAG_YES : OP_FLAG_NO);
}

const Value *val_arrow(Machine *m, const Value *dom, const Value *cod) {
  Value *v;
  if (dom == NULL || cod == NULL)
    return NULL;
  v = new_value(m, VAL_PI);
  if (v == NULL)
    return NULL;
  v->dom = dom;
  v->arg = cod;
  return v;
}

const Value *val_closure(Machine *m, ValKind kind, const char *name, const Value *dom, const Env *env, const Core *body) {
  Value *v;
  if (body == NULL || (dom == NULL && kind != VAL_LAM && kind != VAL_PLAM))
    return NULL;
  v = new_value(m, kind);
  if (v == NULL)
    return NULL;
  v->name = name;
  v->dom = dom;
  v->env = env;
  v->body = body;
  return v;
}

int val_is(const Value *v, Op op) {
  return v != NULL && v->kind == VAL_OP && v->op == op;
}

const Env *env_push(Machine *m, const Env *env, const Value *value) {
  Env *e;
  if (value == NULL)
    return NULL;
  e = arena_alloc(m->arena, sizeof *e);
  if (e == NULL) {
    oom(m);
    return NULL;
  }
  e->value = value;
  e->next = env;
  return e;
}

static const Value *env_lookup(Machine *m, const Env *env, uint32_t index) {
  uint32_t i;
  for (i = 0; i < index && env != NULL; i++)
    env = env->next;
  if (env == NULL)
    return internal(m, "a variable outside its scope");
  return env->value;
}

const Value *def_value(Machine *m, uint32_t index) {
  DefInfo *d;
  if (index >= m->def_count)
    return internal(m, "an unknown definition");
  d = &m->defs[index];
  if (d->value == NULL)
    d->value = eval_core(m, NULL, d->body);
  return d->value;
}

static Scrut scrut_of(const Value *v) {
  switch (v->kind) {
  case VAL_VAR:
  case VAL_APP:
  case VAL_STUCK:
  case VAL_PAPP:
    return SCRUT_NEUTRAL;
  case VAL_NAT:
  case VAL_UNIV:
  case VAL_LAM:
  case VAL_PI:
  case VAL_SIGMA:
  case VAL_OP:
  case VAL_PLAM:
  case VAL_PATHP:
  case VAL_IVAL:
    return SCRUT_VALUE;
  }
  return SCRUT_VALUE;
}

/* 1 when the scrutinee S stops the operation: a neutral S gives the stuck
   operation. */
static int blocked(Machine *m, const Value *s, Op op, uint32_t inst, uint32_t field, const Value *const *a, uint32_t n, const Value **out) {
  switch (scrut_of(s)) {
  case SCRUT_NEUTRAL:
    *out = val_op(m, VAL_STUCK, op, inst, field, a, n);
    return 1;
  case SCRUT_VALUE:
    return 0;
  }
  return 0;
}

static void buf_init(ValBuf *buf) {
  buf->items = NULL;
  buf->count = 0;
  buf->cap = 0;
}

static int buf_push(Machine *m, ValBuf *buf, const Value *v) {
  const Value **grown;
  uint32_t cap;
  uint32_t i;
  if (v == NULL)
    return 0;
  if (buf->count < buf->cap) {
    buf->items[buf->count++] = v;
    return 1;
  }
  cap = buf->cap == 0 ? 16u : buf->cap * 2u;
  grown = arena_alloc(m->arena, (size_t)cap * sizeof *grown);
  if (grown == NULL) {
    oom(m);
    return 0;
  }
  for (i = 0; i < buf->count; i++)
    grown[i] = buf->items[i];
  buf->items = grown;
  buf->cap = cap;
  buf->items[buf->count++] = v;
  return 1;
}

static int spine_of(Machine *m, const Value *xs, Spine *out) {
  ValBuf cells;
  buf_init(&cells);
  while (val_is(xs, OP_CONS)) {
    if (!buf_push(m, &cells, xs) || !spend(m, 1))
      return 0;
    xs = xs->args[1];
  }
  out->cells = cells.items;
  out->count = cells.count;
  out->tail = xs;
  return xs != NULL;
}

static const Value *build_list(Machine *m, const Value *const *items, uint32_t count, const Value *tail) {
  const Value *acc = tail;
  uint32_t i;
  for (i = count; i > 0 && acc != NULL; i--)
    acc = make(m, VAL_OP, OP_CONS, 0, 2, items[i - 1u], acc, NULL);
  return acc;
}

/* The end of a list result: nil stays nil, a neutral end gives OP FIRST
   END. */
static const Value *list_tail(Machine *m, const Value *tail, Op op, uint32_t inst, const Value *first) {
  switch (scrut_of(tail)) {
  case SCRUT_NEUTRAL:
    return make(m, VAL_STUCK, op, inst, 2, first, tail, NULL);
  case SCRUT_VALUE:
    break;
  }
  return val_is(tail, OP_NIL) ? tail : internal(m, "a list that does not end in nil");
}

const Value *apply_value(Machine *m, const Value *fn, const Value *arg) {
  Value *v;
  if (fn == NULL || arg == NULL)
    return NULL;
  switch (fn->kind) {
  case VAL_LAM:
    return closure_apply(m, fn, arg);
  case VAL_VAR:
  case VAL_APP:
  case VAL_STUCK:
  case VAL_PAPP:
    v = new_value(m, VAL_APP);
    if (v == NULL)
      return NULL;
    v->dom = fn;
    v->arg = arg;
    return v;
  case VAL_NAT:
  case VAL_UNIV:
  case VAL_PI:
  case VAL_SIGMA:
  case VAL_OP:
  case VAL_PLAM:
  case VAL_PATHP:
  case VAL_IVAL:
    break;
  }
  return internal(m, "an application of a value that is not a function");
}

static const Value *kan_apply(Machine *m, const Value *k, const Value *r);

const Value *closure_apply(Machine *m, const Value *binder, const Value *arg) {
  const Env *env;
  if (binder == NULL || arg == NULL)
    return NULL;
  if (binder->tag != CLOS_CORE)
    return kan_apply(m, binder, arg);
  if (binder->body == NULL)
    return binder->arg;
  env = env_push(m, binder->env, arg);
  if (env == NULL)
    return NULL;
  return eval_core(m, env, binder->body);
}

const Value *path_apply(Machine *m, const Value *p, const Value *r, const Value *a, const Value *b) {
  Value *v;
  const Value **ends;
  if (p == NULL || r == NULL)
    return NULL;
  if (p->kind == VAL_PLAM)
    return closure_apply(m, p, r);
  if (scrut_of(p) != SCRUT_NEUTRAL)
    return internal(m, "a path application of a value that is not a path");
  /* The end point rule: a neutral path at i0 or i1 is its end. */
  if (ival_is_end(r, 0) && a != NULL)
    return a;
  if (ival_is_end(r, 1) && b != NULL)
    return b;
  ends = arena_alloc(m->arena, 2u * sizeof *ends);
  v = new_value(m, VAL_PAPP);
  if (ends == NULL || v == NULL)
    return oom(m);
  ends[0] = a;
  ends[1] = b;
  v->dom = p;
  v->arg = r;
  v->args = ends;
  v->argc = 2;
  return v;
}

static const Value *reduce_part(Machine *m, Op op, const Value *const *a, uint32_t n, Op ctor, uint32_t index) {
  const Value *out;
  if (blocked(m, a[0], op, 0, 0, a, n, &out))
    return out;
  if (!val_is(a[0], ctor))
    return internal(m, "a projection of a value of the wrong type");
  return a[0]->args[index];
}

static const Value *reduce_either(Machine *m, const Value *const *a, uint32_t n) {
  const Value *out;
  if (blocked(m, a[2], OP_EITHER, 0, 0, a, n, &out))
    return out;
  if (val_is(a[2], OP_INL))
    return apply_value(m, a[0], a[2]->args[0]);
  if (val_is(a[2], OP_INR))
    return apply_value(m, a[1], a[2]->args[0]);
  return internal(m, "an either of a value that is not a Sum");
}

/* elim P c1 .. cn x with n = INST + 2. On a neutral or a
   formal hcomp at Sum or Unit, elim stays neutral. FIELD is 0 at Sum
   and Unit, and the family + 1 at a domain family (S7 B1). */
static const Value *elim_family(Machine *m, uint32_t family, const Value *const *a, uint32_t n);

static const Value *reduce_elim(Machine *m, uint32_t inst, uint32_t field, const Value *const *a, uint32_t n) {
  const Value *x = a[n - 1u];
  const Value *out;
  if (field != 0u)
    return elim_family(m, field - 1u, a, n);
  if (blocked(m, x, OP_ELIM, inst, 0, a, n, &out))
    return out;
  if (val_is(x, OP_HCOMP))
    return val_op(m, VAL_STUCK, OP_ELIM, inst, 0, a, n);
  if (inst == 2u && val_is(x, OP_INL))
    return apply_value(m, a[1], x->args[0]);
  if (inst == 2u && val_is(x, OP_INR))
    return apply_value(m, a[2], x->args[0]);
  if (inst == 1u && val_is(x, OP_UNIT_VAL))
    return a[1];
  return internal(m, "an elim of a value that is not a Sum or Unit");
}

static const Value *reduce_option(Machine *m, const Value *const *a, uint32_t n) {
  const Value *out;
  if (blocked(m, a[2], OP_OPTION_ELIM, 0, 0, a, n, &out))
    return out;
  if (val_is(a[2], OP_NONE))
    return a[0];
  if (val_is(a[2], OP_SOME))
    return apply_value(m, a[1], a[2]->args[0]);
  return internal(m, "an option of a value that is not an Option");
}

static const Value *reduce_pure(Machine *m, uint32_t inst, const Value *x) {
  switch ((Carrier)inst) {
  case CARRIER_OPTION:
    return make(m, VAL_OP, OP_SOME, 0, 1, x, NULL, NULL);
  case CARRIER_LIST:
    return make(m, VAL_OP, OP_CONS, 0, 2, x, constant(m, OP_NIL), NULL);
  case CARRIER_SUM:
    return make(m, VAL_OP, OP_INR, 0, 1, x, NULL, NULL);
  }
  return internal(m, "an unknown carrier");
}

static const Value *map_list(Machine *m, const Value *f, const Value *xs) {
  Spine s;
  ValBuf out;
  uint32_t i;
  if (!spine_of(m, xs, &s))
    return NULL;
  buf_init(&out);
  for (i = 0; i < s.count; i++)
    if (!buf_push(m, &out, apply_value(m, f, s.cells[i]->args[0])))
      return NULL;
  return build_list(m, out.items, out.count, list_tail(m, s.tail, OP_MAP, CARRIER_LIST, f));
}

static const Value *reduce_map(Machine *m, uint32_t inst, const Value *const *a, uint32_t n) {
  const Value *x = a[1];
  const Value *out;
  if (blocked(m, x, OP_MAP, inst, 0, a, n, &out))
    return out;
  switch ((Carrier)inst) {
  case CARRIER_OPTION:
    return val_is(x, OP_SOME) ? make(m, VAL_OP, OP_SOME, 0, 1, apply_value(m, a[0], x->args[0]), NULL, NULL) : x;
  case CARRIER_SUM:
    return val_is(x, OP_INR) ? make(m, VAL_OP, OP_INR, 0, 1, apply_value(m, a[0], x->args[0]), NULL, NULL) : x;
  case CARRIER_LIST:
    return map_list(m, a[0], x);
  }
  return internal(m, "an unknown carrier");
}

static int buf_append(Machine *m, ValBuf *buf, const Spine *s) {
  uint32_t i;
  for (i = 0; i < s->count; i++)
    if (!buf_push(m, buf, s->cells[i]->args[0]))
      return 0;
  return 1;
}

/* A list bind concatenates the lists F X. A neutral end in any of them
   leaves the whole bind stuck. */
static const Value *bind_list(Machine *m, const Value *const *a, uint32_t n) {
  Spine s;
  Spine t;
  ValBuf out;
  uint32_t i;
  if (!spine_of(m, a[0], &s))
    return NULL;
  if (scrut_of(s.tail) == SCRUT_NEUTRAL)
    return val_op(m, VAL_STUCK, OP_BIND, CARRIER_LIST, 0, a, n);
  buf_init(&out);
  for (i = 0; i < s.count; i++) {
    if (!spine_of(m, apply_value(m, a[1], s.cells[i]->args[0]), &t) || !buf_append(m, &out, &t))
      return NULL;
    if (scrut_of(t.tail) == SCRUT_NEUTRAL)
      return val_op(m, VAL_STUCK, OP_BIND, CARRIER_LIST, 0, a, n);
  }
  return build_list(m, out.items, out.count, list_tail(m, s.tail, OP_BIND, CARRIER_LIST, a[1]));
}

static const Value *reduce_bind(Machine *m, uint32_t inst, const Value *const *a, uint32_t n) {
  const Value *x = a[0];
  const Value *out;
  if (blocked(m, x, OP_BIND, inst, 0, a, n, &out))
    return out;
  switch ((Carrier)inst) {
  case CARRIER_OPTION:
    return val_is(x, OP_SOME) ? apply_value(m, a[1], x->args[0]) : x;
  case CARRIER_SUM:
    return val_is(x, OP_INR) ? apply_value(m, a[1], x->args[0]) : x;
  case CARRIER_LIST:
    return bind_list(m, a, n);
  }
  return internal(m, "an unknown carrier");
}

/* fold step z n: step applied n times to z. */
static const Value *reduce_fold_nat(Machine *m, const Value *const *a, uint32_t n) {
  const Value *acc = a[1];
  const Value *out;
  uint64_t k;
  if (blocked(m, a[2], OP_FOLD_NAT, 0, 0, a, n, &out))
    return out;
  if (a[2]->kind != VAL_NAT)
    return internal(m, "a fold of a value that is not a Nat");
  for (k = 0; k < a[2]->nat && acc != NULL; k++)
    acc = spend(m, 1) ? apply_value(m, a[0], acc) : NULL;
  return acc;
}

/* fold f z xs: the right fold. The end of the list is folded first. */
static const Value *reduce_fold_list(Machine *m, const Value *const *a) {
  const Value *acc = NULL;
  Spine s;
  uint32_t i;
  if (!spine_of(m, a[2], &s))
    return NULL;
  switch (scrut_of(s.tail)) {
  case SCRUT_NEUTRAL:
    acc = make(m, VAL_STUCK, OP_FOLD_LIST, 0, 3, a[0], a[1], s.tail);
    break;
  case SCRUT_VALUE:
    acc = val_is(s.tail, OP_NIL) ? a[1] : internal(m, "a list that does not end in nil");
    break;
  }
  for (i = s.count; i > 0 && acc != NULL; i--)
    acc = apply_value(m, apply_value(m, a[0], s.cells[i - 1u]->args[0]), acc);
  return acc;
}

/* The number of constructors of the block of F (S6), or of F. */
static uint32_t block_ctors(const Machine *m, const FamilyInfo *f) {
  const FamilyInfo *last = &m->families[f->block_first + f->block_count - 1u];
  return f->block_count > 1u ? last->first_ctor + last->ctor_count - m->families[f->block_first].first_ctor : f->ctor_count;
}

/* The result type of a fold at FAMILY: CASES[NCASES], or for a block of n
   sorts (S6) the target of FAMILY in the n targets before it. */
static const Value *fold_res(const Machine *m, uint32_t family, const Value *const *cases, uint32_t ncases) {
  const FamilyInfo *f = &m->families[family];
  return f->block_count > 1u ? cases[ncases - f->block_count + (family - f->block_first)] : cases[ncases];
}

/* The sort of the recursive field FIELD of a constructor of FAMILY: the
   head of its type, a sort of the block (S6). */
static uint32_t field_sort(const FieldInfo *field, uint32_t family) {
  const Core *t = field->path ? field->type->b : field->type;
  return t != NULL && t->kind == CORE_OP && t->op == OP_FAMILY ? t->inst : family;
}

/* CASES holds NCASES cases, then the result type RES at CASES[NCASES]. A
   block fold (S6) has the targets of its sorts at the end of the cases,
   and RES is the target of FAMILY. */
static const Value *stuck_fold(Machine *m, uint32_t family, const Value *const *cases, uint32_t ncases, const Value *x) {
  const Value **args = arena_alloc(m->arena, ((size_t)ncases + 2u) * sizeof *args);
  uint32_t i;
  if (args == NULL)
    return oom(m);
  for (i = 0; i < ncases; i++)
    args[i] = cases[i];
  args[ncases] = fold_res(m, family, cases, ncases);
  args[ncases + 1u] = x;
  return val_op(m, VAL_STUCK, OP_FOLD_FAMILY, family, 0, args, ncases + 2u);
}

static const Value *fold_path(Machine *m, uint32_t family, const Value *const *cases, uint32_t ncases, const Value *x, const Value *p);
static const Value *fold_hcomp(Machine *m, uint32_t family, const Value *const *cases, uint32_t ncases, const Value *x);
static const Value *fold_path_field(Machine *m, uint32_t family, const Value *const *cases, uint32_t ncases, const Value *x, uint32_t field);
static const Value *fold_square(Machine *m, uint32_t family, const Value *const *cases, uint32_t ncases, const Value *x, const Value *s);
static const Value *kan_closure4(Machine *m, ValKind kind, ClosTag tag, uint32_t field, uint32_t argc, const Value *x, const Value *y, const Value *z, const Value *w);

/* fold case... x over a domain family: the case of the constructor of X,
   applied to its fields. A recursive field and a path field (S4 item 14)
   arrive folded. CASES holds
   NCASES cases, then the result type RES. A formal hcomp goes to
   fold_hcomp. */
static const Value *fold_family(Machine *m, uint32_t family, const Value *const *cases, uint32_t ncases, const Value *x) {
  const FamilyInfo *fam;
  const CtorInfo *ctor;
  const Value *acc;
  const Value *field;
  uint32_t base;
  uint32_t i;
  if (x == NULL)
    return NULL;
  switch (scrut_of(x)) {
  case SCRUT_NEUTRAL:
    return stuck_fold(m, family, cases, ncases, x);
  case SCRUT_VALUE:
    break;
  }
  if (val_is(x, OP_HCOMP) && x->argc == 4u)
    return fold_hcomp(m, family, cases, ncases, x);
  if (!val_is(x, OP_CTOR) || x->inst >= m->ctor_count || family >= m->family_count)
    return internal(m, "a fold of a value that is not in the family");
  fam = &m->families[family];
  ctor = &m->ctors[x->inst];
  /* The constructor slots of a block are contiguous (S6). */
  base = m->families[fam->block_first].first_ctor;
  if (ctor->family != family || x->inst < base || x->inst - base >= ncases || x->argc != fam->param_count + ctor->field_count + ctor->interval_count)
    return internal(m, "a fold of a constructor of another family");
  if (ctor->interval_count > 2u)
    return internal(m, "a fold of a constructor with more than 2 interval fields");
  if (!enter(m))
    return NULL;
  acc = cases[x->inst - base];
  for (i = 0; i < ctor->field_count && acc != NULL; i++) {
    field = x->args[fam->param_count + i];
    acc = apply_value(m, acc, ctor->fields[i].recursive ? fold_family(m, field_sort(&ctor->fields[i], family), cases, ncases, field) : ctor->fields[i].path ? fold_path_field(m, family, cases, ncases, x, i) : field);
  }
  if (ctor->interval_count == 1u && acc != NULL)
    acc = fold_path(m, family, cases, ncases, x, acc);
  if (ctor->interval_count == 2u && acc != NULL)
    acc = fold_square(m, family, cases, ncases, x, acc);
  m->depth--;
  return acc;
}

/* (case args') @ r for the path constructor value X at the interval R (S4
   R4 (a)). P is the case at the folded fields. The ends are the folds of
   X at i0 and i1, for a neutral P. */
static const Value *fold_path(Machine *m, uint32_t family, const Value *const *cases, uint32_t ncases, const Value *x, const Value *p) {
  const Value *ends[2];
  const Value **a;
  uint32_t i;
  int side;
  for (side = 0; side < 2; side++) {
    a = arena_alloc(m->arena, (size_t)x->argc * sizeof *a);
    if (a == NULL)
      return oom(m);
    for (i = 0; i + 1u < x->argc; i++)
      a[i] = x->args[i];
    a[x->argc - 1u] = val_iend(m, side);
    ends[side] = fold_family(m, family, cases, ncases, val_ctor(m, x->inst, a, x->argc));
  }
  return path_apply(m, p, x->args[x->argc - 1u], ends[0], ends[1]);
}

/* The constructor value X with its 2 interval fields set to R1 and R2. At
   an end it reduces to its boundary. */
static const Value *ctor_at2(Machine *m, const Value *x, const Value *r1, const Value *r2) {
  const Value **a = arena_alloc(m->arena, (size_t)x->argc * sizeof *a);
  uint32_t i;
  if (a == NULL || r1 == NULL || r2 == NULL)
    return a == NULL ? oom(m) : NULL;
  for (i = 0; i + 2u < x->argc; i++)
    a[i] = x->args[i];
  a[x->argc - 2u] = r1;
  a[x->argc - 1u] = r2;
  return val_ctor(m, x->inst, a, x->argc);
}

/* (case args') @ r1 @ r2 for the constructor value X with 2 interval
   fields (S4 item 15). S is the case at the folded fields, a square. For
   a neutral S, the outer ends are the folds of X at i0 and i1 in the
   first interval field, as paths in the second (CLOS_FOLD_FACE); the
   inner ends are the folds of X at r1 and i0, i1. */
static const Value *fold_square(Machine *m, uint32_t family, const Value *const *cases, uint32_t ncases, const Value *x, const Value *s) {
  const Value *stuck = stuck_fold(m, family, cases, ncases, x);
  const Value *r1 = x->args[x->argc - 2u];
  const Value *outer[2];
  const Value *inner[2];
  int side;
  for (side = 0; side < 2; side++) {
    outer[side] = kan_closure4(m, VAL_PLAM, CLOS_FOLD_FACE, family, 3u, x, val_iend(m, side), stuck, NULL);
    inner[side] = fold_family(m, family, cases, ncases, ctor_at2(m, x, r1, val_iend(m, side)));
    if (outer[side] == NULL || inner[side] == NULL)
      return NULL;
  }
  return path_apply(m, path_apply(m, s, r1, outer[0], outer[1]), x->args[x->argc - 1u], inner[0], inner[1]);
}

/* A neutral elim over the domain family FAMILY. A holds the
   motive, the N - 2 cases and the scrutinee at A[N - 1]. */
static const Value *stuck_elim(Machine *m, uint32_t family, const Value *const *a, uint32_t n) {
  return val_op(m, VAL_STUCK, OP_ELIM, n - 2u, family + 1u, a, n);
}

/* The elim A[0 .. N - 1] at X in place of the scrutinee A[N - 1]. */
static const Value *elim_at(Machine *m, uint32_t family, const Value *const *a, uint32_t n, const Value *x) {
  const Value **b = arena_alloc(m->arena, (size_t)n * sizeof *b);
  uint32_t i;
  if (b == NULL)
    return oom(m);
  for (i = 0; i + 1u < n; i++)
    b[i] = a[i];
  b[n - 1u] = x;
  return elim_family(m, family, b, n);
}

/* (case fields) @ r for the path constructor value x = A[N - 1] at r. P is
   the case at the fields. The ends are the elims of x at i0 and i1, for a
   neutral P (as fold_path). */
static const Value *elim_path(Machine *m, uint32_t family, const Value *const *a, uint32_t n, const Value *p) {
  const Value *x = a[n - 1u];
  const Value *ends[2];
  const Value **b;
  uint32_t i;
  int side;
  for (side = 0; side < 2; side++) {
    b = arena_alloc(m->arena, (size_t)x->argc * sizeof *b);
    if (b == NULL)
      return oom(m);
    for (i = 0; i + 1u < x->argc; i++)
      b[i] = x->args[i];
    b[x->argc - 1u] = val_iend(m, side);
    ends[side] = elim_at(m, family, a, n, val_ctor(m, x->inst, b, x->argc));
  }
  return path_apply(m, p, x->args[x->argc - 1u], ends[0], ends[1]);
}

/* (case fields) @ r1 @ r2 for the constructor value x = A[N - 1] with 2
   interval fields. S is the case at the fields, a square. The faces are
   as in fold_square, over a stuck elim of x (CLOS_FOLD_FACE). */
static const Value *elim_square(Machine *m, uint32_t family, const Value *const *a, uint32_t n, const Value *s) {
  const Value *x = a[n - 1u];
  const Value *stuck = stuck_elim(m, family, a, n);
  const Value *r1 = x->args[x->argc - 2u];
  const Value *outer[2];
  const Value *inner[2];
  int side;
  for (side = 0; side < 2; side++) {
    outer[side] = kan_closure4(m, VAL_PLAM, CLOS_FOLD_FACE, family, 3u, x, val_iend(m, side), stuck, NULL);
    inner[side] = elim_at(m, family, a, n, ctor_at2(m, x, r1, val_iend(m, side)));
    if (outer[side] == NULL || inner[side] == NULL)
      return NULL;
  }
  return path_apply(m, path_apply(m, s, r1, outer[0], outer[1]), x->args[x->argc - 1u], inner[0], inner[1]);
}

/* elim P c1 .. cn x over the domain family FAMILY. The case
   of the constructor of x takes each field, then for a recursive field its
   elim, and for a path field the elim along it (CLOS_FOLD_PATH). A path
   constructor and a squash go to elim_path and elim_square. A neutral x
   and a formal hcomp stay neutral. */
static const Value *elim_family(Machine *m, uint32_t family, const Value *const *a, uint32_t n) {
  const Value *x = a[n - 1u];
  const FamilyInfo *fam;
  const CtorInfo *ctor;
  const FieldInfo *f;
  const Value *acc;
  const Value *out;
  uint32_t p;
  uint32_t i;
  if (x == NULL)
    return NULL;
  if (blocked(m, x, OP_ELIM, n - 2u, family + 1u, a, n, &out))
    return out;
  if (val_is(x, OP_HCOMP))
    return stuck_elim(m, family, a, n);
  if (family >= m->family_count || !val_is(x, OP_CTOR) || x->inst >= m->ctor_count)
    return internal(m, "an elim of a value that is not in the family");
  fam = &m->families[family];
  ctor = &m->ctors[x->inst];
  p = fam->param_count;
  if (ctor->family != family || x->inst < fam->first_ctor || x->inst - fam->first_ctor >= n - 2u || x->argc != p + ctor->field_count + ctor->interval_count)
    return internal(m, "an elim of a constructor of another family");
  if (ctor->interval_count > 2u)
    return internal(m, "an elim of a constructor with more than 2 interval fields");
  if (!enter(m))
    return NULL;
  acc = a[1u + (x->inst - fam->first_ctor)];
  for (i = 0; i < ctor->field_count && acc != NULL; i++) {
    f = &ctor->fields[i];
    acc = apply_value(m, acc, x->args[p + i]);
    if (f->recursive && acc != NULL)
      acc = apply_value(m, acc, elim_at(m, family, a, n, x->args[p + i]));
    if (f->path && acc != NULL)
      acc = apply_value(m, acc, kan_closure4(m, VAL_PLAM, CLOS_FOLD_PATH, family, 4u, x->args[p + i], x->args[p + f->ends[0]], x->args[p + f->ends[1]], stuck_elim(m, family, a, n)));
  }
  if (ctor->interval_count == 1u && acc != NULL)
    acc = elim_path(m, family, a, n, acc);
  if (ctor->interval_count == 2u && acc != NULL)
    acc = elim_square(m, family, a, n, acc);
  m->depth--;
  return acc;
}

/* 1 when the step result R ends the list. *TAIL is then the end. */
static int unfold_end(Machine *m, const Value *g, uint64_t left, const Value *seed, const Value *r, const Value **tail) {
  const Value *p = val_is(r, OP_SOME) ? r->args[0] : r;
  if (val_is(r, OP_NONE)) {
    *tail = constant(m, OP_NIL);
    return 1;
  }
  switch (scrut_of(p)) {
  case SCRUT_NEUTRAL:
    *tail = make(m, VAL_STUCK, OP_UNFOLD, 0, 3, g, val_nat(m, left), seed);
    return 1;
  case SCRUT_VALUE:
    break;
  }
  if (val_is(p, OP_PAIR))
    return 0;
  *tail = internal(m, "an unfold step that is not an Option of a pair");
  return 1;
}

/* unfold g limit seed: at most LIMIT elements. */
static const Value *reduce_unfold(Machine *m, const Value *const *a, uint32_t n) {
  const Value *seed = a[2];
  const Value *out;
  const Value *r;
  const Value *tail = NULL;
  ValBuf items;
  uint64_t i;
  if (blocked(m, a[1], OP_UNFOLD, 0, 0, a, n, &out))
    return out;
  if (a[1]->kind != VAL_NAT)
    return internal(m, "an unfold limit that is not a Nat");
  buf_init(&items);
  for (i = 0; i < a[1]->nat; i++) {
    r = spend(m, 1) ? apply_value(m, a[0], seed) : NULL;
    if (r == NULL)
      return NULL;
    if (unfold_end(m, a[0], a[1]->nat - i, seed, r, &tail))
      return build_list(m, items.items, items.count, tail);
    if (!buf_push(m, &items, r->args[0]->args[0]))
      return NULL;
    seed = r->args[0]->args[1];
  }
  return build_list(m, items.items, items.count, constant(m, OP_NIL));
}

static const Value *filter_option(Machine *m, const Value *const *a, uint32_t n) {
  const Value *test;
  const Value *out;
  if (!val_is(a[1], OP_SOME))
    return a[1];
  test = apply_value(m, a[0], a[1]->args[0]);
  if (test == NULL)
    return NULL;
  if (blocked(m, test, OP_FILTER, CARRIER_OPTION, 0, a, n, &out))
    return out;
  return val_is(test, OP_FLAG_YES) ? a[1] : constant(m, OP_NONE);
}

static const Value *filter_list(Machine *m, const Value *const *a) {
  const Value *test;
  Spine s;
  ValBuf kept;
  uint32_t i;
  if (!spine_of(m, a[1], &s))
    return NULL;
  buf_init(&kept);
  for (i = 0; i < s.count; i++) {
    test = apply_value(m, a[0], s.cells[i]->args[0]);
    if (test == NULL)
      return NULL;
    switch (scrut_of(test)) {
    case SCRUT_NEUTRAL:
      return build_list(m, kept.items, kept.count, make(m, VAL_STUCK, OP_FILTER, CARRIER_LIST, 2, a[0], s.cells[i], NULL));
    case SCRUT_VALUE:
      break;
    }
    if (val_is(test, OP_FLAG_YES) && !buf_push(m, &kept, s.cells[i]->args[0]))
      return NULL;
  }
  return build_list(m, kept.items, kept.count, list_tail(m, s.tail, OP_FILTER, CARRIER_LIST, a[0]));
}

static const Value *reduce_filter(Machine *m, uint32_t inst, const Value *const *a, uint32_t n) {
  const Value *out;
  if (blocked(m, a[1], OP_FILTER, inst, 0, a, n, &out))
    return out;
  switch ((Carrier)inst) {
  case CARRIER_OPTION:
    return filter_option(m, a, n);
  case CARRIER_LIST:
    return filter_list(m, a);
  case CARRIER_SUM:
    break;
  }
  return internal(m, "a filter with no instance");
}

/* 1 when both arguments are numbers. Else *OUT is the stuck operation. */
static int nat_args(Machine *m, Op op, const Value *const *a, uint32_t n, uint64_t *x, uint64_t *y, const Value **out) {
  if (blocked(m, a[0], op, 0, 0, a, n, out) || blocked(m, a[1], op, 0, 0, a, n, out))
    return 0;
  if (a[0]->kind != VAL_NAT || a[1]->kind != VAL_NAT) {
    *out = internal(m, "a Nat operation on a value that is not a Nat");
    return 0;
  }
  *x = a[0]->nat;
  *y = a[1]->nat;
  return 1;
}

/* 1 when x + y (ADD) or x * y is at most 2^64 - 1. The product test is a
   divide under a non-zero test: the tcc host has no 128-bit type. */
static int nat_fits(int add, uint64_t x, uint64_t y) {
  return add ? x + y >= x : x == 0 || y <= UINT64_MAX / x;
}

static int u32_fits(int add, uint64_t x, uint64_t y) {
  if (x > UINT32_MAX || y > UINT32_MAX)
    return 0;
  return add ? x + y <= UINT32_MAX : x * y <= UINT32_MAX;
}

/* natAdd/natMul, u32Add/u32Mul, u64Add/u64Mul: the word result with fits
   evidence in a[2]. */
static const Value *nat_arith(Machine *m, Op op, const Value *const *a, uint32_t n) {
  const Value *out;
  uint64_t x = 0;
  uint64_t y = 0;
  int add = op == OP_NAT_ADD || op == OP_U32_ADD || op == OP_U64_ADD;
  int is_u32 = op == OP_U32_ADD || op == OP_U32_MUL;
  if (!nat_args(m, op, a, n, &x, &y, &out) || blocked(m, a[2], op, 0, 0, a, n, &out))
    return out;
  if (!val_is(a[2], OP_FITS) || !(is_u32 ? u32_fits(add, x, y) : nat_fits(add, x, y)))
    return internal(m, "a checked add or mul with evidence that does not hold");
  return val_nat(m, add ? x + y : x * y);
}

/* addFits T a b and mulFits T a b: some fits when the result fits in T, else none. */
static const Value *fits_of(Machine *m, Op op, const Value *const *a, uint32_t n) {
  const Value *out;
  uint64_t x = 0;
  uint64_t y = 0;
  int add = op == OP_ADD_FITS_OF;
  int ok;
  if (blocked(m, a[0], op, 0, 0, a, n, &out) || blocked(m, a[1], op, 0, 0, a, n, &out) || blocked(m, a[2], op, 0, 0, a, n, &out))
    return out;
  if (a[1]->kind != VAL_NAT || a[2]->kind != VAL_NAT)
    return internal(m, "a fits test on a value that is not a word");
  x = a[1]->nat;
  y = a[2]->nat;
  ok = val_is(a[0], OP_U32) ? u32_fits(add, x, y) : nat_fits(add, x, y);
  return ok ? make(m, VAL_OP, OP_SOME, 0, 1, constant(m, OP_FITS), NULL, NULL) : constant(m, OP_NONE);
}

/* len A X: the op count of the FreeMon value
   X = A[1]. fmEta counts 1, fmUnit 0, fmMul the sum of its sides. A path
   constructor counts one end (the laws keep the count): fmAssoc the sum of
   its 3 fields; fmUnitL and fmUnitR the count of their first field.
   An open fmSquash or hcomp with active faces stays stuck: its boundary
   can be a neutral path application whose count is not yet known. An
   hcomp with a false face counts its base. */
static const Value *fm_len(Machine *m, const Value *const *a, uint32_t n);

/* The sum of the counts of the fields FIRST .. FIRST + COUNT - 1 of
   X = A[1]. A neutral count makes the len of X stuck. A sum above 2^64 - 1
   is an internal error: the value needs 2^64 fmEta nodes (S3). */
static const Value *fm_len_sum(Machine *m, const Value *const *a, uint32_t n, uint32_t first, uint32_t count) {
  const Value *x = a[1];
  const Value *part;
  const Value *sub[2];
  uint64_t sum = 0;
  uint32_t i;
  if (first + count > x->argc)
    return internal(m, "a len of a constructor with too few fields");
  if (!enter(m))
    return NULL;
  sub[0] = a[0];
  for (i = 0; i < count; i++) {
    sub[1] = x->args[first + i];
    part = fm_len(m, sub, 2u);
    if (part == NULL || part->kind != VAL_NAT) {
      m->depth--;
      return part == NULL ? part : val_op(m, VAL_STUCK, OP_FM_LEN, 0, 0, a, n);
    }
    if (sum + part->nat < sum) {
      m->depth--;
      return internal(m, "a len above 2^64 - 1");
    }
    sum += part->nat;
  }
  m->depth--;
  return val_nat(m, sum);
}

static const Value *fm_len(Machine *m, const Value *const *a, uint32_t n) {
  const Value *x = a[1];
  const Value *out;
  const char *name;
  uint32_t p;
  if (x == NULL)
    return NULL;
  if (blocked(m, x, OP_FM_LEN, 0, 0, a, n, &out))
    return out;
  if (val_is(x, OP_HCOMP) && x->argc == 4u)
    return ival_is_end(x->args[1], 0) ? fm_len_sum(m, a, n, 3u, 1u) : val_op(m, VAL_STUCK, OP_FM_LEN, 0, 0, a, n);
  if (!val_is(x, OP_CTOR) || x->inst >= m->ctor_count || m->ctors[x->inst].family >= m->family_count)
    return internal(m, "a len of a value that is not a FreeMon constructor");
  name = m->ctors[x->inst].name;
  p = m->families[m->ctors[x->inst].family].param_count;
  if (strcmp(name, "fmEta") == 0)
    return val_nat(m, 1);
  if (strcmp(name, "fmUnit") == 0)
    return val_nat(m, 0);
  if (strcmp(name, "fmMul") == 0)
    return fm_len_sum(m, a, n, p, 2u);
  if (strcmp(name, "fmAssoc") == 0)
    return fm_len_sum(m, a, n, p, 3u);
  if (strcmp(name, "fmUnitL") == 0 || strcmp(name, "fmUnitR") == 0)
    return fm_len_sum(m, a, n, p, 1u);
  if (strcmp(name, "fmSquash") == 0)
    return val_op(m, VAL_STUCK, OP_FM_LEN, 0, 0, a, n);
  return internal(m, "a len of a constructor of another family");
}

static const Value *nat_sub(Machine *m, Op op, const Value *const *a, uint32_t n) {
  const Value *out;
  uint64_t x = 0;
  uint64_t y = 0;
  if (!nat_args(m, op, a, n, &x, &y, &out))
    return out;
  if (op == OP_U32_SUB && (x > UINT32_MAX || y > UINT32_MAX))
    return internal(m, "a u32Sub on a value above 2^32 - 1");
  return val_nat(m, x < y ? 0 : x - y);
}

/* natDiv/natMod, u32Div/u32Mod, u64Div/u64Mod: the floor and the rest.
   The divisor is a NonZero value, so it is not 0. */
static const Value *nat_divmod(Machine *m, Op op, const Value *const *a, uint32_t n) {
  const Value *out;
  uint64_t x = 0;
  uint64_t y = 0;
  int is_div = op == OP_NAT_DIV || op == OP_U32_DIV || op == OP_U64_DIV;
  int is_u32 = op == OP_U32_DIV || op == OP_U32_MOD;
  if (!nat_args(m, op, a, n, &x, &y, &out))
    return out;
  if (y == 0)
    return internal(m, "a division or remainder with a 0 divisor");
  if (is_u32 && (x > UINT32_MAX || y > UINT32_MAX))
    return internal(m, "a u32Div or u32Mod on a value above 2^32 - 1");
  return val_nat(m, is_div ? x / y : x % y);
}

/* Slice U2d: 1 when V is a canonical fVal [p, w0, w1, w2, w3]. */
static int f_val_ok(const Value *v) {
  uint32_t i;
  if (!val_is(v, OP_F_VAL) || v->argc != 5u)
    return 0;
  for (i = 1u; i < 5u; i++) {
    if (v->args[i]->kind != VAL_NAT)
      return 0;
  }
  if (val_is(v->args[0], OP_FIELD_BN254)) {
    uint64_t w[4];
    Fe fe;
    for (i = 0; i < 4u; i++)
      w[i] = v->args[1u + i]->nat;
    return fr_from_u64x4(&fe, w);
  }
  if (val_is(v->args[0], OP_FIELD_GOLDILOCKS))
    return v->args[1]->nat < FG_MODULUS && v->args[2]->nat == 0u && v->args[3]->nat == 0u && v->args[4]->nat == 0u;
  return 0;
}

static int f_val_same(const Value *x, const Value *y) {
  uint32_t i;
  int same = x->args[0]->op == y->args[0]->op;
  for (i = 1u; same && i < 5u; i++)
    same = x->args[i]->nat == y->args[i]->nat;
  return same;
}

/* nonZero x (S3, S4 U2b, U2d): some x when x is not 0, else none.
   The NonZero value is the base value. */
static const Value *nonzero_of(Machine *m, const Value *const *a, uint32_t n) {
  const Value *out;
  if (blocked(m, a[0], OP_NONZERO_OF, 0, 0, a, n, &out))
    return out;
  if (a[0]->kind == VAL_NAT)
    return a[0]->nat == 0 ? constant(m, OP_NONE) : make(m, VAL_OP, OP_SOME, 0, 1, a[0], NULL, NULL);
  if (f_val_ok(a[0])) {
    int z = a[0]->args[1]->nat == 0u && a[0]->args[2]->nat == 0u && a[0]->args[3]->nat == 0u && a[0]->args[4]->nat == 0u;
    return z ? constant(m, OP_NONE) : make(m, VAL_OP, OP_SOME, 0, 1, a[0], NULL, NULL);
  }
  return internal(m, "nonZero on a value that is not a word or field element");
}

/* nonZeroValue x (S3): the base value. An open x stays stuck. */
static const Value *nonzero_value(Machine *m, const Value *const *a, uint32_t n) {
  const Value *out;
  if (blocked(m, a[0], OP_NONZERO_VALUE, 0, 0, a, n, &out))
    return out;
  return a[0];
}

/* finAdd n a b: (a + b) mod n, with no overflow. A[0] is n. */
static const Value *fin_add(Machine *m, const Value *const *a, uint32_t n) {
  const Value *out;
  uint64_t k = 0;
  uint64_t x = 0;
  uint64_t y = 0;
  if (!nat_args(m, OP_FIN_ADD, a, n, &k, &x, &out))
    return out;
  if (blocked(m, a[2], OP_FIN_ADD, 0, 0, a, n, &out))
    return out;
  if (a[2]->kind != VAL_NAT)
    return internal(m, "a Fin operation on a value that is not a number");
  y = a[2]->nat;
  if (k == 0)
    return internal(m, "a Fin 0 operation");
  x %= k;
  y %= k;
  return val_nat(m, x >= k - y ? x - (k - y) : x + y);
}

/* finNeg n a: (n - a) mod n. A[0] is n. */
static const Value *fin_neg(Machine *m, const Value *const *a, uint32_t n) {
  const Value *out;
  uint64_t k = 0;
  uint64_t x = 0;
  if (!nat_args(m, OP_FIN_NEG, a, n, &k, &x, &out))
    return out;
  if (k == 0)
    return internal(m, "a Fin 0 operation");
  x %= k;
  return val_nat(m, x == 0 ? 0 : k - x);
}

/* The finAll case term: k, body0, ..., body(n-1). Body j at the literal j;
   a neutral k keeps the full argument list. At a literal, eval_op evals
   only the body of that literal, so a literal seldom gets here. */
static const Value *fin_case(Machine *m, const Value *const *a, uint32_t n) {
  const Value *out;
  if (blocked(m, a[0], OP_FIN_CASE, 0, 0, a, n, &out))
    return out;
  if (a[0]->kind != VAL_NAT || a[0]->nat >= n - 1u)
    return internal(m, "a Fin case on a value out of range");
  return a[a[0]->nat + 1u];
}

static const Value *nat_test(Machine *m, Op op, const Value *const *a, uint32_t n) {
  const Value *out;
  uint64_t x = 0;
  uint64_t y = 0;
  if (!nat_args(m, op, a, n, &x, &y, &out))
    return out;
  return flag(m, op == OP_NAT_EQ ? x == y : x <= y);
}

static const Value *reduce_flag_if(Machine *m, const Value *const *a, uint32_t n) {
  const Value *out;
  if (blocked(m, a[0], OP_FLAG_IF, 0, 0, a, n, &out))
    return out;
  if (val_is(a[0], OP_FLAG_YES))
    return a[1];
  if (val_is(a[0], OP_FLAG_NO))
    return a[2];
  return internal(m, "a flagIf of a value that is not a Flag");
}

static const Value *bool_val(Machine *m, int b) {
  return constant(m, b ? OP_TRUE : OP_FALSE);
}

static int bool_arg(Machine *m, Op op, const Value *const *a, uint32_t n, uint32_t idx, int *val, const Value **out) {
  if (blocked(m, a[idx], op, 0, 0, a, n, out))
    return 0;
  if (val_is(a[idx], OP_TRUE)) {
    *val = 1;
    return 1;
  }
  if (val_is(a[idx], OP_FALSE)) {
    *val = 0;
    return 1;
  }
  *out = internal(m, "a Bool operation on a value that is not a Bool");
  return 0;
}

static const Value *reduce_bool_if(Machine *m, const Value *const *a, uint32_t n) {
  const Value *out;
  int b = 0;
  if (!bool_arg(m, OP_BOOL_IF, a, n, 0, &b, &out))
    return out;
  return b ? a[1] : a[2];
}

static const Value *reduce_bool_not(Machine *m, const Value *const *a, uint32_t n) {
  const Value *out;
  int b = 0;
  if (!bool_arg(m, OP_BOOL_NOT, a, n, 0, &b, &out))
    return out;
  return bool_val(m, !b);
}

static const Value *reduce_bool_bin(Machine *m, Op op, const Value *const *a, uint32_t n) {
  const Value *out;
  int x = 0;
  int y = 0;
  if (!bool_arg(m, op, a, n, 0, &x, &out) || !bool_arg(m, op, a, n, 1, &y, &out))
    return out;
  if (op == OP_BOOL_AND)
    return bool_val(m, x && y);
  if (op == OP_BOOL_OR)
    return bool_val(m, x || y);
  if (op == OP_BOOL_XOR)
    return bool_val(m, x != y);
  return bool_val(m, x == y);
}

static const Value *word_cmp(Machine *m, Op op, const Value *const *a, uint32_t n) {
  const Value *out;
  uint64_t x = 0;
  uint64_t y = 0;
  int is_u32 = op == OP_U32_EQ || op == OP_U32_LE || op == OP_U32_LT;
  if (!nat_args(m, op, a, n, &x, &y, &out))
    return out;
  if (is_u32 && (x > UINT32_MAX || y > UINT32_MAX))
    return internal(m, "a U32 comparison on a value above 2^32 - 1");
  if (op == OP_U32_EQ || op == OP_U64_EQ)
    return bool_val(m, x == y);
  if (op == OP_U32_LE || op == OP_U64_LE)
    return bool_val(m, x <= y);
  return bool_val(m, x < y);
}

static const Value *word_u32_to_u64(Machine *m, const Value *const *a, uint32_t n) {
  const Value *out;
  if (blocked(m, a[0], OP_U32_TO_U64, 0, 0, a, n, &out))
    return out;
  if (a[0]->kind != VAL_NAT || a[0]->nat > UINT32_MAX)
    return internal(m, "u32ToU64 on a value that is not a U32");
  return a[0];
}

static const Value *word_u64_to_u32(Machine *m, const Value *const *a, uint32_t n) {
  const Value *out;
  if (blocked(m, a[0], OP_U64_TO_U32, 0, 0, a, n, &out))
    return out;
  if (a[0]->kind != VAL_NAT)
    return internal(m, "u64ToU32 on a value that is not a U64");
  return a[0]->nat <= UINT32_MAX ? make(m, VAL_OP, OP_SOME, 0, 1, a[0], NULL, NULL) : constant(m, OP_NONE);
}

/* Slice U2c. A canonical bytes value is bytesVal [len, w0, ..., w(k-1)],
   k = (len + 7) / 8, len <= BYTES_MAX. Byte i is big-endian in word i / 8
   at shift 56 - 8 (i % 8); the tail bits of the last word are 0. */
static int bytes_ok(const Value *b) {
  uint64_t len;
  uint32_t i;
  if (!val_is(b, OP_BYTES_VAL) || b->argc < 1u || b->args[0]->kind != VAL_NAT || b->args[0]->nat > BYTES_MAX)
    return 0;
  len = b->args[0]->nat;
  if (b->argc != 1u + (uint32_t)((len + 7u) / 8u))
    return 0;
  for (i = 1u; i < b->argc; i++)
    if (b->args[i]->kind != VAL_NAT)
      return 0;
  return 1;
}

/* 1 when the canonical bytes values X and Y hold the same bytes. */
static int bytes_same(const Value *x, const Value *y) {
  uint32_t i;
  int same = x->argc == y->argc;
  for (i = 0; same && i < x->argc; i++)
    same = x->args[i]->nat == y->args[i]->nat;
  return same;
}

/* Byte I (I < len) of the canonical bytes value B. */
static uint64_t bytes_at(const Value *b, uint64_t i) {
  return (b->args[1u + i / 8u]->nat >> (56u - 8u * (i % 8u))) & 0xffu;
}

/* The canonical bytes value of the LEN bytes in BUF (LEN <= BYTES_MAX). */
static const Value *bytes_make(Machine *m, const uint8_t *buf, uint64_t len) {
  const Value *bm_args[1u + BYTES_MAX / 8u];
  uint32_t bm_k = (uint32_t)((len + 7u) / 8u);
  uint32_t j;
  uint64_t i;
  bm_args[0] = val_nat(m, len);
  for (j = 0; j < bm_k; j++) {
    uint64_t w = 0;
    for (i = 0; i < 8u; i++)
      w = (w << 8) | (8u * j + i < len ? (uint64_t)buf[8u * j + i] : 0u);
    bm_args[1u + j] = val_nat(m, w);
  }
  return val_op(m, VAL_OP, OP_BYTES_VAL, 0, 0, bm_args, 1u + bm_k);
}

/* 1 when A[IDX] is a number (*X). Else *OUT is the stuck op or an error. */
static int word_arg(Machine *m, Op op, const Value *const *a, uint32_t n, uint32_t idx, uint64_t *x, const Value **out) {
  if (blocked(m, a[idx], op, 0, 0, a, n, out))
    return 0;
  if (a[idx]->kind != VAL_NAT) {
    *out = internal(m, "a word operation on a value that is not a number");
    return 0;
  }
  *x = a[idx]->nat;
  return 1;
}

/* 1 when A[IDX] is a canonical bytes value. */
static int bytes_arg(Machine *m, Op op, const Value *const *a, uint32_t n, uint32_t idx, const Value **out) {
  if (blocked(m, a[idx], op, 0, 0, a, n, out))
    return 0;
  if (!bytes_ok(a[idx])) {
    *out = internal(m, "a Bytes operation on a value that is not canonical bytes");
    return 0;
  }
  return 1;
}

/* 1 when A[IDX] is the fits evidence. */
static int fits_arg(Machine *m, Op op, const Value *const *a, uint32_t n, uint32_t idx, const Value **out) {
  if (blocked(m, a[idx], op, 0, 0, a, n, out))
    return 0;
  if (!val_is(a[idx], OP_FITS)) {
    *out = internal(m, "a Bytes operation with evidence that is not fits");
    return 0;
  }
  return 1;
}

/* bytesZero n: n zero bytes. */
static const Value *bytes_zero(Machine *m, const Value *const *a, uint32_t n) {
  uint8_t bz_buf[BYTES_MAX];
  const Value *out;
  uint64_t len = 0;
  if (!word_arg(m, OP_BYTES_ZERO, a, n, 0u, &len, &out))
    return out;
  if (len > BYTES_MAX) {
    diag_fail(m->diag, "BYTES_RANGE", m->def, "bytesZero of %llu bytes is above %u bytes", (unsigned long long)len, BYTES_MAX);
    return NULL;
  }
  memset(bz_buf, 0, sizeof bz_buf);
  return bytes_make(m, bz_buf, len);
}

/* bytesEq n a b: true when the bytes are the same. */
static const Value *bytes_eq(Machine *m, const Value *const *a, uint32_t n) {
  const Value *out;
  uint32_t i;
  int same;
  if (!bytes_arg(m, OP_BYTES_EQ, a, n, 1u, &out) || !bytes_arg(m, OP_BYTES_EQ, a, n, 2u, &out))
    return out;
  same = a[1]->argc == a[2]->argc;
  for (i = 0; same && i < a[1]->argc; i++)
    same = a[1]->args[i]->nat == a[2]->args[i]->nat;
  return bool_val(m, same);
}

/* bytesConcat m n w a b: the bytes of a, then the bytes of b. */
static const Value *bytes_concat(Machine *m, const Value *const *a, uint32_t n) {
  uint8_t bc_buf[BYTES_MAX];
  const Value *out;
  uint64_t x_len;
  uint64_t y_len;
  uint64_t i;
  if (!fits_arg(m, OP_BYTES_CONCAT, a, n, 2u, &out) || !bytes_arg(m, OP_BYTES_CONCAT, a, n, 3u, &out) || !bytes_arg(m, OP_BYTES_CONCAT, a, n, 4u, &out))
    return out;
  x_len = a[3]->args[0]->nat;
  y_len = a[4]->args[0]->nat;
  if (x_len > BYTES_MAX || y_len > BYTES_MAX - x_len) {
    diag_fail(m->diag, "BYTES_RANGE", m->def, "bytesConcat length exceeds %u bytes", BYTES_MAX);
    return NULL;
  }
  for (i = 0; i < x_len; i++)
    bc_buf[i] = (uint8_t)bytes_at(a[3], i);
  for (i = 0; i < y_len; i++)
    bc_buf[x_len + i] = (uint8_t)bytes_at(a[4], i);
  return bytes_make(m, bc_buf, x_len + y_len);
}

/* bytesAt n b i: byte i of b. */
static const Value *bytes_index(Machine *m, const Value *const *a, uint32_t n) {
  const Value *out;
  uint64_t i = 0;
  if (!bytes_arg(m, OP_BYTES_AT, a, n, 1u, &out) || !word_arg(m, OP_BYTES_AT, a, n, 2u, &i, &out))
    return out;
  if (i >= a[1]->args[0]->nat)
    return internal(m, "a bytesAt index past the end");
  return val_nat(m, bytes_at(a[1], i));
}

/* sliceFits n s l: some fits when s + l <= n, else none. */
static const Value *slice_fits_of(Machine *m, const Value *const *a, uint32_t n) {
  const Value *out;
  uint64_t len = 0;
  uint64_t s = 0;
  uint64_t l = 0;
  if (!word_arg(m, OP_SLICE_FITS_OF, a, n, 0u, &len, &out) || !word_arg(m, OP_SLICE_FITS_OF, a, n, 1u, &s, &out) || !word_arg(m, OP_SLICE_FITS_OF, a, n, 2u, &l, &out))
    return out;
  return s <= len && l <= len - s ? make(m, VAL_OP, OP_SOME, 0, 1, constant(m, OP_FITS), NULL, NULL) : constant(m, OP_NONE);
}

/* bytesSlice n s l w b: the l bytes of b from offset s. */
static const Value *bytes_slice(Machine *m, const Value *const *a, uint32_t n) {
  uint8_t bs_buf[BYTES_MAX];
  const Value *out;
  uint64_t s = 0;
  uint64_t l = 0;
  uint64_t len;
  uint64_t i;
  if (!word_arg(m, OP_BYTES_SLICE, a, n, 1u, &s, &out) || !word_arg(m, OP_BYTES_SLICE, a, n, 2u, &l, &out) || !fits_arg(m, OP_BYTES_SLICE, a, n, 3u, &out) || !bytes_arg(m, OP_BYTES_SLICE, a, n, 4u, &out))
    return out;
  len = a[4]->args[0]->nat;
  if (s > len || l > len - s)
    return internal(m, "a bytesSlice with evidence that does not hold");
  for (i = 0; i < l; i++)
    bs_buf[i] = (uint8_t)bytes_at(a[4], s + i);
  return bytes_make(m, bs_buf, l);
}

/* finToU64 n x: the number x. */
static const Value *fin_to_u64(Machine *m, const Value *const *a, uint32_t n) {
  const Value *out;
  uint64_t x = 0;
  if (!word_arg(m, OP_FIN_TO_U64, a, n, 1u, &x, &out))
    return out;
  return a[1];
}

/* finOf n x: some x when x < n, else none. */
static const Value *fin_of(Machine *m, const Value *const *a, uint32_t n) {
  const Value *out;
  uint64_t k = 0;
  uint64_t x = 0;
  if (!word_arg(m, OP_FIN_OF, a, n, 0u, &k, &out) || !word_arg(m, OP_FIN_OF, a, n, 1u, &x, &out))
    return out;
  return x < k ? make(m, VAL_OP, OP_SOME, 0, 1, a[1], NULL, NULL) : constant(m, OP_NONE);
}

/* finEq n a b and finLt n a b. */
static const Value *fin_cmp(Machine *m, Op op, const Value *const *a, uint32_t n) {
  const Value *out;
  uint64_t x = 0;
  uint64_t y = 0;
  if (!word_arg(m, op, a, n, 1u, &x, &out) || !word_arg(m, op, a, n, 2u, &y, &out))
    return out;
  return bool_val(m, op == OP_FIN_EQ ? x == y : x < y);
}

/* Slice U2d: prime field reducers for BN254 Fr and Goldilocks. */
static const Value *f_make(Machine *m, Op pid, const uint64_t w[4]) {
  const Value *fm_args[5];
  fm_args[0] = constant(m, pid);
  fm_args[1] = val_nat(m, w[0]);
  fm_args[2] = val_nat(m, w[1]);
  fm_args[3] = val_nat(m, w[2]);
  fm_args[4] = val_nat(m, w[3]);
  return val_op(m, VAL_OP, OP_F_VAL, 0, 0, fm_args, 5);
}

static int f_pid_arg(Machine *m, Op op, const Value *const *a, uint32_t n, Op *pid, const Value **out) {
  if (blocked(m, a[0], op, 0, 0, a, n, out))
    return 0;
  if (!val_is(a[0], OP_FIELD_BN254) && !val_is(a[0], OP_FIELD_GOLDILOCKS)) {
    *out = internal(m, "a Field operation on a value that is not a FieldId");
    return 0;
  }
  *pid = a[0]->op;
  return 1;
}

static int f_elem_arg(Machine *m, Op op, const Value *const *a, uint32_t n, uint32_t idx, Op pid, Fe *fr_out, uint64_t *fg_out, const Value **out) {
  if (blocked(m, a[idx], op, 0, 0, a, n, out))
    return 0;
  if (!f_val_ok(a[idx]) || a[idx]->args[0]->op != pid) {
    *out = internal(m, "a Field operation on a value that is not a canonical field element");
    return 0;
  }
  if (pid == OP_FIELD_BN254) {
    uint64_t w[4];
    uint32_t i;
    for (i = 0; i < 4u; i++)
      w[i] = a[idx]->args[1u + i]->nat;
    (void)fr_from_u64x4(fr_out, w);
  } else {
    *fg_out = a[idx]->args[1]->nat;
  }
  return 1;
}

static const Value *f_const(Machine *m, Op op, const Value *const *a, uint32_t n) {
  const Value *out;
  Op pid = OP_FIELD_BN254;
  uint64_t w[4];
  if (!f_pid_arg(m, op, a, n, &pid, &out))
    return out;
  w[0] = op == OP_F_ONE ? 1u : 0u;
  w[1] = 0u;
  w[2] = 0u;
  w[3] = 0u;
  return f_make(m, pid, w);
}

static const Value *f_bin(Machine *m, Op op, const Value *const *a, uint32_t n) {
  const Value *out;
  Op pid = OP_FIELD_BN254;
  Fe fx;
  Fe fy;
  Fe fz;
  uint64_t gx = 0;
  uint64_t gy = 0;
  uint64_t w[4] = {0u, 0u, 0u, 0u};
  if (!f_pid_arg(m, op, a, n, &pid, &out))
    return out;
  if (!f_elem_arg(m, op, a, n, 1u, pid, &fx, &gx, &out) || !f_elem_arg(m, op, a, n, 2u, pid, &fy, &gy, &out))
    return out;
  if (pid == OP_FIELD_BN254) {
    if (op == OP_F_ADD)
      fr_add(&fz, &fx, &fy);
    else if (op == OP_F_SUB)
      fr_sub(&fz, &fx, &fy);
    else
      fr_mul(&fz, &fx, &fy);
    fr_to_u64x4(w, &fz);
  } else {
    w[0] = op == OP_F_ADD ? fg_add(gx, gy) : op == OP_F_SUB ? fg_sub(gx, gy) : fg_mul(gx, gy);
  }
  return f_make(m, pid, w);
}

static const Value *f_un(Machine *m, Op op, const Value *const *a, uint32_t n) {
  const Value *out;
  Op pid = OP_FIELD_BN254;
  Fe fx;
  Fe fz;
  uint64_t gx = 0;
  uint64_t w[4] = {0u, 0u, 0u, 0u};
  if (!f_pid_arg(m, op, a, n, &pid, &out))
    return out;
  if (!f_elem_arg(m, op, a, n, 1u, pid, &fx, &gx, &out))
    return out;
  if (pid == OP_FIELD_BN254) {
    if (op == OP_F_NEG)
      fr_neg(&fz, &fx);
    else if (!fr_inv(&fz, &fx))
      return internal(m, "fInv of zero");
    fr_to_u64x4(w, &fz);
  } else {
    if (op == OP_F_NEG)
      w[0] = fg_neg(gx);
    else if (!fg_inv(&w[0], gx))
      return internal(m, "fInv of zero");
  }
  return f_make(m, pid, w);
}

static const Value *f_eq_op(Machine *m, const Value *const *a, uint32_t n) {
  const Value *out;
  Op pid = OP_FIELD_BN254;
  Fe fx;
  Fe fy;
  uint64_t gx = 0;
  uint64_t gy = 0;
  if (!f_pid_arg(m, OP_F_EQ, a, n, &pid, &out))
    return out;
  if (!f_elem_arg(m, OP_F_EQ, a, n, 1u, pid, &fx, &gx, &out) || !f_elem_arg(m, OP_F_EQ, a, n, 2u, pid, &fy, &gy, &out))
    return out;
  return bool_val(m, pid == OP_FIELD_BN254 ? fr_eq(&fx, &fy) : fg_eq(gx, gy));
}

static const Value *f_from_u64(Machine *m, const Value *const *a, uint32_t n) {
  const Value *out;
  Op pid = OP_FIELD_BN254;
  uint64_t x = 0;
  uint64_t w[4] = {0u, 0u, 0u, 0u};
  if (!f_pid_arg(m, OP_F_FROM_U64, a, n, &pid, &out))
    return out;
  if (!word_arg(m, OP_F_FROM_U64, a, n, 1u, &x, &out))
    return out;
  w[0] = pid == OP_FIELD_GOLDILOCKS ? fg_from_u64(x) : x;
  return f_make(m, pid, w);
}

static const Value *f_from_bytes(Machine *m, const Value *const *a, uint32_t n) {
  const Value *out;
  Op pid = OP_FIELD_BN254;
  uint64_t need;
  uint64_t i;
  uint8_t buf[32];
  uint64_t w[4] = {0u, 0u, 0u, 0u};
  if (!f_pid_arg(m, OP_F_FROM_BYTES, a, n, &pid, &out))
    return out;
  if (!bytes_arg(m, OP_F_FROM_BYTES, a, n, 1u, &out))
    return out;
  need = pid == OP_FIELD_BN254 ? 32u : 8u;
  if (a[1]->args[0]->nat != need)
    return internal(m, "fFromBytes on a Bytes value of the wrong length");
  for (i = 0; i < need; i++)
    buf[i] = (uint8_t)bytes_at(a[1], i);
  if (pid == OP_FIELD_BN254) {
    Fe fe;
    if (!fr_from_be32(&fe, buf))
      return constant(m, OP_NONE);
    fr_to_u64x4(w, &fe);
  } else {
    if (!fg_from_be8(&w[0], buf))
      return constant(m, OP_NONE);
  }
  return make(m, VAL_OP, OP_SOME, 0, 1, f_make(m, pid, w), NULL, NULL);
}

static const Value *f_to_bytes(Machine *m, const Value *const *a, uint32_t n) {
  const Value *out;
  Op pid = OP_FIELD_BN254;
  Fe fx;
  uint64_t gx = 0;
  uint8_t buf[32];
  if (!f_pid_arg(m, OP_F_TO_BYTES, a, n, &pid, &out))
    return out;
  if (!f_elem_arg(m, OP_F_TO_BYTES, a, n, 1u, pid, &fx, &gx, &out))
    return out;
  if (pid == OP_FIELD_BN254) {
    fr_to_be32(buf, &fx);
    return bytes_make(m, buf, 32u);
  }
  fg_to_be8(buf, gx);
  return bytes_make(m, buf, 8u);
}

/* Slice U3: Record (SHA-256 and Poseidon2 O(log n) MMR, RFC 9162). */
static uint32_t rec_popcount(uint64_t x) {
  uint32_t c = 0;
  while (x != 0u) {
    c += (uint32_t)(x & 1u);
    x >>= 1;
  }
  return c;
}

static int rec_hash_id_ok(const Value *v) {
  return val_is(v, OP_HASH_SHA256) || val_is(v, OP_HASH_POSEIDON2);
}

static int rec_digest_ok(const Value *v, Op op_val) {
  uint32_t i;
  if (!val_is(v, op_val) || v->argc != 5u || !rec_hash_id_ok(v->args[0]))
    return 0;
  for (i = 1u; i < 5u; i++) {
    if (v->args[i]->kind != VAL_NAT)
      return 0;
  }
  return 1;
}

static int rec_digest_same(const Value *x, const Value *y) {
  uint32_t i;
  int same = x->args[0]->op == y->args[0]->op;
  for (i = 1u; same && i < 5u; i++)
    same = x->args[i]->nat == y->args[i]->nat;
  return same;
}

static int rec_log_ok(const Value *v) {
  uint32_t i;
  if (!val_is(v, OP_LOG_VAL) || v->argc < 2u || !rec_hash_id_ok(v->args[0]) || v->args[1]->kind != VAL_NAT)
    return 0;
  if (v->argc != 2u + 4u * rec_popcount(v->args[1]->nat))
    return 0;
  for (i = 2u; i < v->argc; i++) {
    if (v->args[i]->kind != VAL_NAT)
      return 0;
  }
  return 1;
}

static int rec_log_same(const Value *x, const Value *y) {
  uint32_t i;
  int same = x->argc == y->argc && x->args[0]->op == y->args[0]->op;
  for (i = 1u; same && i < x->argc; i++)
    same = x->args[i]->nat == y->args[i]->nat;
  return same;
}

static void rec_pack_words(const MDigest *d, uint64_t w[4]) {
  uint32_t i;
  for (i = 0; i < 4u; i++) {
    uint64_t v = 0;
    uint32_t j;
    for (j = 0; j < 8u; j++)
      v = (v << 8) | (uint64_t)d->b[8u * i + j];
    w[i] = v;
  }
}

static void rec_unpack_words(const Value *const *args, MDigest *out) {
  uint32_t i;
  for (i = 0; i < 4u; i++) {
    uint64_t v = args[i]->nat;
    uint32_t j;
    for (j = 0; j < 8u; j++)
      out->b[8u * i + j] = (unsigned char)((v >> (56u - 8u * j)) & 0xffu);
  }
}

static const Value *rec_digest_make(Machine *m, Op op_val, Op hid, const MDigest *d) {
  const Value *rd_args[5];
  uint64_t w[4];
  uint32_t i;
  rec_pack_words(d, w);
  rd_args[0] = constant(m, hid);
  for (i = 0; i < 4u; i++)
    rd_args[1u + i] = val_nat(m, w[i]);
  return val_op(m, VAL_OP, op_val, 0, 0, rd_args, 5);
}

static const Value *rec_log_make(Machine *m, Op hid, const Mmr *mmr) {
  const Value *rl_args[2u + 4u * MERKLE_PEAKS];
  uint32_t argc = 2u;
  uint32_t b = MERKLE_PEAKS;
  rl_args[0] = constant(m, hid);
  rl_args[1] = val_nat(m, mmr->size);
  while (b > 0u) {
    b--;
    if (((mmr->size >> b) & 1u) != 0u) {
      uint64_t w[4];
      uint32_t i;
      rec_pack_words(&mmr->peak[b], w);
      for (i = 0; i < 4u; i++)
        rl_args[argc++] = val_nat(m, w[i]);
    }
  }
  return val_op(m, VAL_OP, OP_LOG_VAL, 0, 0, rl_args, argc);
}

static void rec_log_unpack(const Value *v, Mmr *out) {
  uint32_t pos = 2u;
  uint32_t b = MERKLE_PEAKS;
  mmr_empty(out);
  out->size = v->args[1]->nat;
  while (b > 0u) {
    b--;
    if (((out->size >> b) & 1u) != 0u) {
      rec_unpack_words(v->args + pos, &out->peak[b]);
      pos += 4u;
    }
  }
}

static int rec_hasher(Machine *m, Op hid, MHasher *out) {
  if (hid == OP_HASH_SHA256) {
    out->kind = HASH_SHA256;
    out->p2 = NULL;
    return 1;
  }
  if (m->p2 == NULL) {
    m->p2 = arena_alloc(m->arena, sizeof(P2Params));
    if (m->p2 == NULL) {
      (void)oom(m);
      return 0;
    }
    p2_params((P2Params *)m->p2);
  }
  out->kind = HASH_POSEIDON2;
  out->p2 = (const P2Params *)m->p2;
  return 1;
}

static int rec_hid_arg(Machine *m, Op op, const Value *const *a, uint32_t n, Op *hid, const Value **out) {
  if (blocked(m, a[0], op, 0, 0, a, n, out))
    return 0;
  if (!rec_hash_id_ok(a[0])) {
    *out = internal(m, "a Record operation on a value that is not a HashId");
    return 0;
  }
  *hid = a[0]->op;
  return 1;
}

static int rec_digest_arg(Machine *m, Op op, const Value *const *a, uint32_t n, uint32_t idx, Op op_val, Op hid, MDigest *d, const Value **out) {
  if (blocked(m, a[idx], op, 0, 0, a, n, out))
    return 0;
  if (!rec_digest_ok(a[idx], op_val) || a[idx]->args[0]->op != hid) {
    *out = internal(m, "a Record operation on a value that is not a canonical digest");
    return 0;
  }
  rec_unpack_words(a[idx]->args + 1u, d);
  return 1;
}

static int rec_log_arg(Machine *m, Op op, const Value *const *a, uint32_t n, uint32_t idx, Op hid, Mmr *mmr, const Value **out) {
  if (blocked(m, a[idx], op, 0, 0, a, n, out))
    return 0;
  if (!rec_log_ok(a[idx]) || a[idx]->args[0]->op != hid) {
    *out = internal(m, "a Record operation on a value that is not a canonical log");
    return 0;
  }
  rec_log_unpack(a[idx], mmr);
  return 1;
}

static int rec_fm_digests(Machine *m, Op op, const Value *const *a, uint32_t n, Op hid, const Value *x, MDigest path[66], size_t *count, const Value **out) {
  const char *name;
  uint32_t p;
  int ok;
  if (x == NULL || !spend(m, 1)) {
    *out = NULL;
    return 0;
  }
  if (blocked(m, x, op, 0, 0, a, n, out))
    return 0;
  if (val_is(x, OP_HCOMP) && x->argc == 4u) {
    if (!ival_is_end(x->args[1], 0)) {
      *out = val_op(m, VAL_STUCK, op, 0, 0, a, n);
      return 0;
    }
    if (!enter(m)) {
      *out = NULL;
      return 0;
    }
    ok = rec_fm_digests(m, op, a, n, hid, x->args[3], path, count, out);
    m->depth--;
    return ok;
  }
  if (!val_is(x, OP_CTOR) || x->inst >= m->ctor_count || m->ctors[x->inst].family >= m->family_count) {
    *out = internal(m, "a Record proof path that is not a FreeMon constructor");
    return 0;
  }
  name = m->ctors[x->inst].name;
  p = m->families[m->ctors[x->inst].family].param_count;
  if (strcmp(name, "fmUnit") == 0)
    return 1;
  if (strcmp(name, "fmEta") == 0) {
    if (p >= x->argc) {
      *out = internal(m, "a Record proof fmEta with too few fields");
      return 0;
    }
    if (blocked(m, x->args[p], op, 0, 0, a, n, out))
      return 0;
    if (!rec_digest_ok(x->args[p], OP_DIGEST_VAL) || x->args[p]->args[0]->op != hid) {
      *out = internal(m, "a Record proof path element that is not a canonical digest");
      return 0;
    }
    if (*count < 66u) {
      rec_unpack_words(x->args[p]->args + 1u, &path[*count]);
      (*count)++;
    }
    return 1;
  }
  if (strcmp(name, "fmMul") == 0) {
    if (p + 2u > x->argc) {
      *out = internal(m, "a Record proof fmMul with too few fields");
      return 0;
    }
    if (!enter(m)) {
      *out = NULL;
      return 0;
    }
    ok = rec_fm_digests(m, op, a, n, hid, x->args[p], path, count, out) &&
         rec_fm_digests(m, op, a, n, hid, x->args[p + 1u], path, count, out);
    m->depth--;
    return ok;
  }
  if (strcmp(name, "fmAssoc") == 0) {
    if (p + 3u > x->argc) {
      *out = internal(m, "a Record proof fmAssoc with too few fields");
      return 0;
    }
    if (!enter(m)) {
      *out = NULL;
      return 0;
    }
    ok = rec_fm_digests(m, op, a, n, hid, x->args[p], path, count, out) &&
         rec_fm_digests(m, op, a, n, hid, x->args[p + 1u], path, count, out) &&
         rec_fm_digests(m, op, a, n, hid, x->args[p + 2u], path, count, out);
    m->depth--;
    return ok;
  }
  if (strcmp(name, "fmUnitL") == 0 || strcmp(name, "fmUnitR") == 0) {
    if (p + 1u > x->argc) {
      *out = internal(m, "a Record proof unit path with too few fields");
      return 0;
    }
    if (!enter(m)) {
      *out = NULL;
      return 0;
    }
    ok = rec_fm_digests(m, op, a, n, hid, x->args[p], path, count, out);
    m->depth--;
    return ok;
  }
  if (strcmp(name, "fmSquash") == 0) {
    *out = val_op(m, VAL_STUCK, op, 0, 0, a, n);
    return 0;
  }
  *out = internal(m, "a Record proof path constructor of another family");
  return 0;
}

static const Value *rec_digest_of(Machine *m, Op op, Op op_val, const Value *const *a, uint32_t n) {
  const Value *out;
  Op hid = OP_HASH_SHA256;
  MDigest d;
  uint64_t i;
  if (!rec_hid_arg(m, op, a, n, &hid, &out) || !bytes_arg(m, op, a, n, 1u, &out))
    return out;
  if (a[1]->args[0]->nat != MERKLE_DIGEST)
    return internal(m, "digestOf or rootOf on Bytes not of length 32");
  for (i = 0; i < MERKLE_DIGEST; i++)
    d.b[i] = (unsigned char)bytes_at(a[1], i);
  return rec_digest_make(m, op_val, hid, &d);
}

static const Value *rec_digest_bytes(Machine *m, Op op, Op op_val, const Value *const *a, uint32_t n) {
  const Value *out;
  Op hid = OP_HASH_SHA256;
  MDigest d;
  if (!rec_hid_arg(m, op, a, n, &hid, &out) || !rec_digest_arg(m, op, a, n, 1u, op_val, hid, &d, &out))
    return out;
  return bytes_make(m, d.b, MERKLE_DIGEST);
}

static const Value *rec_digest_eq(Machine *m, Op op, Op op_val, const Value *const *a, uint32_t n) {
  const Value *out;
  Op hid = OP_HASH_SHA256;
  MDigest x;
  MDigest y;
  if (!rec_hid_arg(m, op, a, n, &hid, &out) || !rec_digest_arg(m, op, a, n, 1u, op_val, hid, &x, &out) || !rec_digest_arg(m, op, a, n, 2u, op_val, hid, &y, &out))
    return out;
  return bool_val(m, mdigest_eq(&x, &y));
}

static const Value *rec_hash_leaf(Machine *m, const Value *const *a, uint32_t n) {
  unsigned char rl_buf[BYTES_MAX];
  const Value *out;
  Op hid = OP_HASH_SHA256;
  MHasher hasher;
  MDigest d;
  uint64_t len;
  uint64_t i;
  if (!rec_hid_arg(m, OP_HASH_LEAF, a, n, &hid, &out) || !bytes_arg(m, OP_HASH_LEAF, a, n, 2u, &out))
    return out;
  if (!rec_hasher(m, hid, &hasher))
    return NULL;
  len = a[2]->args[0]->nat;
  for (i = 0; i < len; i++)
    rl_buf[i] = (unsigned char)bytes_at(a[2], i);
  if (!merkle_leaf(&hasher, rl_buf, (size_t)len, &d))
    return internal(m, "hashLeaf input above MERKLE_LEAF_MAX");
  return rec_digest_make(m, OP_DIGEST_VAL, hid, &d);
}

static const Value *rec_hash_node(Machine *m, const Value *const *a, uint32_t n) {
  const Value *out;
  Op hid = OP_HASH_SHA256;
  MHasher hasher;
  MDigest l;
  MDigest r;
  MDigest d;
  if (!rec_hid_arg(m, OP_HASH_NODE, a, n, &hid, &out) || !rec_digest_arg(m, OP_HASH_NODE, a, n, 1u, OP_DIGEST_VAL, hid, &l, &out) || !rec_digest_arg(m, OP_HASH_NODE, a, n, 2u, OP_DIGEST_VAL, hid, &r, &out))
    return out;
  if (!rec_hasher(m, hid, &hasher))
    return NULL;
  merkle_node(&hasher, &l, &r, &d);
  return rec_digest_make(m, OP_DIGEST_VAL, hid, &d);
}

static const Value *rec_log_empty(Machine *m, const Value *const *a, uint32_t n) {
  const Value *out;
  Op hid = OP_HASH_SHA256;
  Mmr mmr;
  if (!rec_hid_arg(m, OP_LOG_EMPTY, a, n, &hid, &out))
    return out;
  mmr_empty(&mmr);
  return rec_log_make(m, hid, &mmr);
}

static const Value *rec_log_size(Machine *m, const Value *const *a, uint32_t n) {
  const Value *out;
  Op hid = OP_HASH_SHA256;
  Mmr mmr;
  if (!rec_hid_arg(m, OP_LOG_SIZE, a, n, &hid, &out) || !rec_log_arg(m, OP_LOG_SIZE, a, n, 1u, hid, &mmr, &out))
    return out;
  return val_nat(m, mmr.size);
}

static const Value *rec_log_append(Machine *m, const Value *const *a, uint32_t n) {
  unsigned char ra_buf[BYTES_MAX];
  const Value *out;
  Op hid = OP_HASH_SHA256;
  MHasher hasher;
  Mmr mmr;
  MDigest leaf;
  uint64_t len;
  uint64_t i;
  if (!rec_hid_arg(m, OP_LOG_APPEND, a, n, &hid, &out) || !rec_log_arg(m, OP_LOG_APPEND, a, n, 2u, hid, &mmr, &out) || !bytes_arg(m, OP_LOG_APPEND, a, n, 3u, &out) || !fits_arg(m, OP_LOG_APPEND, a, n, 4u, &out))
    return out;
  if (!rec_hasher(m, hid, &hasher))
    return NULL;
  len = a[3]->args[0]->nat;
  for (i = 0; i < len; i++)
    ra_buf[i] = (unsigned char)bytes_at(a[3], i);
  if (!merkle_leaf(&hasher, ra_buf, (size_t)len, &leaf))
    return internal(m, "logAppend leaf above MERKLE_LEAF_MAX");
  if (!mmr_append(&hasher, &mmr, &leaf))
    return internal(m, "logAppend with evidence that does not hold");
  return rec_log_make(m, hid, &mmr);
}

static const Value *rec_log_root(Machine *m, const Value *const *a, uint32_t n) {
  const Value *out;
  Op hid = OP_HASH_SHA256;
  MHasher hasher;
  Mmr mmr;
  MDigest r;
  if (!rec_hid_arg(m, OP_LOG_ROOT, a, n, &hid, &out) || !rec_log_arg(m, OP_LOG_ROOT, a, n, 1u, hid, &mmr, &out))
    return out;
  if (!rec_hasher(m, hid, &hasher))
    return NULL;
  mmr_root(&hasher, &mmr, &r);
  return rec_digest_make(m, OP_ROOT_VAL, hid, &r);
}

static const Value *rec_verify_inclusion(Machine *m, const Value *const *a, uint32_t n) {
  unsigned char vi_buf[BYTES_MAX];
  MDigest siblings[66];
  const Value *out;
  Op hid = OP_HASH_SHA256;
  MHasher hasher;
  MDigest root_d;
  MDigest leaf_d;
  const Value *proof;
  uint64_t idx;
  uint64_t sz;
  uint64_t len;
  uint64_t i;
  size_t scount = 0;
  if (!rec_hid_arg(m, OP_VERIFY_INCLUSION, a, n, &hid, &out) || !rec_digest_arg(m, OP_VERIFY_INCLUSION, a, n, 1u, OP_ROOT_VAL, hid, &root_d, &out))
    return out;
  if (blocked(m, a[2], OP_VERIFY_INCLUSION, 0, 0, a, n, &out))
    return out;
  proof = a[2];
  if (!val_is(proof, OP_INCLUSION_VAL) || proof->argc != 4u)
    return internal(m, "verifyInclusion on a value that is not mkInclusion");
  if (blocked(m, proof->args[0], OP_VERIFY_INCLUSION, 0, 0, a, n, &out))
    return out;
  if (!rec_hash_id_ok(proof->args[0]) || proof->args[0]->op != hid)
    return internal(m, "verifyInclusion on a proof with a mismatched HashId");
  if (blocked(m, proof->args[1], OP_VERIFY_INCLUSION, 0, 0, a, n, &out) || blocked(m, proof->args[2], OP_VERIFY_INCLUSION, 0, 0, a, n, &out))
    return out;
  if (proof->args[1]->kind != VAL_NAT || proof->args[2]->kind != VAL_NAT)
    return internal(m, "verifyInclusion on a proof with non-numeric index or size");
  idx = proof->args[1]->nat;
  sz = proof->args[2]->nat;
  if (!bytes_arg(m, OP_VERIFY_INCLUSION, a, n, 4u, &out))
    return out;
  if (!rec_fm_digests(m, OP_VERIFY_INCLUSION, a, n, hid, proof->args[3], siblings, &scount, &out))
    return out;
  if (!rec_hasher(m, hid, &hasher))
    return NULL;
  len = a[4]->args[0]->nat;
  for (i = 0; i < len; i++)
    vi_buf[i] = (unsigned char)bytes_at(a[4], i);
  if (!merkle_leaf(&hasher, vi_buf, (size_t)len, &leaf_d))
    return internal(m, "verifyInclusion leaf above MERKLE_LEAF_MAX");
  if (scount > 65u)
    return bool_val(m, 0);
  return bool_val(m, mmr_verify_inclusion(&hasher, idx, sz, &leaf_d, siblings, scount, &root_d));
}

static const Value *rec_verify_consistency(Machine *m, const Value *const *a, uint32_t n) {
  MDigest siblings[66];
  const Value *out;
  Op hid = OP_HASH_SHA256;
  MHasher hasher;
  MDigest r1_d;
  MDigest r2_d;
  const Value *proof;
  uint64_t old_sz;
  uint64_t new_sz;
  size_t scount = 0;
  if (!rec_hid_arg(m, OP_VERIFY_CONSISTENCY, a, n, &hid, &out) || !rec_digest_arg(m, OP_VERIFY_CONSISTENCY, a, n, 1u, OP_ROOT_VAL, hid, &r1_d, &out) || !rec_digest_arg(m, OP_VERIFY_CONSISTENCY, a, n, 2u, OP_ROOT_VAL, hid, &r2_d, &out))
    return out;
  if (blocked(m, a[3], OP_VERIFY_CONSISTENCY, 0, 0, a, n, &out))
    return out;
  proof = a[3];
  if (!val_is(proof, OP_CONSISTENCY_VAL) || proof->argc != 4u)
    return internal(m, "verifyConsistency on a value that is not mkConsistency");
  if (blocked(m, proof->args[0], OP_VERIFY_CONSISTENCY, 0, 0, a, n, &out))
    return out;
  if (!rec_hash_id_ok(proof->args[0]) || proof->args[0]->op != hid)
    return internal(m, "verifyConsistency on a proof with a mismatched HashId");
  if (blocked(m, proof->args[1], OP_VERIFY_CONSISTENCY, 0, 0, a, n, &out) || blocked(m, proof->args[2], OP_VERIFY_CONSISTENCY, 0, 0, a, n, &out))
    return out;
  if (proof->args[1]->kind != VAL_NAT || proof->args[2]->kind != VAL_NAT)
    return internal(m, "verifyConsistency on a proof with non-numeric sizes");
  old_sz = proof->args[1]->nat;
  new_sz = proof->args[2]->nat;
  if (!rec_fm_digests(m, OP_VERIFY_CONSISTENCY, a, n, hid, proof->args[3], siblings, &scount, &out))
    return out;
  if (!rec_hasher(m, hid, &hasher))
    return NULL;
  if (scount > 65u)
    return bool_val(m, 0);
  return bool_val(m, mmr_verify_consistency(&hasher, old_sz, new_sz, &r1_d, &r2_d, siblings, scount));
}

/* Slice S4 U4: ZK check and eval (statement-bound Poseidon2 witness-hiding). */
#define ZK_QUOTE_BASE 0x38000000u

static int zk_proof_ok(const Value *v) {
  uint32_t i;
  if (!val_is(v, OP_PROOF_VAL) || v->argc != 4u)
    return 0;
  for (i = 0; i < 4u; i++) {
    if (v->args[i]->kind != VAL_NAT)
      return 0;
  }
  return 1;
}

static int zk_proof_same(const Value *x, const Value *y) {
  uint32_t i;
  int same = 1;
  for (i = 0; same && i < 4u; i++)
    same = x->args[i]->nat == y->args[i]->nat;
  return same;
}

static const Value *zk_proof_make(Machine *m, const MDigest *d) {
  const Value *zp_args[4];
  uint64_t w[4];
  uint32_t i;
  rec_pack_words(d, w);
  for (i = 0; i < 4u; i++)
    zp_args[i] = val_nat(m, w[i]);
  return val_op(m, VAL_OP, OP_PROOF_VAL, 0, 0, zp_args, 4);
}

static int zk_proof_arg(Machine *m, Op op, const Value *const *a, uint32_t n, uint32_t idx, MDigest *d, const Value **out) {
  if (blocked(m, a[idx], op, 0, 0, a, n, out))
    return 0;
  if (!zk_proof_ok(a[idx])) {
    *out = internal(m, "a ZK operation on a value that is not a canonical Proof");
    return 0;
  }
  rec_unpack_words(a[idx]->args, d);
  return 1;
}

static const Core *zk_quote_canon(Machine *m, uint32_t base, const Value *v, int reject_sys, int *open);

/* Gives 1 on success, 0 when an argument is open, non-canonical (OP_SYSTEM)
   or fails tree encoding, and -1 on a fatal evaluator error. */
static int zk_digest(Machine *m, const Value *p_ty, const Value *w_ty, const Value *rel, const Value *pub, MDigest *out) {
  static const unsigned char zk_tag[] = "notary.zk.proof.v1";
  const Value *parts[4];
  const Core *cores[4];
  uint32_t base = ZK_QUOTE_BASE + (m->depth + 1u) * 2048u;
  TreeBuf buf;
  TreeRefs refs;
  MHasher hasher;
  uint32_t i;
  parts[0] = p_ty;
  parts[1] = w_ty;
  parts[2] = rel;
  parts[3] = pub;
  for (i = 0; i < 4u; i++) {
    int open = 0;
    cores[i] = zk_quote_canon(m, base, parts[i], 1, &open);
    if (open)
      return 0;
    if (cores[i] == NULL)
      return -1;
  }
  tree_buf_init(&buf);
  buf.bytes = malloc(256u);
  if (buf.bytes == NULL) {
    (void)oom(m);
    return -1;
  }
  buf.cap = 256u;
  memcpy(buf.bytes, zk_tag, sizeof zk_tag);
  buf.len = sizeof zk_tag;
  refs.m = m;
  refs.hashes = NULL;
  refs.known = NULL;
  refs.used = NULL;
  for (i = 0; i < 4u; i++)
    tree_encode(&buf, &refs, cores[i]);
  if (buf.failed) {
    tree_buf_free(&buf);
    return 0;
  }
  if (!rec_hasher(m, OP_HASH_POSEIDON2, &hasher)) {
    tree_buf_free(&buf);
    return -1;
  }
  p2_hash(out->b, hasher.p2, buf.bytes, buf.len);
  tree_buf_free(&buf);
  return 1;
}

static const Value *zk_wrap_get(Machine *m, Op op, Op op_val, const Value *const *a, uint32_t n) {
  const Value *out;
  if (blocked(m, a[1], op, 0, 0, a, n, &out))
    return out;
  if (!val_is(a[1], op_val) || a[1]->argc != 2u)
    return internal(m, "stmtPub or witnessVal on a non-wrapper value");
  return a[1]->args[1];
}

static const Value *zk_proof_bytes(Machine *m, const Value *const *a, uint32_t n) {
  const Value *out;
  MDigest d;
  if (!zk_proof_arg(m, OP_PROOF_BYTES, a, n, 0u, &d, &out))
    return out;
  return bytes_make(m, d.b, MERKLE_DIGEST);
}

static const Value *zk_proof_from_bytes(Machine *m, const Value *const *a, uint32_t n) {
  const Value *out;
  MDigest d;
  uint64_t i;
  if (!bytes_arg(m, OP_PROOF_FROM_BYTES, a, n, 0u, &out))
    return out;
  if (a[0]->args[0]->nat != MERKLE_DIGEST)
    return internal(m, "proofFromBytes on Bytes not of length 32");
  for (i = 0; i < MERKLE_DIGEST; i++)
    d.b[i] = (unsigned char)bytes_at(a[0], i);
  return zk_proof_make(m, &d);
}

static const Value *zk_proof_eq(Machine *m, const Value *const *a, uint32_t n) {
  const Value *out;
  MDigest x;
  MDigest y;
  if (!zk_proof_arg(m, OP_PROOF_EQ, a, n, 0u, &x, &out) || !zk_proof_arg(m, OP_PROOF_EQ, a, n, 1u, &y, &out))
    return out;
  return bool_val(m, mdigest_eq(&x, &y));
}

static const Value *zk_prove(Machine *m, const Value *const *a, uint32_t n) {
  const Value *out;
  MDigest d;
  uint32_t base = ZK_QUOTE_BASE + (m->depth + 1u) * 2048u;
  int open = 0;
  int rc;
  if (blocked(m, a[3], OP_ZK_PROVE, 0, 0, a, n, &out))
    return out;
  if (!val_is(a[3], OP_STMT_VAL) || a[3]->argc != 2u)
    return internal(m, "zkProve on a value that is not mkStmt");
  if (blocked(m, a[4], OP_ZK_PROVE, 0, 0, a, n, &out))
    return out;
  if (!val_is(a[4], OP_WITNESS_VAL) || a[4]->argc != 2u)
    return internal(m, "zkProve on a value that is not mkWitness");
  if (zk_quote_canon(m, base, a[4]->args[1], 0, &open) == NULL)
    return open ? val_op(m, VAL_STUCK, OP_ZK_PROVE, 0, 0, a, n) : NULL;
  if (zk_quote_canon(m, base, a[5], 0, &open) == NULL)
    return open ? val_op(m, VAL_STUCK, OP_ZK_PROVE, 0, 0, a, n) : NULL;
  rc = zk_digest(m, a[0], a[1], a[2], a[3]->args[1], &d);
  if (rc < 0)
    return NULL;
  if (rc == 0)
    return val_op(m, VAL_STUCK, OP_ZK_PROVE, 0, 0, a, n);
  return zk_proof_make(m, &d);
}

static const Value *zk_verify(Machine *m, const Value *const *a, uint32_t n) {
  const Value *out;
  MDigest want;
  MDigest got;
  int rc;
  if (blocked(m, a[3], OP_ZK_VERIFY, 0, 0, a, n, &out))
    return out;
  if (!val_is(a[3], OP_STMT_VAL) || a[3]->argc != 2u)
    return internal(m, "zkVerify on a value that is not mkStmt");
  if (!zk_proof_arg(m, OP_ZK_VERIFY, a, n, 4u, &got, &out))
    return out;
  rc = zk_digest(m, a[0], a[1], a[2], a[3]->args[1], &want);
  if (rc < 0)
    return NULL;
  if (rc == 0)
    return val_op(m, VAL_STUCK, OP_ZK_VERIFY, 0, 0, a, n);
  return bool_val(m, mdigest_eq(&want, &got));
}

/* S7 U2: FHE reducers (total, key-tagged bit ciphertexts). */
static int fhe_key_arg(Machine *m, Op op, Op key_op, const Value *const *a, uint32_t n, uint32_t idx, uint64_t *id, const Value **out) {
  if (blocked(m, a[idx], op, 0, 0, a, n, out))
    return 0;
  if (!val_is(a[idx], key_op) || a[idx]->argc != 1u || a[idx]->args[0]->kind != VAL_NAT) {
    *out = internal(m, "an FHE operation on a value that is not a canonical key");
    return 0;
  }
  *id = a[idx]->args[0]->nat;
  return 1;
}

static int fhe_ct_arg(Machine *m, Op op, const Value *const *a, uint32_t n, uint32_t idx, uint64_t *id, uint64_t *bit, const Value **out) {
  if (blocked(m, a[idx], op, 0, 0, a, n, out))
    return 0;
  if (!val_is(a[idx], OP_CT_VAL) || a[idx]->argc != 2u ||
      a[idx]->args[0]->kind != VAL_NAT || a[idx]->args[1]->kind != VAL_NAT ||
      a[idx]->args[1]->nat > 1u) {
    *out = internal(m, "an FHE operation on a value that is not a canonical ciphertext");
    return 0;
  }
  *id = a[idx]->args[0]->nat;
  *bit = a[idx]->args[1]->nat;
  return 1;
}

static uint64_t fhe_view(uint64_t k, uint64_t ct_id, uint64_t ct_bit) {
  return ct_id == k ? ct_bit : ((k ^ ct_id) & 1u);
}

static const Value *fhe_ct_make(Machine *m, uint64_t id, uint64_t bit) {
  return make(m, VAL_OP, OP_CT_VAL, 0, 2, val_nat(m, id), val_nat(m, bit & 1u), NULL);
}

static const Value *fhe_sk(Machine *m, const Value *const *a, uint32_t n) {
  const Value *out;
  uint64_t id = 0;
  if (!word_arg(m, OP_FHE_SK, a, n, 0u, &id, &out))
    return out;
  return make(m, VAL_OP, OP_SK_VAL, 0, 1, val_nat(m, id), NULL, NULL);
}

static const Value *fhe_pk(Machine *m, const Value *const *a, uint32_t n) {
  const Value *out;
  uint64_t id = 0;
  if (!fhe_key_arg(m, OP_FHE_PK, OP_SK_VAL, a, n, 0u, &id, &out))
    return out;
  return make(m, VAL_OP, OP_PK_VAL, 0, 1, val_nat(m, id), NULL, NULL);
}

static const Value *fhe_bk(Machine *m, const Value *const *a, uint32_t n) {
  const Value *out;
  uint64_t id = 0;
  if (!fhe_key_arg(m, OP_FHE_BK, OP_SK_VAL, a, n, 0u, &id, &out))
    return out;
  return make(m, VAL_OP, OP_BK_VAL, 0, 1, val_nat(m, id), NULL, NULL);
}

static const Value *fhe_encrypt(Machine *m, const Value *const *a, uint32_t n) {
  const Value *out;
  uint64_t id = 0;
  int b = 0;
  if (!fhe_key_arg(m, OP_FHE_ENCRYPT, OP_PK_VAL, a, n, 0u, &id, &out) ||
      !bool_arg(m, OP_FHE_ENCRYPT, a, n, 1u, &b, &out))
    return out;
  return fhe_ct_make(m, id, b ? 1u : 0u);
}

static const Value *fhe_decrypt(Machine *m, const Value *const *a, uint32_t n) {
  const Value *out;
  uint64_t kid = 0;
  uint64_t cid = 0;
  uint64_t bit = 0;
  if (!fhe_key_arg(m, OP_FHE_DECRYPT, OP_SK_VAL, a, n, 0u, &kid, &out) ||
      !fhe_ct_arg(m, OP_FHE_DECRYPT, a, n, 1u, &cid, &bit, &out))
    return out;
  return bool_val(m, fhe_view(kid, cid, bit) != 0u);
}

static const Value *fhe_not(Machine *m, const Value *const *a, uint32_t n) {
  const Value *out;
  uint64_t cid = 0;
  uint64_t bit = 0;
  if (!fhe_ct_arg(m, OP_FHE_NOT, a, n, 0u, &cid, &bit, &out))
    return out;
  return fhe_ct_make(m, cid, 1u - bit);
}

static const Value *fhe_bin(Machine *m, Op op, const Value *const *a, uint32_t n) {
  const Value *out;
  uint64_t kid = 0;
  uint64_t aid = 0;
  uint64_t abit = 0;
  uint64_t bid = 0;
  uint64_t bbit = 0;
  uint64_t va;
  uint64_t vb;
  uint64_t r;
  if (!fhe_key_arg(m, op, OP_BK_VAL, a, n, 0u, &kid, &out) ||
      !fhe_ct_arg(m, op, a, n, 1u, &aid, &abit, &out) ||
      !fhe_ct_arg(m, op, a, n, 2u, &bid, &bbit, &out))
    return out;
  va = fhe_view(kid, aid, abit);
  vb = fhe_view(kid, bid, bbit);
  r = op == OP_FHE_AND ? (va & vb) : op == OP_FHE_OR ? (va | vb) : (va ^ vb);
  return fhe_ct_make(m, kid, r);
}

static const Value *fhe_mux(Machine *m, const Value *const *a, uint32_t n) {
  const Value *out;
  uint64_t kid = 0;
  uint64_t sid = 0;
  uint64_t sbit = 0;
  uint64_t aid = 0;
  uint64_t abit = 0;
  uint64_t bid = 0;
  uint64_t bbit = 0;
  uint64_t vs;
  uint64_t va;
  uint64_t vb;
  if (!fhe_key_arg(m, OP_FHE_MUX, OP_BK_VAL, a, n, 0u, &kid, &out) ||
      !fhe_ct_arg(m, OP_FHE_MUX, a, n, 1u, &sid, &sbit, &out) ||
      !fhe_ct_arg(m, OP_FHE_MUX, a, n, 2u, &aid, &abit, &out) ||
      !fhe_ct_arg(m, OP_FHE_MUX, a, n, 3u, &bid, &bbit, &out))
    return out;
  vs = fhe_view(kid, sid, sbit);
  va = fhe_view(kid, aid, abit);
  vb = fhe_view(kid, bid, bbit);
  return fhe_ct_make(m, kid, vs ? va : vb);
}

/* S7 U2: MPC reducers (additive secret sharing with SPDZ-style MAC). */
typedef struct {
  Fe fr;
  uint64_t fg;
} MpcFe;

typedef struct {
  uint64_t bad;
  MpcFe x[MPC_MAX_PARTIES];
  MpcFe mac[MPC_MAX_PARTIES];
} MpcShareData;

static MpcFe mpc_fe_zero(void) {
  MpcFe z;
  fr_from_u64(&z.fr, 0u);
  z.fg = 0u;
  return z;
}

static MpcFe mpc_fe_from_u64(Op pid, uint64_t x) {
  MpcFe r = mpc_fe_zero();
  if (pid == OP_FIELD_BN254)
    fr_from_u64(&r.fr, x);
  else
    r.fg = fg_from_u64(x);
  return r;
}

static MpcFe mpc_fe_add(Op pid, MpcFe a, MpcFe b) {
  MpcFe r = mpc_fe_zero();
  if (pid == OP_FIELD_BN254)
    fr_add(&r.fr, &a.fr, &b.fr);
  else
    r.fg = fg_add(a.fg, b.fg);
  return r;
}

static MpcFe mpc_fe_sub(Op pid, MpcFe a, MpcFe b) {
  MpcFe r = mpc_fe_zero();
  if (pid == OP_FIELD_BN254)
    fr_sub(&r.fr, &a.fr, &b.fr);
  else
    r.fg = fg_sub(a.fg, b.fg);
  return r;
}

static MpcFe mpc_fe_mul(Op pid, MpcFe a, MpcFe b) {
  MpcFe r = mpc_fe_zero();
  if (pid == OP_FIELD_BN254)
    fr_mul(&r.fr, &a.fr, &b.fr);
  else
    r.fg = fg_mul(a.fg, b.fg);
  return r;
}

static int mpc_fe_eq(Op pid, MpcFe a, MpcFe b) {
  return pid == OP_FIELD_BN254 ? fr_eq(&a.fr, &b.fr) : fg_eq(a.fg, b.fg);
}

static int mpc_fe_is_zero(Op pid, MpcFe a) {
  return pid == OP_FIELD_BN254 ? fr_is_zero(&a.fr) : fg_is_zero(a.fg);
}

static const Value *mpc_fe_to_val(Machine *m, Op pid, MpcFe x) {
  uint64_t w[4] = {0u, 0u, 0u, 0u};
  if (pid == OP_FIELD_BN254)
    fr_to_u64x4(w, &x.fr);
  else
    w[0] = x.fg;
  return f_make(m, pid, w);
}

static int mpc_fe_from_val(const Value *v, Op pid, MpcFe *out) {
  *out = mpc_fe_zero();
  if (!f_val_ok(v) || v->args[0]->op != pid)
    return 0;
  if (pid == OP_FIELD_BN254) {
    uint64_t w[4];
    uint32_t i;
    for (i = 0; i < 4u; i++)
      w[i] = v->args[1u + i]->nat;
    return fr_from_u64x4(&out->fr, w);
  }
  out->fg = v->args[1]->nat;
  return 1;
}

static uint64_t mpc_mix(uint64_t s, uint64_t i) {
  uint64_t z = s + (i + 1u) * 0x9e3779b97f4a7c15ULL;
  z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ULL;
  z = (z ^ (z >> 27)) * 0x94d049bb133111ebULL;
  return z ^ (z >> 31);
}

static MpcFe mpc_el(Op pid, uint64_t s, uint64_t i) {
  return mpc_fe_from_u64(pid, mpc_mix(s, i));
}

static int mpc_parties_arg(Machine *m, Op op, const Value *const *a, uint32_t n, uint32_t idx, uint32_t *parties, const Value **out) {
  uint64_t k = 0;
  if (!word_arg(m, op, a, n, idx, &k, out))
    return 0;
  if (k < 2u || k > MPC_MAX_PARTIES) {
    *out = internal(m, "an MPC operation with an invalid party count");
    return 0;
  }
  *parties = (uint32_t)k;
  return 1;
}

static int mpc_key_ok(const Value *v) {
  Op pid;
  uint32_t parties;
  uint32_t i;
  if (!val_is(v, OP_MAC_KEY_VAL) || v->argc < 4u || v->argc > 2u + MPC_MAX_PARTIES)
    return 0;
  if (!val_is(v->args[0], OP_FIELD_BN254) && !val_is(v->args[0], OP_FIELD_GOLDILOCKS))
    return 0;
  pid = v->args[0]->op;
  if (v->args[1]->kind != VAL_NAT || v->args[1]->nat < 2u || v->args[1]->nat > MPC_MAX_PARTIES)
    return 0;
  parties = (uint32_t)v->args[1]->nat;
  if (v->argc != 2u + parties)
    return 0;
  for (i = 0; i < parties; i++) {
    if (!f_val_ok(v->args[2u + i]) || v->args[2u + i]->args[0]->op != pid)
      return 0;
  }
  return 1;
}

static int mpc_share_ok(const Value *v) {
  Op pid;
  uint32_t parties;
  uint32_t i;
  if (!val_is(v, OP_SHARE_VAL) || v->argc < 7u)
    return 0;
  if (!val_is(v->args[0], OP_FIELD_BN254) && !val_is(v->args[0], OP_FIELD_GOLDILOCKS))
    return 0;
  pid = v->args[0]->op;
  if (v->args[1]->kind != VAL_NAT || v->args[1]->nat < 2u || v->args[1]->nat > MPC_MAX_PARTIES)
    return 0;
  parties = (uint32_t)v->args[1]->nat;
  if (v->argc != 3u + 2u * parties)
    return 0;
  if (v->args[2]->kind != VAL_NAT || v->args[2]->nat > 1u)
    return 0;
  for (i = 0; i < 2u * parties; i++) {
    if (!f_val_ok(v->args[3u + i]) || v->args[3u + i]->args[0]->op != pid)
      return 0;
  }
  return 1;
}

static int mpc_key_arg(Machine *m, Op op, const Value *const *a, uint32_t n, uint32_t idx, Op pid, uint32_t parties, MpcFe alphas[MPC_MAX_PARTIES], MpcFe *alpha_sum, const Value **out) {
  uint32_t i;
  MpcFe sum = mpc_fe_zero();
  if (blocked(m, a[idx], op, 0, 0, a, n, out))
    return 0;
  if (!mpc_key_ok(a[idx]) || a[idx]->args[0]->op != pid || a[idx]->args[1]->nat != parties) {
    *out = internal(m, "an MPC operation on a value that is not a canonical MAC key");
    return 0;
  }
  for (i = 0; i < parties; i++) {
    if (!mpc_fe_from_val(a[idx]->args[2u + i], pid, &alphas[i])) {
      *out = internal(m, "an MPC MAC key with a non-canonical element");
      return 0;
    }
    sum = mpc_fe_add(pid, sum, alphas[i]);
  }
  if (alpha_sum != NULL)
    *alpha_sum = sum;
  return 1;
}

static int mpc_read_share(const Value *v, Op pid, uint32_t parties, MpcShareData *sd) {
  uint32_t i;
  if (!mpc_share_ok(v) || v->args[0]->op != pid || v->args[1]->nat != parties)
    return 0;
  sd->bad = v->args[2]->nat;
  for (i = 0; i < parties; i++) {
    if (!mpc_fe_from_val(v->args[3u + i], pid, &sd->x[i]) ||
        !mpc_fe_from_val(v->args[3u + parties + i], pid, &sd->mac[i]))
      return 0;
  }
  return 1;
}

static int mpc_share_arg(Machine *m, Op op, const Value *const *a, uint32_t n, uint32_t idx, Op pid, uint32_t parties, MpcShareData *sd, const Value **out) {
  if (blocked(m, a[idx], op, 0, 0, a, n, out))
    return 0;
  if (!mpc_read_share(a[idx], pid, parties, sd)) {
    *out = internal(m, "an MPC operation on a value that is not a canonical share");
    return 0;
  }
  return 1;
}

static int mpc_triple_arg(Machine *m, Op op, const Value *const *a, uint32_t n, uint32_t idx, Op pid, uint32_t parties, MpcShareData *ta, MpcShareData *tb, MpcShareData *tc, const Value **out) {
  if (blocked(m, a[idx], op, 0, 0, a, n, out))
    return 0;
  if (!val_is(a[idx], OP_TRIPLE_VAL) || a[idx]->argc != 3u ||
      !mpc_read_share(a[idx]->args[0], pid, parties, ta) ||
      !mpc_read_share(a[idx]->args[1], pid, parties, tb) ||
      !mpc_read_share(a[idx]->args[2], pid, parties, tc)) {
    *out = internal(m, "an MPC operation on a value that is not a canonical triple");
    return 0;
  }
  return 1;
}

static const Value *mpc_share_make(Machine *m, Op pid, uint32_t parties, uint64_t bad, const MpcFe xs[MPC_MAX_PARTIES], const MpcFe ms[MPC_MAX_PARTIES]) {
  const Value *args[3u + 2u * MPC_MAX_PARTIES];
  uint32_t i;
  args[0] = constant(m, pid);
  args[1] = val_nat(m, parties);
  args[2] = val_nat(m, bad ? 1u : 0u);
  for (i = 0; i < parties; i++) {
    args[3u + i] = mpc_fe_to_val(m, pid, xs[i]);
    args[3u + parties + i] = mpc_fe_to_val(m, pid, ms[i]);
  }
  return val_op(m, VAL_OP, OP_SHARE_VAL, 0, 0, args, 3u + 2u * parties);
}

static const Value *mpc_deal_share(Machine *m, Op pid, uint32_t parties, MpcFe alpha, uint64_t seed, MpcFe x) {
  MpcFe xs[MPC_MAX_PARTIES];
  MpcFe ms[MPC_MAX_PARTIES];
  MpcFe sx = mpc_fe_zero();
  MpcFe sm = mpc_fe_zero();
  uint32_t i;
  for (i = 0; i + 1u < parties; i++) {
    xs[i] = mpc_el(pid, seed, (uint64_t)i);
    ms[i] = mpc_el(pid, seed, (uint64_t)parties + (uint64_t)i);
    sx = mpc_fe_add(pid, sx, xs[i]);
    sm = mpc_fe_add(pid, sm, ms[i]);
  }
  xs[parties - 1u] = mpc_fe_sub(pid, x, sx);
  ms[parties - 1u] = mpc_fe_sub(pid, mpc_fe_mul(pid, alpha, x), sm);
  return mpc_share_make(m, pid, parties, 0u, xs, ms);
}

static const Value *mpc_mac_key(Machine *m, const Value *const *a, uint32_t n) {
  const Value *out;
  const Value *args[2u + MPC_MAX_PARTIES];
  Op pid = OP_FIELD_BN254;
  uint32_t parties = 0;
  uint64_t seed = 0;
  uint32_t i;
  if (!f_pid_arg(m, OP_MPC_MAC_KEY, a, n, &pid, &out) ||
      !mpc_parties_arg(m, OP_MPC_MAC_KEY, a, n, 1u, &parties, &out) ||
      !word_arg(m, OP_MPC_MAC_KEY, a, n, 2u, &seed, &out))
    return out;
  args[0] = constant(m, pid);
  args[1] = val_nat(m, parties);
  for (i = 0; i < parties; i++)
    args[2u + i] = mpc_fe_to_val(m, pid, mpc_el(pid, seed, (uint64_t)i));
  return val_op(m, VAL_OP, OP_MAC_KEY_VAL, 0, 0, args, 2u + parties);
}

static const Value *mpc_triple(Machine *m, const Value *const *a, uint32_t n) {
  const Value *out;
  Op pid = OP_FIELD_BN254;
  uint32_t parties = 0;
  MpcFe alphas[MPC_MAX_PARTIES];
  MpcFe alpha = mpc_fe_zero();
  uint64_t seed = 0;
  MpcFe va;
  MpcFe vb;
  MpcFe vc;
  const Value *sa;
  const Value *sb;
  const Value *sc;
  if (!f_pid_arg(m, OP_MPC_TRIPLE, a, n, &pid, &out) ||
      !mpc_parties_arg(m, OP_MPC_TRIPLE, a, n, 1u, &parties, &out) ||
      !mpc_key_arg(m, OP_MPC_TRIPLE, a, n, 2u, pid, parties, alphas, &alpha, &out) ||
      !word_arg(m, OP_MPC_TRIPLE, a, n, 3u, &seed, &out))
    return out;
  va = mpc_el(pid, seed, 0u);
  vb = mpc_el(pid, seed, 1u);
  vc = mpc_fe_mul(pid, va, vb);
  sa = mpc_deal_share(m, pid, parties, alpha, mpc_mix(seed, 2u), va);
  sb = mpc_deal_share(m, pid, parties, alpha, mpc_mix(seed, 3u), vb);
  sc = mpc_deal_share(m, pid, parties, alpha, mpc_mix(seed, 4u), vc);
  return make(m, VAL_OP, OP_TRIPLE_VAL, 0, 3, sa, sb, sc);
}

static const Value *mpc_share(Machine *m, const Value *const *a, uint32_t n) {
  const Value *out;
  Op pid = OP_FIELD_BN254;
  uint32_t parties = 0;
  MpcFe alphas[MPC_MAX_PARTIES];
  MpcFe alpha = mpc_fe_zero();
  uint64_t seed = 0;
  MpcFe x = mpc_fe_zero();
  if (!f_pid_arg(m, OP_MPC_SHARE, a, n, &pid, &out) ||
      !mpc_parties_arg(m, OP_MPC_SHARE, a, n, 1u, &parties, &out) ||
      !mpc_key_arg(m, OP_MPC_SHARE, a, n, 2u, pid, parties, alphas, &alpha, &out) ||
      !word_arg(m, OP_MPC_SHARE, a, n, 3u, &seed, &out) ||
      !f_elem_arg(m, OP_MPC_SHARE, a, n, 4u, pid, &x.fr, &x.fg, &out))
    return out;
  return mpc_deal_share(m, pid, parties, alpha, seed, x);
}

static const Value *mpc_bin(Machine *m, Op op, const Value *const *a, uint32_t n) {
  const Value *out;
  Op pid = OP_FIELD_BN254;
  uint32_t parties = 0;
  MpcShareData sa;
  MpcShareData sb;
  MpcFe xs[MPC_MAX_PARTIES];
  MpcFe ms[MPC_MAX_PARTIES];
  uint32_t i;
  if (!f_pid_arg(m, op, a, n, &pid, &out) ||
      !mpc_parties_arg(m, op, a, n, 1u, &parties, &out) ||
      !mpc_share_arg(m, op, a, n, 2u, pid, parties, &sa, &out) ||
      !mpc_share_arg(m, op, a, n, 3u, pid, parties, &sb, &out))
    return out;
  for (i = 0; i < parties; i++) {
    if (op == OP_MPC_ADD) {
      xs[i] = mpc_fe_add(pid, sa.x[i], sb.x[i]);
      ms[i] = mpc_fe_add(pid, sa.mac[i], sb.mac[i]);
    } else {
      xs[i] = mpc_fe_sub(pid, sa.x[i], sb.x[i]);
      ms[i] = mpc_fe_sub(pid, sa.mac[i], sb.mac[i]);
    }
  }
  return mpc_share_make(m, pid, parties, sa.bad | sb.bad, xs, ms);
}

static const Value *mpc_scale(Machine *m, const Value *const *a, uint32_t n) {
  const Value *out;
  Op pid = OP_FIELD_BN254;
  uint32_t parties = 0;
  MpcFe k = mpc_fe_zero();
  MpcShareData sa;
  MpcFe xs[MPC_MAX_PARTIES];
  MpcFe ms[MPC_MAX_PARTIES];
  uint32_t i;
  if (!f_pid_arg(m, OP_MPC_SCALE, a, n, &pid, &out) ||
      !mpc_parties_arg(m, OP_MPC_SCALE, a, n, 1u, &parties, &out) ||
      !f_elem_arg(m, OP_MPC_SCALE, a, n, 2u, pid, &k.fr, &k.fg, &out) ||
      !mpc_share_arg(m, OP_MPC_SCALE, a, n, 3u, pid, parties, &sa, &out))
    return out;
  for (i = 0; i < parties; i++) {
    xs[i] = mpc_fe_mul(pid, k, sa.x[i]);
    ms[i] = mpc_fe_mul(pid, k, sa.mac[i]);
  }
  return mpc_share_make(m, pid, parties, sa.bad, xs, ms);
}

static const Value *mpc_mul(Machine *m, const Value *const *a, uint32_t n) {
  const Value *out;
  Op pid = OP_FIELD_BN254;
  uint32_t parties = 0;
  MpcFe alphas[MPC_MAX_PARTIES];
  MpcFe alpha = mpc_fe_zero();
  MpcShareData ta;
  MpcShareData tb;
  MpcShareData tc;
  MpcShareData sx;
  MpcShareData sy;
  MpcFe d = mpc_fe_zero();
  MpcFe e = mpc_fe_zero();
  MpcFe md = mpc_fe_zero();
  MpcFe me = mpc_fe_zero();
  MpcFe de;
  MpcFe rd;
  MpcFe re;
  MpcFe zs[MPC_MAX_PARTIES];
  MpcFe mzs[MPC_MAX_PARTIES];
  uint64_t bad;
  uint32_t i;
  if (!f_pid_arg(m, OP_MPC_MUL, a, n, &pid, &out) ||
      !mpc_parties_arg(m, OP_MPC_MUL, a, n, 1u, &parties, &out) ||
      !mpc_key_arg(m, OP_MPC_MUL, a, n, 2u, pid, parties, alphas, &alpha, &out) ||
      !mpc_triple_arg(m, OP_MPC_MUL, a, n, 3u, pid, parties, &ta, &tb, &tc, &out) ||
      !mpc_share_arg(m, OP_MPC_MUL, a, n, 4u, pid, parties, &sx, &out) ||
      !mpc_share_arg(m, OP_MPC_MUL, a, n, 5u, pid, parties, &sy, &out))
    return out;
  for (i = 0; i < parties; i++) {
    d = mpc_fe_add(pid, d, mpc_fe_sub(pid, sx.x[i], ta.x[i]));
    e = mpc_fe_add(pid, e, mpc_fe_sub(pid, sy.x[i], tb.x[i]));
    md = mpc_fe_add(pid, md, mpc_fe_sub(pid, sx.mac[i], ta.mac[i]));
    me = mpc_fe_add(pid, me, mpc_fe_sub(pid, sy.mac[i], tb.mac[i]));
  }
  de = mpc_fe_mul(pid, d, e);
  for (i = 0; i < parties; i++) {
    MpcFe db = mpc_fe_mul(pid, d, tb.x[i]);
    MpcFe ea = mpc_fe_mul(pid, e, ta.x[i]);
    MpcFe dmb = mpc_fe_mul(pid, d, tb.mac[i]);
    MpcFe ema = mpc_fe_mul(pid, e, ta.mac[i]);
    MpcFe ade = mpc_fe_mul(pid, alphas[i], de);
    zs[i] = mpc_fe_add(pid, tc.x[i], mpc_fe_add(pid, db, ea));
    if (i == 0u)
      zs[i] = mpc_fe_add(pid, zs[i], de);
    mzs[i] = mpc_fe_add(pid, mpc_fe_add(pid, tc.mac[i], mpc_fe_add(pid, dmb, ema)), ade);
  }
  rd = mpc_fe_sub(pid, md, mpc_fe_mul(pid, alpha, d));
  re = mpc_fe_sub(pid, me, mpc_fe_mul(pid, alpha, e));
  bad = ta.bad | tb.bad | tc.bad | sx.bad | sy.bad |
        (!mpc_fe_is_zero(pid, rd) ? 1u : 0u) |
        (!mpc_fe_is_zero(pid, re) ? 1u : 0u);
  return mpc_share_make(m, pid, parties, bad, zs, mzs);
}

static const Value *mpc_corrupt(Machine *m, const Value *const *a, uint32_t n) {
  const Value *out;
  Op pid = OP_FIELD_BN254;
  uint32_t parties = 0;
  MpcShareData sa;
  if (!f_pid_arg(m, OP_MPC_CORRUPT, a, n, &pid, &out) ||
      !mpc_parties_arg(m, OP_MPC_CORRUPT, a, n, 1u, &parties, &out) ||
      !mpc_share_arg(m, OP_MPC_CORRUPT, a, n, 2u, pid, parties, &sa, &out))
    return out;
  sa.mac[0] = mpc_fe_add(pid, sa.mac[0], mpc_fe_from_u64(pid, 1u));
  return mpc_share_make(m, pid, parties, sa.bad, sa.x, sa.mac);
}

static const Value *mpc_open(Machine *m, const Value *const *a, uint32_t n) {
  const Value *out;
  Op pid = OP_FIELD_BN254;
  uint32_t parties = 0;
  MpcFe alphas[MPC_MAX_PARTIES];
  MpcFe alpha = mpc_fe_zero();
  MpcShareData sa;
  MpcFe v = mpc_fe_zero();
  MpcFe ms = mpc_fe_zero();
  uint32_t i;
  if (!f_pid_arg(m, OP_MPC_OPEN, a, n, &pid, &out) ||
      !mpc_parties_arg(m, OP_MPC_OPEN, a, n, 1u, &parties, &out) ||
      !mpc_key_arg(m, OP_MPC_OPEN, a, n, 2u, pid, parties, alphas, &alpha, &out) ||
      !mpc_share_arg(m, OP_MPC_OPEN, a, n, 3u, pid, parties, &sa, &out))
    return out;
  for (i = 0; i < parties; i++) {
    v = mpc_fe_add(pid, v, sa.x[i]);
    ms = mpc_fe_add(pid, ms, sa.mac[i]);
  }
  if (sa.bad != 0u || !mpc_fe_eq(pid, ms, mpc_fe_mul(pid, alpha, v)))
    return make(m, VAL_OP, OP_INL, 0, 1, constant(m, OP_ABORT_VAL), NULL, NULL);
  return make(m, VAL_OP, OP_INR, 0, 1, mpc_fe_to_val(m, pid, v), NULL, NULL);
}

/* S9 U2: Governance ideal reducers (SHA-256 tagged digest model, total). */
typedef struct {
  unsigned char *data;
  size_t len;
  size_t cap;
  int failed;
} GovBuf;

static void gov_buf_init(GovBuf *b) {
  b->data = NULL;
  b->len = 0u;
  b->cap = 0u;
  b->failed = 0;
}

static void gov_buf_free(GovBuf *b) {
  free(b->data);
  b->data = NULL;
  b->len = 0u;
  b->cap = 0u;
}

static void gov_buf_raw(GovBuf *b, const void *src, size_t n) {
  if (b->failed || n == 0u)
    return;
  if (n > b->cap - b->len) {
    size_t want = b->cap == 0u ? 512u : b->cap;
    unsigned char *next;
    while (want - b->len < n) {
      if (want > ((size_t)-1) / 2u) {
        b->failed = 1;
        return;
      }
      want *= 2u;
    }
    next = (unsigned char *)realloc(b->data, want);
    if (next == NULL) {
      b->failed = 1;
      return;
    }
    b->data = next;
    b->cap = want;
  }
  memcpy(b->data + b->len, src, n);
  b->len += n;
}

static void gov_buf_tag(GovBuf *b, const char *tag) {
  gov_buf_raw(b, tag, strlen(tag) + 1u);
}

static void gov_buf_u64(GovBuf *b, uint64_t v) {
  unsigned char le[8];
  uint32_t i;
  for (i = 0u; i < 8u; i++)
    le[i] = (unsigned char)((v >> (8u * i)) & 0xffu);
  gov_buf_raw(b, le, 8u);
}

static void gov_buf_slice(GovBuf *b, const uint8_t *bytes, uint64_t len) {
  gov_buf_u64(b, len);
  gov_buf_raw(b, bytes, (size_t)len);
}

static int gov_buf_finish(Machine *m, GovBuf *b, MDigest *out) {
  if (b->failed) {
    gov_buf_free(b);
    (void)oom(m);
    return 0;
  }
  sha256(b->data, b->len, out->b);
  gov_buf_free(b);
  return 1;
}

static void gov_unpack_bytes(const Value *v, uint8_t *buf, uint64_t *len_out) {
  uint64_t len = v->args[0]->nat;
  uint64_t i;
  for (i = 0u; i < len; i++)
    buf[i] = (uint8_t)bytes_at(v, i);
  *len_out = len;
}

static const Value *gov_digest4_make(Machine *m, Op op_val, const MDigest *d) {
  const Value *gd_args[4];
  uint64_t w[4];
  uint32_t i;
  rec_pack_words(d, w);
  for (i = 0u; i < 4u; i++)
    gd_args[i] = val_nat(m, w[i]);
  return val_op(m, VAL_OP, op_val, 0, 0, gd_args, 4);
}

static int gov_model_arg(Machine *m, Op op, const Value *const *a, uint32_t n, uint32_t idx,
                         uint64_t *mb, uint64_t *mt, MDigest *md, const Value **out) {
  uint32_t i;
  if (blocked(m, a[idx], op, 0, 0, a, n, out))
    return 0;
  if (!val_is(a[idx], OP_MODEL_VAL) || a[idx]->argc != 6u) {
    *out = internal(m, "a governance operation on a value that is not a canonical Model");
    return 0;
  }
  for (i = 0u; i < 6u; i++) {
    if (a[idx]->args[i]->kind != VAL_NAT) {
      *out = internal(m, "a governance operation on a malformed Model");
      return 0;
    }
  }
  *mb = a[idx]->args[0]->nat;
  *mt = a[idx]->args[1]->nat;
  rec_unpack_words(a[idx]->args + 2u, md);
  return 1;
}

static int gov_prompt_arg(Machine *m, Op op, const Value *const *a, uint32_t n, uint32_t idx, const Value **out) {
  if (blocked(m, a[idx], op, 0, 0, a, n, out))
    return 0;
  if (!val_is(a[idx], OP_PROMPT_VAL) || a[idx]->argc != 1u || !bytes_ok(a[idx]->args[0])) {
    *out = internal(m, "a governance operation on a value that is not a canonical Prompt");
    return 0;
  }
  return 1;
}

static int gov_genome_arg(Machine *m, Op op, const Value *const *a, uint32_t n, uint32_t idx, const Value **out) {
  if (blocked(m, a[idx], op, 0, 0, a, n, out))
    return 0;
  if (!val_is(a[idx], OP_GENOME_VAL) || a[idx]->argc != 2u ||
      !bytes_ok(a[idx]->args[0]) || !bytes_ok(a[idx]->args[1])) {
    *out = internal(m, "a governance operation on a value that is not a canonical Genome");
    return 0;
  }
  return 1;
}

static int gov_digest4_arg(Machine *m, Op op, Op op_val, const Value *const *a, uint32_t n, uint32_t idx,
                           MDigest *d, const Value **out) {
  uint32_t i;
  if (blocked(m, a[idx], op, 0, 0, a, n, out))
    return 0;
  if (!val_is(a[idx], op_val) || a[idx]->argc != 4u) {
    *out = internal(m, "a governance operation on a non-canonical digest value");
    return 0;
  }
  for (i = 0u; i < 4u; i++) {
    if (a[idx]->args[i]->kind != VAL_NAT) {
      *out = internal(m, "a governance operation on a malformed digest value");
      return 0;
    }
  }
  rec_unpack_words(a[idx]->args, d);
  return 1;
}

static int gov_infer_bytes(Machine *m, uint64_t mb, uint64_t mt, const MDigest *md,
                           const uint8_t *p_bytes, uint64_t p_len, uint64_t out_tok, uint8_t *out_buf) {
  uint64_t pos = 0u;
  uint64_t ctr = 0u;
  while (pos < out_tok) {
    GovBuf hb;
    MDigest blk;
    uint64_t take = out_tok - pos < SHA256_DIGEST ? out_tok - pos : SHA256_DIGEST;
    gov_buf_init(&hb);
    gov_buf_tag(&hb, "notary.gov.infer.v1");
    gov_buf_u64(&hb, mb);
    gov_buf_u64(&hb, mt);
    gov_buf_raw(&hb, md->b, SHA256_DIGEST);
    gov_buf_slice(&hb, p_bytes, p_len);
    gov_buf_u64(&hb, ctr);
    if (!gov_buf_finish(m, &hb, &blk))
      return 0;
    memcpy(out_buf + pos, blk.b, (size_t)take);
    pos += take;
    ctr++;
  }
  return 1;
}

static int gov_score_bytes(Machine *m, const uint8_t *sc, uint64_t sc_len,
                           const uint8_t *src, uint64_t src_len,
                           const uint8_t *name, uint64_t name_len, uint64_t *score_out) {
  GovBuf hb;
  MDigest d;
  gov_buf_init(&hb);
  gov_buf_tag(&hb, "notary.gov.score.v1");
  gov_buf_slice(&hb, sc, sc_len);
  gov_buf_slice(&hb, src, src_len);
  gov_buf_slice(&hb, name, name_len);
  if (!gov_buf_finish(m, &hb, &d))
    return 0;
  *score_out = (uint64_t)d.b[0] | ((uint64_t)d.b[1] << 8);
  return 1;
}

static int gov_mutate_bytes(Machine *m, uint64_t mb, uint64_t mt, const MDigest *md,
                            const MDigest *seed, const uint8_t *src, uint64_t src_len,
                            const uint8_t *name, uint64_t name_len, uint64_t out_tok, uint8_t *out_src) {
  GovBuf hb;
  MDigest ph;
  gov_buf_init(&hb);
  gov_buf_tag(&hb, "notary.gov.mutate.v1");
  gov_buf_raw(&hb, seed->b, SHA256_DIGEST);
  gov_buf_slice(&hb, src, src_len);
  gov_buf_slice(&hb, name, name_len);
  if (!gov_buf_finish(m, &hb, &ph))
    return 0;
  return gov_infer_bytes(m, mb, mt, md, ph.b, SHA256_DIGEST, out_tok, out_src);
}

static int gov_cross_bytes(Machine *m, uint64_t mb, uint64_t mt, const MDigest *md,
                           const MDigest *seed, const uint8_t *a_src, uint64_t a_src_len,
                           const uint8_t *a_name, uint64_t a_name_len,
                           const uint8_t *c_src, uint64_t c_src_len,
                           const uint8_t *c_name, uint64_t c_name_len,
                           uint64_t out_tok, uint8_t *out_src) {
  GovBuf hb;
  MDigest ph;
  gov_buf_init(&hb);
  gov_buf_tag(&hb, "notary.gov.cross.v1");
  gov_buf_raw(&hb, seed->b, SHA256_DIGEST);
  gov_buf_slice(&hb, a_src, a_src_len);
  gov_buf_slice(&hb, a_name, a_name_len);
  gov_buf_slice(&hb, c_src, c_src_len);
  gov_buf_slice(&hb, c_name, c_name_len);
  if (!gov_buf_finish(m, &hb, &ph))
    return 0;
  return gov_infer_bytes(m, mb, mt, md, ph.b, SHA256_DIGEST, out_tok, out_src);
}

static int gov_drbg_seed(Machine *m, const MDigest *seed, uint64_t ctr, MDigest *out) {
  GovBuf hb;
  gov_buf_init(&hb);
  gov_buf_tag(&hb, "notary.gov.drbg.v1");
  gov_buf_raw(&hb, seed->b, SHA256_DIGEST);
  gov_buf_u64(&hb, ctr);
  return gov_buf_finish(m, &hb, out);
}

static int gov_proof_digest(Machine *m, const uint8_t *sc, uint64_t sc_len,
                            const uint8_t *src, uint64_t src_len,
                            const uint8_t *name, uint64_t name_len,
                            uint64_t sc_val, uint64_t floor_val, uint64_t gate, MDigest *out) {
  GovBuf hb;
  gov_buf_init(&hb);
  gov_buf_tag(&hb, "notary.gov.proof.v1");
  gov_buf_slice(&hb, sc, sc_len);
  gov_buf_slice(&hb, src, src_len);
  gov_buf_slice(&hb, name, name_len);
  gov_buf_u64(&hb, sc_val);
  gov_buf_u64(&hb, floor_val);
  gov_buf_u64(&hb, gate);
  return gov_buf_finish(m, &hb, out);
}

static const Value *gov_extract_padded(Machine *m, const Value *src_bytes, uint64_t want_len) {
  uint8_t buf[BYTES_MAX];
  uint64_t src_len = src_bytes->args[0]->nat;
  uint64_t copy_n = want_len < src_len ? want_len : src_len;
  uint64_t i;
  if (want_len > BYTES_MAX) {
    diag_fail(m->diag, "BYTES_RANGE", m->def, "governance bytes length %llu exceeds %u bytes", (unsigned long long)want_len, BYTES_MAX);
    return NULL;
  }
  memset(buf, 0, (size_t)want_len);
  for (i = 0u; i < copy_n; i++)
    buf[i] = (uint8_t)bytes_at(src_bytes, i);
  return bytes_make(m, buf, want_len);
}

static const Value *gov_mk_model(Machine *m, const Value *const *a, uint32_t n) {
  const Value *out;
  const Value *mm_args[6];
  uint64_t b = 0u;
  uint64_t t = 0u;
  uint64_t w[4];
  MDigest d;
  uint64_t i;
  if (!word_arg(m, OP_MK_MODEL, a, n, 0u, &b, &out) ||
      !word_arg(m, OP_MK_MODEL, a, n, 1u, &t, &out) ||
      !bytes_arg(m, OP_MK_MODEL, a, n, 2u, &out))
    return out;
  if (a[2]->args[0]->nat != SHA256_DIGEST)
    return internal(m, "mkModel on Bytes not of length 32");
  for (i = 0u; i < SHA256_DIGEST; i++)
    d.b[i] = (unsigned char)bytes_at(a[2], i);
  rec_pack_words(&d, w);
  mm_args[0] = val_nat(m, b);
  mm_args[1] = val_nat(m, t);
  for (i = 0u; i < 4u; i++)
    mm_args[2u + i] = val_nat(m, w[i]);
  return val_op(m, VAL_OP, OP_MODEL_VAL, 0, 0, mm_args, 6);
}

static const Value *gov_mk_prompt(Machine *m, const Value *const *a, uint32_t n) {
  const Value *out;
  uint64_t len = 0u;
  if (!word_arg(m, OP_MK_PROMPT, a, n, 0u, &len, &out) ||
      !bytes_arg(m, OP_MK_PROMPT, a, n, 1u, &out))
    return out;
  return make(m, VAL_OP, OP_PROMPT_VAL, 0, 1, a[1], NULL, NULL);
}

static const Value *gov_prompt_bytes(Machine *m, const Value *const *a, uint32_t n) {
  const Value *out;
  uint64_t len = 0u;
  if (!word_arg(m, OP_PROMPT_BYTES, a, n, 0u, &len, &out) ||
      !gov_prompt_arg(m, OP_PROMPT_BYTES, a, n, 1u, &out))
    return out;
  return gov_extract_padded(m, a[1]->args[0], len);
}

static const Value *gov_mk_genome(Machine *m, const Value *const *a, uint32_t n) {
  const Value *out;
  uint64_t src_len = 0u;
  uint64_t name_len = 0u;
  if (!word_arg(m, OP_MK_GENOME, a, n, 0u, &src_len, &out) ||
      !word_arg(m, OP_MK_GENOME, a, n, 1u, &name_len, &out) ||
      !bytes_arg(m, OP_MK_GENOME, a, n, 2u, &out) ||
      !bytes_arg(m, OP_MK_GENOME, a, n, 3u, &out))
    return out;
  return make(m, VAL_OP, OP_GENOME_VAL, 0, 2, a[2], a[3], NULL);
}

static const Value *gov_genome_part(Machine *m, Op op, uint32_t part, const Value *const *a, uint32_t n) {
  const Value *out;
  uint64_t len = 0u;
  if (!word_arg(m, op, a, n, 0u, &len, &out) ||
      !gov_genome_arg(m, op, a, n, 1u, &out))
    return out;
  return gov_extract_padded(m, a[1]->args[part], len);
}

static const Value *gov_seed_from_root(Machine *m, const Value *const *a, uint32_t n) {
  const Value *out;
  Op hid = OP_HASH_SHA256;
  MDigest rd;
  MDigest sd;
  GovBuf hb;
  unsigned char htag;
  if (!rec_hid_arg(m, OP_SEED_FROM_ROOT, a, n, &hid, &out) ||
      !rec_digest_arg(m, OP_SEED_FROM_ROOT, a, n, 1u, OP_ROOT_VAL, hid, &rd, &out))
    return out;
  htag = hid == OP_HASH_SHA256 ? 0u : 1u;
  gov_buf_init(&hb);
  gov_buf_tag(&hb, "notary.gov.seed.v1");
  gov_buf_raw(&hb, &htag, 1u);
  gov_buf_raw(&hb, rd.b, MERKLE_DIGEST);
  if (!gov_buf_finish(m, &hb, &sd))
    return NULL;
  return gov_digest4_make(m, OP_SEED_VAL, &sd);
}

static const Value *gov_infer(Machine *m, const Value *const *a, uint32_t n) {
  const Value *out;
  uint64_t b = 0u;
  uint64_t t = 0u;
  uint64_t mb = 0u;
  uint64_t mt = 0u;
  MDigest md;
  uint8_t p_buf[BYTES_MAX];
  uint8_t out_buf[GOV_MAX_TOKENS];
  uint64_t p_len = 0u;
  if (!word_arg(m, OP_INFER, a, n, 0u, &b, &out) ||
      !word_arg(m, OP_INFER, a, n, 1u, &t, &out) ||
      !gov_model_arg(m, OP_INFER, a, n, 2u, &mb, &mt, &md, &out) ||
      !gov_prompt_arg(m, OP_INFER, a, n, 3u, &out))
    return out;
  if (t == 0u || t > GOV_MAX_TOKENS)
    return internal(m, "infer with out-of-range token bound");
  gov_unpack_bytes(a[3]->args[0], p_buf, &p_len);
  if (!gov_infer_bytes(m, mb, mt, &md, p_buf, p_len, t, out_buf))
    return NULL;
  return make(m, VAL_OP, OP_PROMPT_VAL, 0, 1, bytes_make(m, out_buf, t), NULL, NULL);
}

static const Value *gov_score(Machine *m, const Value *const *a, uint32_t n) {
  const Value *out;
  uint64_t sc_n = 0u;
  uint64_t sc_len = 0u;
  uint64_t src_len = 0u;
  uint64_t name_len = 0u;
  uint64_t sc_val = 0u;
  uint8_t *buf;
  if (!word_arg(m, OP_SCORE, a, n, 0u, &sc_n, &out) ||
      !bytes_arg(m, OP_SCORE, a, n, 1u, &out) ||
      !gov_genome_arg(m, OP_SCORE, a, n, 2u, &out))
    return out;
  buf = (uint8_t *)malloc(3u * BYTES_MAX);
  if (buf == NULL)
    return oom(m);
  gov_unpack_bytes(a[1], buf, &sc_len);
  gov_unpack_bytes(a[2]->args[0], buf + BYTES_MAX, &src_len);
  gov_unpack_bytes(a[2]->args[1], buf + 2u * BYTES_MAX, &name_len);
  if (!gov_score_bytes(m, buf, sc_len, buf + BYTES_MAX, src_len, buf + 2u * BYTES_MAX, name_len, &sc_val)) {
    free(buf);
    return NULL;
  }
  free(buf);
  return make(m, VAL_OP, OP_FITNESS_VAL, 0, 2, val_nat(m, sc_val), val_nat(m, 1u), NULL);
}

static const Value *gov_select(Machine *m, const Value *const *a, uint32_t n) {
  const Value *out;
  uint64_t sc_n = 0u;
  uint64_t sc_len = 0u;
  uint64_t src_len = 0u;
  uint64_t name_len = 0u;
  uint64_t score_a = 0u;
  uint64_t score_c = 0u;
  uint8_t *buf;
  if (!word_arg(m, OP_GOV_SELECT, a, n, 0u, &sc_n, &out) ||
      !bytes_arg(m, OP_GOV_SELECT, a, n, 1u, &out) ||
      !gov_genome_arg(m, OP_GOV_SELECT, a, n, 2u, &out) ||
      !gov_genome_arg(m, OP_GOV_SELECT, a, n, 3u, &out))
    return out;
  buf = (uint8_t *)malloc(3u * BYTES_MAX);
  if (buf == NULL)
    return oom(m);
  gov_unpack_bytes(a[1], buf, &sc_len);
  gov_unpack_bytes(a[2]->args[0], buf + BYTES_MAX, &src_len);
  gov_unpack_bytes(a[2]->args[1], buf + 2u * BYTES_MAX, &name_len);
  if (!gov_score_bytes(m, buf, sc_len, buf + BYTES_MAX, src_len, buf + 2u * BYTES_MAX, name_len, &score_a)) {
    free(buf);
    return NULL;
  }
  gov_unpack_bytes(a[3]->args[0], buf + BYTES_MAX, &src_len);
  gov_unpack_bytes(a[3]->args[1], buf + 2u * BYTES_MAX, &name_len);
  if (!gov_score_bytes(m, buf, sc_len, buf + BYTES_MAX, src_len, buf + 2u * BYTES_MAX, name_len, &score_c)) {
    free(buf);
    return NULL;
  }
  free(buf);
  return score_c > score_a ? a[3] : a[2];
}

static const Value *gov_mutate(Machine *m, const Value *const *a, uint32_t n) {
  const Value *out;
  uint64_t b = 0u;
  uint64_t t = 0u;
  uint64_t mb = 0u;
  uint64_t mt = 0u;
  uint64_t src_len = 0u;
  uint64_t name_len = 0u;
  MDigest md;
  MDigest sd;
  uint8_t out_src[GOV_MAX_TOKENS];
  uint8_t *buf;
  if (!word_arg(m, OP_GOV_MUTATE, a, n, 0u, &b, &out) ||
      !word_arg(m, OP_GOV_MUTATE, a, n, 1u, &t, &out) ||
      !gov_model_arg(m, OP_GOV_MUTATE, a, n, 2u, &mb, &mt, &md, &out) ||
      !gov_digest4_arg(m, OP_GOV_MUTATE, OP_SEED_VAL, a, n, 3u, &sd, &out) ||
      !gov_genome_arg(m, OP_GOV_MUTATE, a, n, 4u, &out))
    return out;
  if (t == 0u || t > GOV_MAX_TOKENS)
    return internal(m, "govMutate with out-of-range token bound");
  buf = (uint8_t *)malloc(2u * BYTES_MAX);
  if (buf == NULL)
    return oom(m);
  gov_unpack_bytes(a[4]->args[0], buf, &src_len);
  gov_unpack_bytes(a[4]->args[1], buf + BYTES_MAX, &name_len);
  if (!gov_mutate_bytes(m, mb, mt, &md, &sd, buf, src_len, buf + BYTES_MAX, name_len, t, out_src)) {
    free(buf);
    return NULL;
  }
  free(buf);
  return make(m, VAL_OP, OP_GENOME_VAL, 0, 2, bytes_make(m, out_src, t), a[4]->args[1], NULL);
}

static const Value *gov_crossover(Machine *m, const Value *const *a, uint32_t n) {
  const Value *out;
  uint64_t b = 0u;
  uint64_t t = 0u;
  uint64_t mb = 0u;
  uint64_t mt = 0u;
  uint64_t a_src_len = 0u;
  uint64_t a_name_len = 0u;
  uint64_t c_src_len = 0u;
  uint64_t c_name_len = 0u;
  MDigest md;
  MDigest sd;
  uint8_t out_src[GOV_MAX_TOKENS];
  uint8_t *buf;
  if (!word_arg(m, OP_GOV_CROSSOVER, a, n, 0u, &b, &out) ||
      !word_arg(m, OP_GOV_CROSSOVER, a, n, 1u, &t, &out) ||
      !gov_model_arg(m, OP_GOV_CROSSOVER, a, n, 2u, &mb, &mt, &md, &out) ||
      !gov_digest4_arg(m, OP_GOV_CROSSOVER, OP_SEED_VAL, a, n, 3u, &sd, &out) ||
      !gov_genome_arg(m, OP_GOV_CROSSOVER, a, n, 4u, &out) ||
      !gov_genome_arg(m, OP_GOV_CROSSOVER, a, n, 5u, &out))
    return out;
  if (t == 0u || t > GOV_MAX_TOKENS)
    return internal(m, "govCrossover with out-of-range token bound");
  buf = (uint8_t *)malloc(4u * BYTES_MAX);
  if (buf == NULL)
    return oom(m);
  gov_unpack_bytes(a[4]->args[0], buf, &a_src_len);
  gov_unpack_bytes(a[4]->args[1], buf + BYTES_MAX, &a_name_len);
  gov_unpack_bytes(a[5]->args[0], buf + 2u * BYTES_MAX, &c_src_len);
  gov_unpack_bytes(a[5]->args[1], buf + 3u * BYTES_MAX, &c_name_len);
  if (!gov_cross_bytes(m, mb, mt, &md, &sd, buf, a_src_len, buf + BYTES_MAX, a_name_len,
                       buf + 2u * BYTES_MAX, c_src_len, buf + 3u * BYTES_MAX, c_name_len, t, out_src)) {
    free(buf);
    return NULL;
  }
  free(buf);
  return make(m, VAL_OP, OP_GENOME_VAL, 0, 2, bytes_make(m, out_src, t), a[4]->args[1], NULL);
}

static const Value *gov_evolve(Machine *m, const Value *const *a, uint32_t n) {
  const Value *out;
  uint64_t b = 0u;
  uint64_t t = 0u;
  uint64_t sc_n = 0u;
  uint64_t pop = 0u;
  uint64_t gens = 0u;
  uint64_t mb = 0u;
  uint64_t mt = 0u;
  uint64_t sc_len = 0u;
  uint64_t elite_len = 0u;
  uint64_t name_len = 0u;
  uint64_t elite_score = 0u;
  uint64_t ctr = 0u;
  uint64_t g;
  uint64_t p;
  MDigest md;
  MDigest sd;
  uint8_t *buf;
  uint8_t *sc_buf;
  uint8_t *name_buf;
  uint8_t *elite_buf;
  uint8_t *base_buf;
  uint8_t *best_buf;
  uint8_t cand_buf[GOV_MAX_TOKENS];
  const Value *res_src;
  if (!word_arg(m, OP_GOV_EVOLVE, a, n, 0u, &b, &out) ||
      !word_arg(m, OP_GOV_EVOLVE, a, n, 1u, &t, &out) ||
      !word_arg(m, OP_GOV_EVOLVE, a, n, 2u, &sc_n, &out) ||
      !word_arg(m, OP_GOV_EVOLVE, a, n, 3u, &pop, &out) ||
      !word_arg(m, OP_GOV_EVOLVE, a, n, 4u, &gens, &out) ||
      !gov_model_arg(m, OP_GOV_EVOLVE, a, n, 5u, &mb, &mt, &md, &out) ||
      !bytes_arg(m, OP_GOV_EVOLVE, a, n, 6u, &out) ||
      !gov_digest4_arg(m, OP_GOV_EVOLVE, OP_SEED_VAL, a, n, 7u, &sd, &out) ||
      !gov_genome_arg(m, OP_GOV_EVOLVE, a, n, 8u, &out))
    return out;
  if (t == 0u || t > GOV_MAX_TOKENS || pop == 0u || pop > GOV_POP_MAX || gens == 0u || gens > GOV_GENS_MAX)
    return internal(m, "govEvolve with out-of-range bounds");
  buf = (uint8_t *)malloc(5u * BYTES_MAX);
  if (buf == NULL)
    return oom(m);
  sc_buf = buf;
  name_buf = buf + BYTES_MAX;
  elite_buf = buf + 2u * BYTES_MAX;
  base_buf = buf + 3u * BYTES_MAX;
  best_buf = buf + 4u * BYTES_MAX;
  gov_unpack_bytes(a[6], sc_buf, &sc_len);
  gov_unpack_bytes(a[8]->args[0], elite_buf, &elite_len);
  gov_unpack_bytes(a[8]->args[1], name_buf, &name_len);
  if (!gov_score_bytes(m, sc_buf, sc_len, elite_buf, elite_len, name_buf, name_len, &elite_score)) {
    free(buf);
    return NULL;
  }
  for (g = 0u; g < gens; g++) {
    uint64_t base_len = elite_len;
    uint64_t best_len = elite_len;
    uint64_t best_score = elite_score;
    memcpy(base_buf, elite_buf, (size_t)base_len);
    memcpy(best_buf, elite_buf, (size_t)best_len);
    for (p = 0u; p < pop; p++) {
      MDigest child_seed;
      uint64_t cand_score = 0u;
      if (!spend(m, 1u)) {
        free(buf);
        return NULL;
      }
      if (!gov_drbg_seed(m, &sd, ctr++, &child_seed) ||
          !gov_mutate_bytes(m, mb, mt, &md, &child_seed, base_buf, base_len, name_buf, name_len, t, cand_buf) ||
          !gov_score_bytes(m, sc_buf, sc_len, cand_buf, t, name_buf, name_len, &cand_score)) {
        free(buf);
        return NULL;
      }
      if (cand_score > best_score) {
        memcpy(best_buf, cand_buf, (size_t)t);
        best_len = t;
        best_score = cand_score;
      }
    }
    memcpy(elite_buf, best_buf, (size_t)best_len);
    elite_len = best_len;
    elite_score = best_score;
  }
  res_src = bytes_make(m, elite_buf, elite_len);
  free(buf);
  return make(m, VAL_OP, OP_GENOME_VAL, 0, 2, res_src, a[8]->args[1], NULL);
}

static const Value *gov_prove(Machine *m, const Value *const *a, uint32_t n) {
  const Value *out;
  uint64_t sc_n = 0u;
  uint64_t floor_val = 0u;
  uint64_t sc_len = 0u;
  uint64_t src_len = 0u;
  uint64_t name_len = 0u;
  uint64_t sc_val = 0u;
  uint64_t gate;
  MDigest pf;
  uint8_t *buf;
  if (!word_arg(m, OP_GOV_PROVE, a, n, 0u, &sc_n, &out) ||
      !bytes_arg(m, OP_GOV_PROVE, a, n, 1u, &out) ||
      !gov_genome_arg(m, OP_GOV_PROVE, a, n, 2u, &out) ||
      !word_arg(m, OP_GOV_PROVE, a, n, 3u, &floor_val, &out))
    return out;
  buf = (uint8_t *)malloc(3u * BYTES_MAX);
  if (buf == NULL)
    return oom(m);
  gov_unpack_bytes(a[1], buf, &sc_len);
  gov_unpack_bytes(a[2]->args[0], buf + BYTES_MAX, &src_len);
  gov_unpack_bytes(a[2]->args[1], buf + 2u * BYTES_MAX, &name_len);
  if (!gov_score_bytes(m, buf, sc_len, buf + BYTES_MAX, src_len, buf + 2u * BYTES_MAX, name_len, &sc_val)) {
    free(buf);
    return NULL;
  }
  gate = sc_val >= floor_val ? 1u : 0u;
  if (!gov_proof_digest(m, buf, sc_len, buf + BYTES_MAX, src_len, buf + 2u * BYTES_MAX, name_len, sc_val, floor_val, gate, &pf)) {
    free(buf);
    return NULL;
  }
  free(buf);
  return gov_digest4_make(m, OP_GOV_PROOF_VAL, &pf);
}

static const Value *gov_verify(Machine *m, const Value *const *a, uint32_t n) {
  const Value *out;
  uint64_t sc_n = 0u;
  uint64_t floor_val = 0u;
  uint64_t sc_len = 0u;
  uint64_t src_len = 0u;
  uint64_t name_len = 0u;
  uint64_t sc_val = 0u;
  uint64_t gate;
  MDigest want;
  MDigest got;
  uint8_t *buf;
  if (!word_arg(m, OP_GOV_VERIFY, a, n, 0u, &sc_n, &out) ||
      !bytes_arg(m, OP_GOV_VERIFY, a, n, 1u, &out) ||
      !gov_genome_arg(m, OP_GOV_VERIFY, a, n, 2u, &out) ||
      !word_arg(m, OP_GOV_VERIFY, a, n, 3u, &floor_val, &out) ||
      !gov_digest4_arg(m, OP_GOV_VERIFY, OP_GOV_PROOF_VAL, a, n, 4u, &got, &out))
    return out;
  buf = (uint8_t *)malloc(3u * BYTES_MAX);
  if (buf == NULL)
    return oom(m);
  gov_unpack_bytes(a[1], buf, &sc_len);
  gov_unpack_bytes(a[2]->args[0], buf + BYTES_MAX, &src_len);
  gov_unpack_bytes(a[2]->args[1], buf + 2u * BYTES_MAX, &name_len);
  if (!gov_score_bytes(m, buf, sc_len, buf + BYTES_MAX, src_len, buf + 2u * BYTES_MAX, name_len, &sc_val)) {
    free(buf);
    return NULL;
  }
  gate = sc_val >= floor_val ? 1u : 0u;
  if (!gov_proof_digest(m, buf, sc_len, buf + BYTES_MAX, src_len, buf + 2u * BYTES_MAX, name_len, sc_val, floor_val, gate, &want)) {
    free(buf);
    return NULL;
  }
  free(buf);
  return bool_val(m, mdigest_eq(&want, &got) && gate == 1u);
}

static const Value *gov_amend(Machine *m, const Value *const *a, uint32_t n) {
  const Value *out;
  Op hid = OP_HASH_SHA256;
  MDigest rd;
  MDigest want;
  MDigest got;
  uint64_t sc_n = 0u;
  uint64_t floor_val = 0u;
  uint64_t sc_len = 0u;
  uint64_t src_len = 0u;
  uint64_t name_len = 0u;
  uint64_t sc_val = 0u;
  uint64_t gate;
  uint8_t *buf;
  if (!rec_hid_arg(m, OP_AMEND, a, n, &hid, &out) ||
      !word_arg(m, OP_AMEND, a, n, 1u, &sc_n, &out) ||
      !bytes_arg(m, OP_AMEND, a, n, 2u, &out) ||
      !rec_digest_arg(m, OP_AMEND, a, n, 3u, OP_ROOT_VAL, hid, &rd, &out) ||
      !gov_genome_arg(m, OP_AMEND, a, n, 4u, &out) ||
      !word_arg(m, OP_AMEND, a, n, 5u, &floor_val, &out) ||
      !gov_digest4_arg(m, OP_AMEND, OP_GOV_PROOF_VAL, a, n, 6u, &got, &out))
    return out;
  buf = (uint8_t *)malloc(3u * BYTES_MAX);
  if (buf == NULL)
    return oom(m);
  gov_unpack_bytes(a[2], buf, &sc_len);
  gov_unpack_bytes(a[4]->args[0], buf + BYTES_MAX, &src_len);
  gov_unpack_bytes(a[4]->args[1], buf + 2u * BYTES_MAX, &name_len);
  if (!gov_score_bytes(m, buf, sc_len, buf + BYTES_MAX, src_len, buf + 2u * BYTES_MAX, name_len, &sc_val)) {
    free(buf);
    return NULL;
  }
  gate = sc_val >= floor_val ? 1u : 0u;
  if (!gov_proof_digest(m, buf, sc_len, buf + BYTES_MAX, src_len, buf + 2u * BYTES_MAX, name_len, sc_val, floor_val, gate, &want)) {
    free(buf);
    return NULL;
  }
  free(buf);
  if (!mdigest_eq(&want, &got))
    return make(m, VAL_OP, OP_INL, 0, 1, make(m, VAL_OP, OP_GOV_REFUSAL_VAL, 0, 1, val_nat(m, 1u), NULL, NULL), NULL, NULL);
  if (gate == 0u)
    return make(m, VAL_OP, OP_INL, 0, 1, make(m, VAL_OP, OP_GOV_REFUSAL_VAL, 0, 1, val_nat(m, 2u), NULL, NULL), NULL, NULL);
  return make(m, VAL_OP, OP_INR, 0, 1, a[3], NULL, NULL);
}

static const Value *reduce_proj(Machine *m, uint32_t inst, uint32_t field, const Value *const *a, uint32_t n) {
  const Value *x = a[0];
  const Value *out;
  uint32_t at;
  if (blocked(m, x, OP_PROJ, inst, field, a, n, &out))
    return out;
  /* A formal hcomp has no fields: the projection is stuck (S4 R3 (a)). */
  if (val_is(x, OP_HCOMP))
    return val_op(m, VAL_STUCK, OP_PROJ, inst, field, a, n);
  if (!val_is(x, OP_CTOR) || x->inst != inst || inst >= m->ctor_count || m->ctors[inst].family >= m->family_count)
    return internal(m, "a projection of a value of the wrong family");
  at = m->families[m->ctors[inst].family].param_count + field;
  return at < x->argc ? x->args[at] : internal(m, "a projection of a missing field");
}

/* Slice K4a0. The zero value of the word type V: a key with no value gives it. */
static const Value *kmap_zero(Machine *m, const Value *v) {
  if (val_is(v, OP_FLAG))
    return flag(m, 0);
  return val_is(v, OP_NAT) ? val_nat(m, 0) : internal(m, "a map value type that is not Nat or Flag");
}

static int kmap_is_zero(const Value *v) {
  return (v->kind == VAL_NAT && v->nat == 0u) || val_is(v, OP_FLAG_NO);
}

/* -1, 0 or 1. A key is a Nat. */
static int kmap_cmp(const Value *a, const Value *b) {
  return a->nat < b->nat ? -1 : a->nat > b->nat ? 1 : 0;
}

/* mapGet V m k: the value at K, or the zero value of V. */
static const Value *reduce_kmap_get(Machine *m, const Value *const *a, uint32_t n) {
  const Value *out;
  uint32_t i;
  if (blocked(m, a[1], OP_KMAP_GET, 0, 0, a, n, &out) || blocked(m, a[2], OP_KMAP_GET, 0, 0, a, n, &out))
    return out;
  if (!val_is(a[1], OP_KMAP_OF))
    return internal(m, "a mapGet of a value that is not a map");
  for (i = 0; i + 1u < a[1]->argc; i += 2u) {
    if (kmap_cmp(a[1]->args[i], a[2]) == 0)
      return a[1]->args[i + 1u];
  }
  return kmap_zero(m, a[0]);
}

/* mapSet V m k v: the map with V at K. The keys stay in order and a zero
   value removes the key, so the form is canonical and conversion is
   structural. */
static const Value *reduce_kmap_set(Machine *m, const Value *const *a, uint32_t n) {
  const Value *map = a[1];
  const Value **items;
  const Value *out;
  uint32_t count = 0;
  uint32_t i;
  int placed;
  if (blocked(m, map, OP_KMAP_SET, 0, 0, a, n, &out) || blocked(m, a[2], OP_KMAP_SET, 0, 0, a, n, &out) || blocked(m, a[3], OP_KMAP_SET, 0, 0, a, n, &out))
    return out;
  if (!val_is(map, OP_KMAP_OF))
    return internal(m, "a mapSet of a value that is not a map");
  items = arena_alloc(m->arena, ((size_t)map->argc + 2u) * sizeof *items);
  if (items == NULL)
    return oom(m);
  placed = kmap_is_zero(a[3]);
  for (i = 0; i + 1u < map->argc; i += 2u) {
    int order = kmap_cmp(map->args[i], a[2]);
    if (order > 0 && !placed) {
      items[count++] = a[2];
      items[count++] = a[3];
      placed = 1;
    }
    if (order != 0) {
      items[count++] = map->args[i];
      items[count++] = map->args[i + 1u];
    }
  }
  if (!placed) {
    items[count++] = a[2];
    items[count++] = a[3];
  }
  return val_op(m, VAL_OP, OP_KMAP_OF, 0, 0, items, count);
}

static uint32_t varied_arity(const Machine *m, Op op, uint32_t inst) {
  const CtorInfo *c = inst < m->ctor_count ? &m->ctors[inst] : NULL;
  const FamilyInfo *f = inst < m->family_count ? &m->families[inst] : NULL;
  if (op == OP_CTOR && c != NULL && c->family < m->family_count)
    return m->families[c->family].param_count + c->field_count + c->interval_count;
  if (op == OP_FAMILY && f != NULL)
    return f->param_count + f->index_count;
  if (op == OP_FOLD_FAMILY && f != NULL)
    return block_ctors(m, f) + (f->block_count > 1u ? f->block_count : 0u) + 2u;
  if (op == OP_ELIM)
    return inst + 2u;
  return UINT32_MAX;
}

static int arity_ok(const Machine *m, Op op, uint32_t inst, uint32_t n) {
  if ((size_t)op >= sizeof OP_ARITY)
    return 0;
  if (op == OP_KMAP_OF)
    return n % 2u == 0u;
  if (op == OP_SYSTEM)
    return n % 2u == 0u;
  if (op == OP_FIN_CASE)
    return n >= 2u;
  if (op == OP_BYTES_VAL)
    return n >= 1u;
  if (op == OP_LOG_VAL)
    return n >= 2u && (n - 2u) % 4u == 0u && (n - 2u) / 4u <= MERKLE_PEAKS;
  if (op == OP_MAC_KEY_VAL)
    return n >= 4u && n <= 2u + MPC_MAX_PARTIES;
  if (op == OP_SHARE_VAL)
    return n >= 7u && (n - 3u) % 2u == 0u && (n - 3u) / 2u <= MPC_MAX_PARTIES;
  if (OP_ARITY[op] != VARIES)
    return n == (uint32_t)OP_ARITY[op];
  return n == varied_arity(m, op, inst);
}

/* The Kan operations (S2, R11 (a)). A line L is a path value in U, and
   L(r) is L at the interval value r. A Kan rule gives a value at once; a
   rule that needs a function of an interval value gives a closure tag. */

#define KAN_FRESH_BASE 0x20000000u
#define KAN_FRESH_MASK 0x0fffffffu
#define TRANSP_CONV_BASE 0x30000000u

static const Value *line_at(Machine *m, const Value *line, const Value *r) {
  return path_apply(m, line, r, NULL, NULL);
}

/* L at a fresh interval variable, never at i0: a neutral line can be a
   type former at i0. Eval has no level, so the Machine gives a level above
   each context level. A Kan rule reads only the head kind. */
static const Value *fresh_ivar(Machine *m) {
  uint32_t level = KAN_FRESH_BASE + (m->fresh & KAN_FRESH_MASK);
  m->fresh++;
  return val_ivar(m, level);
}

static const Value *line_head(Machine *m, const Value *line) {
  return line_at(m, line, fresh_ivar(m));
}

/* T when it is a KIND value (the former of a line at each point), else an
   internal error. */
static const Value *line_former(Machine *m, const Value *t, ValKind kind) {
  if (t == NULL || t->kind == kind)
    return t;
  return internal(m, "a line that changes its type former");
}

static const Value *kan_closure4(Machine *m, ValKind kind, ClosTag tag, uint32_t field, uint32_t argc, const Value *x, const Value *y, const Value *z, const Value *w) {
  const Value **args;
  Value *v;
  if (x == NULL || (argc > 1u && y == NULL) || (argc > 2u && z == NULL) || (argc > 3u && w == NULL))
    return NULL;
  args = arena_alloc(m->arena, 4u * sizeof *args);
  if (args == NULL)
    return oom(m);
  v = new_value(m, kind);
  if (v == NULL)
    return NULL;
  args[0] = x;
  args[1] = y;
  args[2] = z;
  args[3] = w;
  v->name = kind == VAL_PLAM ? "i" : "x";
  v->tag = tag;
  v->field = field;
  v->args = args;
  v->argc = argc;
  return v;
}

static const Value *kan_closure(Machine *m, ValKind kind, ClosTag tag, uint32_t field, uint32_t argc, const Value *x, const Value *y, const Value *z) {
  return kan_closure4(m, kind, tag, field, argc, x, y, z, NULL);
}

static const Value *transp(Machine *m, const Value *line, const Value *phi, const Value *base);
static const Value *hcomp(Machine *m, const Value *ty, const Value *phi, const Value *sys, const Value *base);
static const Value *hcomp_stuck(Machine *m, const Value *ty, const Value *phi, const Value *sys, const Value *base);
static const Value *comp(Machine *m, const Value *line, const Value *phi, const Value *sys, const Value *base);
static const Value *hfill(Machine *m, const Value *ty, const Value *phi, const Value *sys, const Value *base, const Value *r);
static const Value *sys_map(Machine *m, const Value *sys, ClosTag tag, uint32_t field, uint32_t extra, const Value *x, const Value *y, const Value *z);
static const Value *hcomp_pathp_at(Machine *m, const Value *ty, const Value *phi, const Value *sys, const Value *base, const Value *j);
static const Value *transp_pathp_at(Machine *m, const Value *line, const Value *phi, const Value *base, const Value *r);
static const Value *glue_at(Machine *m, const Value *line, const Value *r);
static const Value *glue_branch_at(Machine *m, const Value *line, const Value *keyf, uint32_t level, const Value *s);
static const Value *transp_glue(Machine *m, const Value *line, const Value *psi, const Value *u0);
static const Value *unglue_value(Machine *m, const Value *ty, const Value *g);
static const Value *glue_restrict(Machine *m, const Value *x, const Value *key);
static const Value *hcomp_glue(Machine *m, const Value *ty, const Value *phi, const Value *sys, const Value *base);
static const Value *hcomp_univ(Machine *m, const Value *phi, const Value *sys, const Value *base);
static const Value *domain_def(Machine *m, const char *name);

/* The part FIELD (0: witness, 1: payload) of the Sigma value U. */
static const Value *sigma_part(Machine *m, const Value *u, uint32_t field) {
  const Value *one[1];
  one[0] = u;
  return u == NULL ? NULL : reduce_part(m, field == 0u ? OP_WITNESS : OP_PAYLOAD, one, 1, OP_PACK, field);
}

static const Value *transp_stuck(Machine *m, const Value *line, const Value *phi, const Value *base) {
  return make(m, VAL_STUCK, OP_TRANSP, 0, 3, line, phi, base);
}

static const Value *not_typed(Machine *m) {
  return internal(m, "a transport of a value of the wrong type");
}

/* transp along the type argument FIELD of the data line L. */
static const Value *transp_part(Machine *m, const Value *line, uint32_t field, const Value *phi, const Value *x) {
  return transp(m, kan_closure(m, VAL_PLAM, CLOS_LINE_PART, field, 1, line, NULL, NULL), phi, x);
}

/* x'(r) = transp (fun j => A (r \/ ~j)) (phi \/ r) x: X in A(i1), moved
   back to A(r). */
static const Value *pi_back(Machine *m, const Value *line, const Value *phi, const Value *x, const Value *r) {
  return transp(m, kan_closure(m, VAL_PLAM, CLOS_PI_DOM, 0, 2, line, r, NULL), ival_join(m, phi, r), x);
}

/* a'(r) = transp (fun j => A (r /\ j)) (phi \/ ~r) u: U in A(i0), moved
   up to A(r). */
static const Value *sigma_up(Machine *m, const Value *line, const Value *phi, const Value *u, const Value *r) {
  return transp(m, kan_closure(m, VAL_PLAM, CLOS_SIGMA_DOM, 0, 2, line, r, NULL), ival_join(m, phi, ival_neg(m, r)), u);
}

/* The type of the point field FIELD of the constructor INST at the
   parameters of the family value T and the values EARLIER of the fields
   before it (S4 items 11 and 13). The field type is over the parameters
   and the earlier fields: the field before it is index 0. */
static const Value *field_type_at(Machine *m, uint32_t inst, uint32_t field, const Value *t, const Value *const *earlier) {
  const Env *env = NULL;
  uint32_t i;
  if (t == NULL)
    return NULL;
  if (!val_is(t, OP_FAMILY) || inst >= m->ctor_count || t->inst != m->ctors[inst].family || field >= m->ctors[inst].field_count)
    return internal(m, "a line that changes its type former");
  for (i = 0; i < t->argc + field; i++) {
    env = env_push(m, env, i < t->argc ? t->args[i] : earlier[i - t->argc]);
    if (env == NULL)
      return NULL;
  }
  return eval_core(m, env, m->ctors[inst].fields[field].type);
}

/* The line of the point field FIELD of the constructor value V under
   transp L phi: L itself for a recursive field. */
static const Value *field_line(Machine *m, const Value *line, const Value *phi, const Value *v, uint32_t field) {
  return m->ctors[v->inst].fields[field].recursive ? line : kan_closure(m, VAL_PLAM, CLOS_FAMILY_FIELD, field, 3, line, v, phi);
}

/* The type at R of the point field FIELD of the constructor value V under
   transp L phi (S4 item 13): the field type at the parameters of L(r) and
   at the fills at R of the earlier fields. The fill of field k is
   transp (fun j => line_k (r /\ j)) (phi \/ ~r) (field k of V), as
   transp_sigma moves the first part. A field type that uses no earlier
   field gets the fields of V, which it does not read. */
static const Value *family_field_at(Machine *m, const Value *line, const Value *phi, const Value *v, uint32_t field, const Value *r) {
  const Value *t = line_former(m, line_at(m, line, r), VAL_OP);
  const Value **fills;
  uint32_t p;
  uint32_t k;
  if (t == NULL)
    return NULL;
  if (!val_is(t, OP_FAMILY) || v->inst >= m->ctor_count || field >= m->ctors[v->inst].field_count || v->argc < t->argc + field)
    return internal(m, "a line that changes its type former");
  p = t->argc;
  if (!m->ctors[v->inst].fields[field].dependent)
    return field_type_at(m, v->inst, field, t, v->args + p);
  fills = arena_alloc(m->arena, ((size_t)field + 1u) * sizeof *fills);
  if (fills == NULL)
    return oom(m);
  for (k = 0; k < field; k++) {
    fills[k] = transp(m, kan_closure(m, VAL_PLAM, CLOS_LINE_MEET, 0, 2, field_line(m, line, phi, v, k), r, NULL), ival_join(m, phi, ival_neg(m, r)), v->args[p + k]);
    if (fills[k] == NULL)
      return NULL;
  }
  return field_type_at(m, v->inst, field, t, fills);
}

static const Value *kan_apply(Machine *m, const Value *k, const Value *r) {
  const Value *const *a = k->args;
  const Value *t;
  switch (k->tag) {
  case CLOS_LINE_PART:
    t = line_former(m, line_at(m, a[0], r), VAL_OP);
    if (t != NULL && k->field >= t->argc)
      return internal(m, "a line that changes its type former");
    return t == NULL ? NULL : t->args[k->field];
  case CLOS_PI_DOM:
    t = line_former(m, line_at(m, a[0], ival_join(m, a[1], ival_neg(m, r))), VAL_PI);
    return t == NULL ? NULL : t->dom;
  case CLOS_SIGMA_DOM:
    t = line_former(m, line_at(m, a[0], ival_meet(m, a[1], r)), VAL_SIGMA);
    return t == NULL ? NULL : t->dom;
  case CLOS_PI_COD:
    return closure_apply(m, line_former(m, line_at(m, a[0], r), VAL_PI), pi_back(m, a[0], a[1], a[2], r));
  case CLOS_SIGMA_COD:
    return closure_apply(m, line_former(m, line_at(m, a[0], r), VAL_SIGMA), sigma_up(m, a[0], a[1], a[2], r));
  case CLOS_TRANSP_PI:
    return transp(m, kan_closure(m, VAL_PLAM, CLOS_PI_COD, 0, 3, a[0], a[1], r), a[1], apply_value(m, a[2], pi_back(m, a[0], a[1], r, val_iend(m, 0))));
  case CLOS_CONST:
    return a[0];
  case CLOS_SYS_APP:
    return apply_value(m, closure_apply(m, a[0], r), a[1]);
  case CLOS_SYS_PAPP:
    return path_apply(m, closure_apply(m, a[0], r), a[1], a[2], a[3]);
  case CLOS_SYS_SIGMA:
    return sigma_part(m, closure_apply(m, a[0], r), k->field);
  case CLOS_SYS_ARG:
    t = closure_apply(m, a[0], r);
    if (t != NULL && (t->kind != VAL_OP || k->field >= t->argc))
      return internal(m, "a system branch that changes its constructor");
    return t == NULL ? NULL : t->args[k->field];
  case CLOS_SYS_MEET:
    return closure_apply(m, a[0], ival_meet(m, a[1], r));
  case CLOS_COMP_BRANCH:
    return transp(m, kan_closure(m, VAL_PLAM, CLOS_LINE_JOIN, 0, 2, a[1], r, NULL), r, closure_apply(m, a[0], r));
  case CLOS_LINE_JOIN:
    return line_at(m, a[0], ival_join(m, a[1], r));
  case CLOS_HCOMP_PI:
    t = closure_apply(m, a[0], r);
    if (t == NULL)
      return NULL;
    if (t->kind == VAL_UNIV)
      return apply_value(m, hcomp_stuck(m, a[0], a[1], a[2], a[3]), r);
    return hcomp(m, t, a[1], sys_map(m, a[2], CLOS_SYS_APP, 0, 1, r, NULL, NULL), apply_value(m, a[3], r));
  case CLOS_HCOMP_PATHP:
    return hcomp_pathp_at(m, a[0], a[1], a[2], a[3], r);
  case CLOS_SIGMA_FILL_COD:
    return closure_apply(m, a[0], hfill(m, a[0]->dom, a[1], a[2], a[3], r));
  case CLOS_TRANSP_PATHP:
    return transp_pathp_at(m, a[0], a[1], a[2], r);
  case CLOS_PATHP_LINE:
    return closure_apply(m, line_former(m, line_at(m, a[0], r), VAL_PATHP), a[1]);
  case CLOS_PATHP_END:
    t = line_former(m, line_at(m, a[0], r), VAL_PATHP);
    return t == NULL ? NULL : t->args[k->field];
  case CLOS_SYS_FOLD:
    if (a[1]->argc < 2u)
      return internal(m, "a fold branch without its cases");
    return fold_family(m, k->field, a[1]->args, a[1]->argc - 2u, closure_apply(m, a[0], r));
  case CLOS_FAMILY_FIELD:
    return family_field_at(m, a[0], a[2], a[1], k->field, r);
  case CLOS_SYS_TRANSP:
    return transp(m, a[1], a[2], closure_apply(m, a[0], r));
  case CLOS_LINE_MEET:
    return line_at(m, a[0], ival_meet(m, a[1], r));
  case CLOS_FOLD_PATH:
    if (a[3]->argc < 2u)
      return internal(m, "a folded path field without its cases");
    /* A stuck elim (S7 B1) holds the motive, the cases and x. */
    if (a[3]->op == OP_ELIM)
      return elim_at(m, k->field, a[3]->args, a[3]->argc, path_apply(m, a[0], r, a[1], a[2]));
    return fold_family(m, k->field, a[3]->args, a[3]->argc - 2u, path_apply(m, a[0], r, a[1], a[2]));
  case CLOS_FOLD_FACE:
    if (a[2]->argc < 2u)
      return internal(m, "a folded face without its cases");
    if (a[2]->op == OP_ELIM)
      return elim_at(m, k->field, a[2]->args, a[2]->argc, ctor_at2(m, a[0], a[1], r));
    return fold_family(m, k->field, a[2]->args, a[2]->argc - 2u, ctor_at2(m, a[0], a[1], r));
  case CLOS_GLUE_BASE:
    t = glue_at(m, a[0], r);
    return t == NULL ? NULL : t->args[0];
  case CLOS_GLUE_T:
    return sigma_part(m, glue_branch_at(m, a[0], a[1], k->field, ival_meet(m, a[2], r)), 0);
  case CLOS_GLUE_FILL:
    t = sigma_part(m, sigma_part(m, glue_branch_at(m, a[0], a[1], k->field, r), 1), 0);
    return apply_value(m, t, transp(m, kan_closure(m, VAL_PLAM, CLOS_GLUE_T, k->field, 3, a[0], a[1], r), ival_join(m, a[2], ival_neg(m, r)), a[3]));
  case CLOS_CONTR_AT:
    return path_apply(m, apply_value(m, a[0], a[1]), r, a[2], a[1]);
  case CLOS_PATH_REV:
    return path_apply(m, a[0], ival_neg(m, r), a[1], a[2]);
  case CLOS_SYS_UNGLUE:
    return unglue_value(m, a[1], closure_apply(m, a[0], r));
  case CLOS_GLUE_HFILL:
    return apply_value(m, sigma_part(m, sigma_part(m, a[0], 1), 0), hfill(m, sigma_part(m, a[0], 0), a[1], a[2], a[3], r));
  case CLOS_SYS_RESTRICT:
    return glue_restrict(m, closure_apply(m, a[0], r), a[1]);
  case CLOS_EQUIV_LINE:
    return apply_value(m, apply_value(m, domain_def(m, "Equiv"), a[1]), closure_apply(m, a[0], ival_neg(m, r)));
  case CLOS_CORE:
    break;
  }
  return internal(m, "a closure with an unknown tag");
}

static const Value *transp_list(Machine *m, const Value *line, const Value *phi, const Value *base) {
  Spine sp;
  const Value **items;
  const Value *tail;
  uint32_t i;
  if (!spine_of(m, base, &sp))
    return NULL;
  items = arena_alloc(m->arena, ((size_t)sp.count + 1u) * sizeof *items);
  if (items == NULL)
    return oom(m);
  for (i = 0; i < sp.count; i++) {
    items[i] = transp_part(m, line, 0, phi, sp.cells[i]->args[0]);
    if (items[i] == NULL)
      return NULL;
  }
  tail = scrut_of(sp.tail) == SCRUT_NEUTRAL ? transp_stuck(m, line, phi, sp.tail) : sp.tail;
  return build_list(m, items, sp.count, tail);
}

/* A boundary face may use the constructor's interval fields, but not a
   family parameter that can change along transport. */
static int ctor_interval_face(const Core *t, uint32_t dimensions) {
  if (t->kind == CORE_VAR)
    return t->index < dimensions;
  if (t->kind == CORE_IZERO || t->kind == CORE_IONE)
    return 1;
  if (t->kind == CORE_INEG)
    return ctor_interval_face(t->a, dimensions);
  if (t->kind == CORE_IMEET || t->kind == CORE_IJOIN)
    return ctor_interval_face(t->a, dimensions) && ctor_interval_face(t->b, dimensions);
  return 0;
}

/* Rebuilding a path constructor commutes with its boundary when each
   branch is a recursive field: both sides transport that field along L.
   General boundary terms need a boundary correction. Until that rule is
   implemented, retain the transport rather than change its endpoints. */
static int field_transport_boundary(const CtorInfo *ctor) {
  const Core *sys = ctor->boundary;
  uint32_t k;
  if (sys == NULL)
    return 1;
  if (sys->kind != CORE_OP || sys->op != OP_SYSTEM)
    return 0;
  for (k = 0; k + 1u < sys->argc; k += 2u) {
    const Core *branch = sys->args[k + 1u];
    uint32_t index;
    if (!ctor_interval_face(sys->args[k], ctor->interval_count)
        || branch->kind != CORE_PLAM || branch->b->kind != CORE_VAR
        || branch->b->index <= ctor->interval_count)
      return 0;
    /* A branch is under one extra, unused path binder. */
    index = branch->b->index - ctor->interval_count - 1u;
    if (index >= ctor->field_count || !ctor->fields[ctor->field_count - 1u - index].recursive)
      return 0;
  }
  return 1;
}

/* S4 item 11 (R7 (a)): L(i) = F (p i), a family with parameters. A
   constructor goes into its point fields, each along its field type at the
   parameters of L (a recursive field along L itself); the interval fields
   do not change, and the parameters are those of L(i1). A formal hcomp
   goes into its tubes and its base (CCHM):
   transp L phi (hcomp F(p i0) psi u u0)
     = hcomp F(p i1) psi (fun j => [ k -> transp L phi (u j) ]) (transp L phi u0). */
static const Value *transp_family(Machine *m, const Value *line, const Value *phi, const Value *base) {
  const Value *end = line_former(m, line_at(m, line, val_iend(m, 1)), VAL_OP);
  const CtorInfo *ctor;
  const Value **args;
  const Value *sys;
  uint32_t q;
  uint32_t i;
  if (end == NULL)
    return NULL;
  if (val_is(base, OP_HCOMP) && base->argc == 4u) {
    sys = sys_map(m, base->args[2], CLOS_SYS_TRANSP, 0, 2, line, phi, NULL);
    return sys == NULL ? NULL : hcomp(m, end, base->args[1], sys, transp(m, line, phi, base->args[3]));
  }
  if (!val_is(base, OP_CTOR) || base->inst >= m->ctor_count || !val_is(end, OP_FAMILY))
    return not_typed(m);
  ctor = &m->ctors[base->inst];
  q = end->argc + ctor->field_count;
  if (end->inst != ctor->family || base->argc != q + ctor->interval_count)
    return not_typed(m);
  if (!field_transport_boundary(ctor))
    return transp_stuck(m, line, phi, base);
  args = arena_alloc(m->arena, ((size_t)base->argc + 1u) * sizeof *args);
  if (args == NULL)
    return oom(m);
  for (i = 0; i < end->argc; i++)
    args[i] = end->args[i];
  for (i = end->argc; i < q; i++) {
    args[i] = transp(m, field_line(m, line, phi, base, i - end->argc), phi, base->args[i]);
    if (args[i] == NULL)
      return NULL;
  }
  for (i = q; i < base->argc; i++)
    args[i] = base->args[i];
  return val_ctor(m, base->inst, args, base->argc);
}

/* Rules 3, 4 and 8 (R4 (a)): L(i) is the data type FORMER at a fresh i. A
   closed type gives the base; a constructor base goes into its arguments;
   a neutral base and a domain family are stuck. */
static const Value *transp_data(Machine *m, const Value *head, const Value *line, const Value *phi, const Value *base) {
  int neutral = scrut_of(base) == SCRUT_NEUTRAL;
  switch (head->op) {
  case OP_NAT: /* R27: a 0-ary base former has no path structure */
  case OP_FLAG:
  case OP_UNIT:
  case OP_BOOL:
  case OP_U32:
  case OP_U64:
  case OP_FIELD_ID:
  case OP_HASH_ID:
  case OP_PROOF:
  case OP_PK:
  case OP_SK:
  case OP_BK:
  case OP_CT:
  case OP_ABORT:
  case OP_PROMPT:
  case OP_GENOME:
  case OP_FITNESS:
  case OP_SEED:
  case OP_GOV_PROOF:
  case OP_GOV_REFUSAL:
    return base;
  case OP_FIN:
  case OP_KMAP:
  case OP_NONZERO:
  case OP_ADD_FITS:
  case OP_MUL_FITS:
  case OP_BYTES:
  case OP_SLICE_FITS:
  case OP_F:
  case OP_DIGEST:
  case OP_ROOT:
  case OP_LOG:
  case OP_INCLUSION:
  case OP_CONSISTENCY:
  case OP_SHARE:
  case OP_MAC_KEY:
  case OP_TRIPLE:
  case OP_MODEL: {
    const Value *at0 = line_at(m, line, val_iend(m, 0));
    uint32_t level = TRANSP_CONV_BASE + (m->depth + 1u) * 2048u;
    if (at0 == NULL)
      return NULL;
    if (conv_values(m, level, head, at0))
      return base;
    if (m->diag != NULL && m->diag->set)
      return NULL;
    break;
  }
  case OP_STMT:
    if (neutral)
      break;
    if (!val_is(base, OP_STMT_VAL) || base->argc != 2u)
      return not_typed(m);
    {
      const Value *end = line_former(m, line_at(m, line, val_iend(m, 1)), VAL_OP);
      if (end == NULL)
        return NULL;
      if (!val_is(end, OP_STMT) || end->argc != 1u)
        return not_typed(m);
      return make(m, VAL_OP, OP_STMT_VAL, 0, 2, end->args[0], transp_part(m, line, 0, phi, base->args[1]), NULL);
    }
  case OP_ZK_WITNESS:
    if (neutral)
      break;
    if (!val_is(base, OP_WITNESS_VAL) || base->argc != 2u)
      return not_typed(m);
    {
      const Value *end = line_former(m, line_at(m, line, val_iend(m, 1)), VAL_OP);
      if (end == NULL)
        return NULL;
      if (!val_is(end, OP_ZK_WITNESS) || end->argc != 1u)
        return not_typed(m);
      return make(m, VAL_OP, OP_WITNESS_VAL, 0, 2, end->args[0], transp_part(m, line, 0, phi, base->args[1]), NULL);
    }
  case OP_PROD:
    if (neutral)
      break;
    if (!val_is(base, OP_PAIR))
      return not_typed(m);
    return make(m, VAL_OP, OP_PAIR, 0, 2, transp_part(m, line, 0, phi, base->args[0]), transp_part(m, line, 1, phi, base->args[1]), NULL);
  case OP_SUM:
    if (neutral)
      break;
    if (!val_is(base, OP_INL) && !val_is(base, OP_INR))
      return not_typed(m);
    return make(m, VAL_OP, base->op, 0, 1, transp_part(m, line, val_is(base, OP_INL) ? 0u : 1u, phi, base->args[0]), NULL, NULL);
  case OP_OPTION:
    if (neutral)
      break;
    if (val_is(base, OP_NONE))
      return base;
    if (!val_is(base, OP_SOME))
      return not_typed(m);
    return make(m, VAL_OP, OP_SOME, 0, 1, transp_part(m, line, 0, phi, base->args[0]), NULL, NULL);
  case OP_LIST:
    if (neutral)
      break;
    return transp_list(m, line, phi, base);
  case OP_FAMILY:
    /* Indexed fibres and sibling sorts need their own field lines. Keep
       the transport neutral until those reductions are implemented. */
    if (head->inst < m->family_count && (m->families[head->inst].index_count > 0u || m->families[head->inst].block_count > 1u))
      break;
    /* S4 item 6 (R7 (a)): a family with no parameters is the same type at
       each point of the line by its form (not by regularity), so the base
       stays, also a neutral base or a formal hcomp. */
    if (head->inst < m->family_count && m->families[head->inst].param_count == 0u)
      return base;
    if (neutral)
      break;
    return transp_family(m, line, phi, base);
  case OP_GLUE:
    return transp_glue(m, line, phi, base);
  case OP_INTERVAL:
  case OP_UNIT_VAL:
  case OP_FLAG_YES:
  case OP_FLAG_NO:
  case OP_PAIR:
  case OP_INL:
  case OP_INR:
  case OP_NONE:
  case OP_SOME:
  case OP_NIL:
  case OP_CONS:
  case OP_PACK:
  case OP_CTOR:
  case OP_FIRST:
  case OP_SECOND:
  case OP_EITHER:
  case OP_OPTION_ELIM:
  case OP_ELIM:
  case OP_PURE:
  case OP_MAP:
  case OP_BIND:
  case OP_FOLD_NAT:
  case OP_FOLD_LIST:
  case OP_FOLD_FAMILY:
  case OP_UNFOLD:
  case OP_FILTER:
  case OP_WITNESS:
  case OP_PAYLOAD:
  case OP_NAT_ADD:
  case OP_NAT_SUB:
  case OP_NAT_EQ:
  case OP_NAT_LE:
  case OP_FLAG_IF:
  case OP_NAT_DIV:
  case OP_NAT_MOD:
  case OP_FM_LEN:
  case OP_PROJ:
  case OP_KMAP_OF:
  case OP_KMAP_GET:
  case OP_KMAP_SET:
  case OP_TRANSP:
  case OP_SYSTEM:
  case OP_HCOMP:
  case OP_FIN_ADD:
  case OP_FIN_NEG:
  case OP_FIN_CASE:
  case OP_GLUE_ELEM:
  case OP_UNGLUE:
  case OP_NONZERO_OF:
  case OP_NONZERO_VALUE:
  case OP_FITS:
  case OP_ADD_FITS_OF:
  case OP_MUL_FITS_OF:
  case OP_NAT_MUL:
  case OP_TRUE:
  case OP_FALSE:
  case OP_BOOL_IF:
  case OP_BOOL_NOT:
  case OP_BOOL_AND:
  case OP_BOOL_OR:
  case OP_BOOL_XOR:
  case OP_BOOL_EQ:
  case OP_U32_ADD:
  case OP_U32_MUL:
  case OP_U32_SUB:
  case OP_U32_DIV:
  case OP_U32_MOD:
  case OP_U32_EQ:
  case OP_U32_LE:
  case OP_U32_LT:
  case OP_U32_TO_U64:
  case OP_U64_TO_U32:
  case OP_U64_ADD:
  case OP_U64_MUL:
  case OP_U64_SUB:
  case OP_U64_DIV:
  case OP_U64_MOD:
  case OP_U64_EQ:
  case OP_U64_LE:
  case OP_U64_LT:
  case OP_BYTES_VAL:
  case OP_BYTES_ZERO:
  case OP_BYTES_EQ:
  case OP_BYTES_CONCAT:
  case OP_BYTES_AT:
  case OP_SLICE_FITS_OF:
  case OP_BYTES_SLICE:
  case OP_FIN_TO_U64:
  case OP_FIN_OF:
  case OP_FIN_EQ:
  case OP_FIN_LT:
  case OP_FIELD_BN254:
  case OP_FIELD_GOLDILOCKS:
  case OP_F_VAL:
  case OP_F_ZERO:
  case OP_F_ONE:
  case OP_F_ADD:
  case OP_F_SUB:
  case OP_F_MUL:
  case OP_F_NEG:
  case OP_F_INV:
  case OP_F_EQ:
  case OP_F_FROM_U64:
  case OP_F_FROM_BYTES:
  case OP_F_TO_BYTES:
  case OP_HASH_SHA256:
  case OP_HASH_POSEIDON2:
  case OP_DIGEST_VAL:
  case OP_ROOT_VAL:
  case OP_LOG_VAL:
  case OP_INCLUSION_VAL:
  case OP_CONSISTENCY_VAL:
  case OP_DIGEST_OF:
  case OP_DIGEST_BYTES:
  case OP_DIGEST_EQ:
  case OP_ROOT_OF:
  case OP_ROOT_BYTES:
  case OP_ROOT_EQ:
  case OP_HASH_LEAF:
  case OP_HASH_NODE:
  case OP_LOG_EMPTY:
  case OP_LOG_SIZE:
  case OP_LOG_APPEND:
  case OP_LOG_ROOT:
  case OP_VERIFY_INCLUSION:
  case OP_VERIFY_CONSISTENCY:
  case OP_STMT_VAL:
  case OP_STMT_PUB:
  case OP_WITNESS_VAL:
  case OP_WITNESS_GET:
  case OP_PROOF_VAL:
  case OP_PROOF_BYTES:
  case OP_PROOF_FROM_BYTES:
  case OP_PROOF_EQ:
  case OP_ZK_PROVE:
  case OP_ZK_VERIFY:
  case OP_SK_VAL:
  case OP_PK_VAL:
  case OP_BK_VAL:
  case OP_CT_VAL:
  case OP_FHE_SK:
  case OP_FHE_PK:
  case OP_FHE_BK:
  case OP_FHE_ENCRYPT:
  case OP_FHE_DECRYPT:
  case OP_FHE_NOT:
  case OP_FHE_AND:
  case OP_FHE_OR:
  case OP_FHE_XOR:
  case OP_FHE_MUX:
  case OP_ABORT_VAL:
  case OP_MAC_KEY_VAL:
  case OP_SHARE_VAL:
  case OP_TRIPLE_VAL:
  case OP_MPC_MAC_KEY:
  case OP_MPC_TRIPLE:
  case OP_MPC_SHARE:
  case OP_MPC_ADD:
  case OP_MPC_SUB:
  case OP_MPC_SCALE:
  case OP_MPC_MUL:
  case OP_MPC_CORRUPT:
  case OP_MPC_OPEN:
  case OP_MODEL_VAL:
  case OP_PROMPT_VAL:
  case OP_GENOME_VAL:
  case OP_FITNESS_VAL:
  case OP_SEED_VAL:
  case OP_GOV_PROOF_VAL:
  case OP_GOV_REFUSAL_VAL:
  case OP_MK_MODEL:
  case OP_MK_PROMPT:
  case OP_PROMPT_BYTES:
  case OP_MK_GENOME:
  case OP_GENOME_BYTES:
  case OP_GENOME_NAME:
  case OP_SEED_FROM_ROOT:
  case OP_INFER:
  case OP_SCORE:
  case OP_GOV_SELECT:
  case OP_GOV_CROSSOVER:
  case OP_GOV_MUTATE:
  case OP_GOV_EVOLVE:
  case OP_GOV_PROVE:
  case OP_GOV_VERIFY:
  case OP_AMEND:
    return internal(m, "a transport along a line that is not a type");
  }
  return transp_stuck(m, line, phi, base);
}

/* Rule 6: L(i) = Sigma (x : A i) (B i x). The base goes through its
   projections, so a neutral base moves too. */
static const Value *transp_sigma(Machine *m, const Value *line, const Value *phi, const Value *base) {
  const Value *one[1];
  const Value *u;
  const Value *v;
  one[0] = base;
  u = reduce_part(m, OP_WITNESS, one, 1, OP_PACK, 0);
  v = reduce_part(m, OP_PAYLOAD, one, 1, OP_PACK, 1);
  return make(m, VAL_OP, OP_PACK, 0, 2, sigma_up(m, line, phi, u, val_iend(m, 1)), transp(m, kan_closure(m, VAL_PLAM, CLOS_SIGMA_COD, 0, 3, line, phi, u), phi, v), NULL);
}

/* transp L phi a, the rules in order. */
static const Value *transp(Machine *m, const Value *line, const Value *phi, const Value *base) {
  const Value *face;
  const Value *head;
  if (line == NULL || phi == NULL || base == NULL || !spend(m, 1))
    return NULL;
  face = face_norm(m, phi);
  if (face == NULL)
    return NULL;
  /* Rule 1: phi is true. */
  if (ival_is_end(face, 1))
    return base;
  head = line_head(m, line);
  if (head == NULL)
    return NULL;
  switch (head->kind) {
  case VAL_UNIV: /* rule 2 */
    return base;
  case VAL_OP: /* rules 3, 4, 8 */
    return transp_data(m, head, line, face, base);
  case VAL_PI: /* rule 5 */
    return kan_closure(m, VAL_LAM, CLOS_TRANSP_PI, 0, 3, line, face, base);
  case VAL_SIGMA: /* rule 6 */
    return transp_sigma(m, line, face, base);
  case VAL_NAT:
  case VAL_LAM:
  case VAL_PLAM:
  case VAL_IVAL:
    return internal(m, "a transport along a line that is not a type");
  case VAL_PATHP: /* rule 7 */
    return kan_closure(m, VAL_PLAM, CLOS_TRANSP_PATHP, 0, 3, line, face, base);
  case VAL_VAR:
  case VAL_APP:
  case VAL_STUCK:
  case VAL_PAPP:
    break;
  }
  /* Rule 9: a neutral line. */
  return transp_stuck(m, line, face, base);
}

const Value *val_transp(Machine *m, const Value *line, const Value *phi, const Value *base) {
  return transp(m, line, phi, base);
}

/* hcomp, comp and hfill. A system is a
   VAL_OP OP_SYSTEM with the arguments key0, branch0, key1, branch1, ...;
   each branch is a PLAM over the tube variable. */

/* Normalize face keys and discard unreachable branches before applying
   constructor projections or comparing generated systems. */
static const Value *system_value(Machine *m, const Value *const *args, uint32_t argc) {
  const Value **live;
  const Value *key;
  uint32_t k;
  uint32_t n = 0;
  live = arena_alloc(m->arena, ((size_t)argc + 1u) * sizeof *live);
  if (live == NULL)
    return oom(m);
  for (k = 0; k + 1u < argc; k += 2u) {
    key = face_norm(m, args[k]);
    if (key == NULL)
      return NULL;
    if (!ival_is_end(key, 0)) {
      live[n++] = key;
      live[n++] = args[k + 1u];
    }
  }
  return val_op(m, VAL_OP, OP_SYSTEM, 0, 0, live, n);
}

/* SYS with each branch b replaced by the closure TAG of b and the EXTRA
   values X, Y, Z. The keys do not change. */
static const Value *sys_map(Machine *m, const Value *sys, ClosTag tag, uint32_t field, uint32_t extra, const Value *x, const Value *y, const Value *z) {
  const Value **args;
  uint32_t k;
  if (sys == NULL)
    return NULL;
  args = arena_alloc(m->arena, ((size_t)sys->argc + 1u) * sizeof *args);
  if (args == NULL)
    return oom(m);
  for (k = 0; k + 1u < sys->argc; k += 2u) {
    args[k] = sys->args[k];
    args[k + 1u] = kan_closure4(m, VAL_PLAM, tag, field, extra + 1u, sys->args[k + 1u], x, y, z);
  }
  return system_value(m, args, sys->argc);
}

/* SYS with one more branch KEY -> BRANCH. */
static const Value *sys_add(Machine *m, const Value *sys, const Value *key, const Value *branch) {
  const Value **args;
  uint32_t k;
  if (sys == NULL)
    return NULL;
  args = arena_alloc(m->arena, ((size_t)sys->argc + 2u) * sizeof *args);
  if (args == NULL)
    return oom(m);
  for (k = 0; k < sys->argc; k++)
    args[k] = sys->args[k];
  args[sys->argc] = key;
  args[sys->argc + 1u] = branch;
  return system_value(m, args, sys->argc + 2u);
}

static const Value *constant_line(Machine *m, const Value *v) {
  return kan_closure(m, VAL_PLAM, CLOS_CONST, 0, 1, v, NULL, NULL);
}

static const Value *hcomp_stuck(Machine *m, const Value *ty, const Value *phi, const Value *sys, const Value *base) {
  const Value *args[4];
  args[0] = ty;
  args[1] = phi;
  args[2] = sys;
  args[3] = base;
  return val_op(m, VAL_STUCK, OP_HCOMP, 0, 0, args, 4);
}

/* 1 when TY is a domain family with a path constructor (a HIT). */
static int hit_type(const Machine *m, const Value *ty) {
  const FamilyInfo *f;
  uint32_t k;
  if (!val_is(ty, OP_FAMILY) || ty->inst >= m->family_count)
    return 0;
  f = &m->families[ty->inst];
  for (k = 0; k < f->ctor_count; k++)
    if (f->first_ctor + k < m->ctor_count && m->ctors[f->first_ctor + k].interval_count > 0u)
      return 1;
  return 0;
}

/* hcomp at a HIT with no true key (S4 R3 (a)): a canonical value, never
   VAL_STUCK (conv_loop rejects VAL_OP against VAL_STUCK). There is no
   regularity, so this holds also at i0 and with a neutral base. */
static const Value *hcomp_formal(Machine *m, const Value *ty, const Value *phi, const Value *sys, const Value *base) {
  const Value *args[4];
  args[0] = ty;
  args[1] = phi;
  args[2] = sys;
  args[3] = base;
  return val_op(m, VAL_OP, OP_HCOMP, 0, 0, args, 4);
}

/* fun (k : I) => fold (p @ k) for the path field FIELD of the constructor
   value X (S4 item 14). The ends of p are the fields ENDS of X. The
   closure reads the cases from a stuck fold of X. */
static const Value *fold_path_field(Machine *m, uint32_t family, const Value *const *cases, uint32_t ncases, const Value *x, uint32_t field) {
  const FieldInfo *f = &m->ctors[x->inst].fields[field];
  uint32_t p = m->families[family].param_count;
  return kan_closure4(m, VAL_PLAM, CLOS_FOLD_PATH, field_sort(f, family), 4u, x->args[p + field], x->args[p + f->ends[0]], x->args[p + f->ends[1]], stuck_fold(m, family, cases, ncases, x));
}

/* fold (hcomp F phi u u0) = hcomp RES phi (fun i => [ k -> fold (u i) ])
   (fold u0). CASES holds NCASES cases, then RES. The branches read the
   cases from a stuck fold of X (CLOS_SYS_FOLD). */
static const Value *fold_hcomp(Machine *m, uint32_t family, const Value *const *cases, uint32_t ncases, const Value *x) {
  const Value *pack = stuck_fold(m, family, cases, ncases, x);
  const Value *sys = pack == NULL ? NULL : sys_map(m, x->args[2], CLOS_SYS_FOLD, family, 1, pack, NULL, NULL);
  const Value *base = sys == NULL ? NULL : fold_family(m, family, cases, ncases, x->args[3]);
  return base == NULL ? NULL : hcomp(m, fold_res(m, family, cases, ncases), x->args[1], sys, base);
}

/* The index of the branch of SYS under the first true (i1) key, or
   sys->argc when no key is true. hcomp and Glue use this search. */
static uint32_t true_branch(Machine *m, const Value *sys) {
  uint32_t k;
  for (k = 0; k + 1u < sys->argc; k += 2u)
    if (ival_is_end(face_norm(m, sys->args[k]), 1))
      return k + 1u;
  return sys->argc;
}

/* phi is true, so the join of the keys is true and one key is i1: the
   result is its branch at i1. */
static const Value *hcomp_true(Machine *m, const Value *ty, const Value *phi, const Value *sys, const Value *base) {
  uint32_t k = true_branch(m, sys);
  if (k < sys->argc)
    return closure_apply(m, sys->args[k], val_iend(m, 1));
  return hit_type(m, ty) ? hcomp_formal(m, ty, phi, sys, base) : hcomp_stuck(m, ty, phi, sys, base);
}

/* The type of the argument FIELD of the constructor value V in the data
   type TY, or NULL. */
static const Value *data_field_type(const Value *ty, const Value *v, uint32_t field) {
  if (val_is(v, OP_PAIR) && val_is(ty, OP_PROD) && field < 2u)
    return ty->args[field];
  if ((val_is(v, OP_INL) && val_is(ty, OP_SUM)) || (val_is(v, OP_SOME) && val_is(ty, OP_OPTION)) || (val_is(v, OP_CONS) && val_is(ty, OP_LIST) && field == 0u))
    return ty->args[0];
  if (val_is(v, OP_INR) && val_is(ty, OP_SUM))
    return ty->args[1];
  return val_is(v, OP_CONS) && val_is(ty, OP_LIST) ? ty : NULL;
}

/* 1 when the branch B at a fresh i has the head of V: the same literal or
   the same constructor (the K10 head test). */
static int same_head_at(Machine *m, const Value *b, const Value *v) {
  const Value *x = closure_apply(m, b, fresh_ivar(m));
  if (x == NULL)
    return 0;
  if (v->kind == VAL_NAT)
    return x->kind == VAL_NAT && x->nat == v->nat;
  if (val_is(v, OP_BYTES_VAL)) /* U2c: a bytes literal is one head */
    return bytes_ok(x) && bytes_ok(v) && bytes_same(x, v);
  if (val_is(v, OP_F_VAL)) /* U2d: a field literal is one head */
    return f_val_ok(x) && f_val_ok(v) && f_val_same(x, v);
  if (val_is(v, OP_DIGEST_VAL)) /* U3: a digest literal is one head */
    return rec_digest_ok(x, OP_DIGEST_VAL) && rec_digest_ok(v, OP_DIGEST_VAL) && rec_digest_same(x, v);
  if (val_is(v, OP_ROOT_VAL)) /* U3: a root literal is one head */
    return rec_digest_ok(x, OP_ROOT_VAL) && rec_digest_ok(v, OP_ROOT_VAL) && rec_digest_same(x, v);
  if (val_is(v, OP_LOG_VAL)) /* U3: a log literal is one head */
    return rec_log_ok(x) && rec_log_ok(v) && rec_log_same(x, v);
  if (val_is(v, OP_PROOF_VAL)) /* U4: a proof literal is one head */
    return zk_proof_ok(x) && zk_proof_ok(v) && zk_proof_same(x, v);
  return x->kind == VAL_OP && x->op == v->op && x->inst == v->inst && x->argc == v->argc;
}

/* A data type (R4 (a)): each live branch at a fresh i has the head of u0.
   A literal or a nullary constructor gives u0; a constructor with
   arguments goes into them. A neutral u0, a domain family and a head
   mismatch are stuck. */
static const Value *hcomp_data(Machine *m, const Value *ty, const Value *phi, const Value *sys, const Value *base) {
  const Value **args;
  const Value *field;
  uint32_t k;
  if (hit_type(m, ty))
    return hcomp_formal(m, ty, phi, sys, base);
  if (val_is(ty, OP_FAMILY) || scrut_of(base) == SCRUT_NEUTRAL || (base->kind != VAL_NAT && base->kind != VAL_OP))
    return hcomp_stuck(m, ty, phi, sys, base);
  for (k = 0; k + 1u < sys->argc; k += 2u)
    if (!ival_is_end(face_norm(m, sys->args[k]), 0) && !same_head_at(m, sys->args[k + 1u], base))
      return hcomp_stuck(m, ty, phi, sys, base);
  if (base->kind != VAL_OP || base->argc == 0u || val_is(base, OP_BYTES_VAL) || val_is(base, OP_F_VAL) || val_is(base, OP_DIGEST_VAL) || val_is(base, OP_ROOT_VAL) || val_is(base, OP_LOG_VAL) || val_is(base, OP_PROOF_VAL)) /* R27: a literal is the base */
    return base;
  args = arena_alloc(m->arena, ((size_t)base->argc + 1u) * sizeof *args);
  if (args == NULL)
    return oom(m);
  for (k = 0; k < base->argc; k++) {
    field = data_field_type(ty, base, k);
    if (field == NULL || field->kind == VAL_UNIV)
      return hcomp_stuck(m, ty, phi, sys, base);
    args[k] = hcomp(m, field, phi, sys_map(m, sys, CLOS_SYS_ARG, k, 0, NULL, NULL, NULL), base->args[k]);
    if (args[k] == NULL)
      return NULL;
  }
  return val_op(m, VAL_OP, base->op, base->inst, base->field, args, base->argc);
}

/* Sigma: the first part is an hcomp in A; the second part is a comp along
   i |-> B (the hfill of the first part at i). */
static const Value *hcomp_sigma(Machine *m, const Value *ty, const Value *phi, const Value *sys, const Value *base) {
  const Value *w;
  const Value *cod;
  const Value *u = sigma_part(m, base, 0);
  const Value *v = sigma_part(m, base, 1);
  const Value *first = sys_map(m, sys, CLOS_SYS_SIGMA, 0, 0, NULL, NULL, NULL);
  const Value *second = sys_map(m, sys, CLOS_SYS_SIGMA, 1, 0, NULL, NULL, NULL);
  if (ty->dom->kind == VAL_UNIV)
    return hcomp_stuck(m, ty, phi, sys, base);
  w = hcomp(m, ty->dom, phi, first, u);
  cod = w == NULL ? NULL : closure_apply(m, ty, w);
  if (cod == NULL)
    return NULL;
  if (cod->kind == VAL_UNIV)
    return hcomp_stuck(m, ty, phi, sys, base);
  return make(m, VAL_OP, OP_PACK, 0, 2, w, comp(m, kan_closure4(m, VAL_PLAM, CLOS_SIGMA_FILL_COD, 0, 4, ty, phi, first, u), phi, second, v), NULL);
}

/* PathP at j: hcomp (A j) (phi \/ ~j \/ j) [sys @ j, ~j -> a, j -> b]
   (u0 @ j), with a and b the ends of the path type. */
static const Value *hcomp_pathp_at(Machine *m, const Value *ty, const Value *phi, const Value *sys, const Value *base, const Value *j) {
  const Value *a = ty->args[0];
  const Value *b = ty->args[1];
  const Value *at = closure_apply(m, ty, j);
  const Value *nj = ival_neg(m, j);
  const Value *s;
  if (at == NULL)
    return NULL;
  if (at->kind == VAL_UNIV)
    return path_apply(m, hcomp_stuck(m, ty, phi, sys, base), j, a, b);
  s = sys_add(m, sys_add(m, sys_map(m, sys, CLOS_SYS_PAPP, 0, 3, j, a, b), nj, constant_line(m, a)), j, constant_line(m, b));
  return hcomp(m, at, ival_join(m, phi, ival_join(m, nj, j)), s, path_apply(m, base, j, a, b));
}

/* Rule 7 of transp at r: comp (fun i => L(i) at r) (phi \/ ~r \/ r)
   [phi -> p0 @ r, ~r -> the i0 end of L(i), r -> the i1 end of L(i)]
   (p0 @ r). */
static const Value *transp_pathp_at(Machine *m, const Value *line, const Value *phi, const Value *base, const Value *r) {
  const Value *t = line_former(m, line_at(m, line, val_iend(m, 0)), VAL_PATHP);
  const Value *end = line_former(m, line_at(m, line, val_iend(m, 1)), VAL_PATHP);
  const Value *at = end == NULL ? NULL : closure_apply(m, end, r);
  const Value *nr = ival_neg(m, r);
  const Value *p = t == NULL ? NULL : path_apply(m, base, r, t->args[0], t->args[1]);
  const Value *empty = val_op(m, VAL_OP, OP_SYSTEM, 0, 0, NULL, 0);
  const Value *s;
  if (at == NULL)
    return NULL;
  if (at->kind == VAL_UNIV)
    return path_apply(m, transp_stuck(m, line, phi, base), r, end->args[0], end->args[1]);
  s = sys_add(m, sys_add(m, sys_add(m, empty, phi, constant_line(m, p)), nr, kan_closure(m, VAL_PLAM, CLOS_PATHP_END, 0, 1, line, NULL, NULL)), r, kan_closure(m, VAL_PLAM, CLOS_PATHP_END, 1, 1, line, NULL, NULL));
  return comp(m, kan_closure(m, VAL_PLAM, CLOS_PATHP_LINE, 0, 2, line, r, NULL), ival_join(m, phi, ival_join(m, nr, r)), s, p);
}

/* hfill A phi sys u0 r = hcomp A (phi \/ ~r) [j |-> sys (r /\ j),
   ~r -> u0] u0. */
static const Value *hfill(Machine *m, const Value *ty, const Value *phi, const Value *sys, const Value *base, const Value *r) {
  const Value *nr = ival_neg(m, r);
  return hcomp(m, ty, ival_join(m, phi, nr), sys_add(m, sys_map(m, sys, CLOS_SYS_MEET, 0, 1, r, NULL, NULL), nr, constant_line(m, base)), base);
}

/* comp L phi sys u0 = hcomp L(i1) phi [i |-> transp (fun j => L (i \/ j))
   i (sys i)] (transp L i0 u0). */
static const Value *comp(Machine *m, const Value *line, const Value *phi, const Value *sys, const Value *base) {
  return hcomp(m, line_at(m, line, val_iend(m, 1)), phi, sys_map(m, sys, CLOS_COMP_BRANCH, 0, 1, line, NULL, NULL), transp(m, line, val_iend(m, 0), base));
}

/* hcomp A phi sys u0, the rules in order. */
static const Value *hcomp(Machine *m, const Value *ty, const Value *phi, const Value *sys, const Value *base) {
  const Value *face;
  if (ty == NULL || phi == NULL || sys == NULL || base == NULL || !spend(m, 1))
    return NULL;
  face = face_norm(m, phi);
  if (face == NULL)
    return NULL;
  /* In U a true key goes to hcomp_univ, so that its Glue makes the record
     that transp at Glue reads at an end. */
  if (ival_is_end(face, 1) && ty->kind != VAL_UNIV)
    return hcomp_true(m, ty, face, sys, base);
  switch (ty->kind) {
  case VAL_PI:
    return kan_closure4(m, VAL_LAM, CLOS_HCOMP_PI, 0, 4, ty, face, sys, base);
  case VAL_SIGMA:
    return hcomp_sigma(m, ty, face, sys, base);
  case VAL_PATHP:
    return kan_closure4(m, VAL_PLAM, CLOS_HCOMP_PATHP, 0, 4, ty, face, sys, base);
  case VAL_OP:
    if (val_is(ty, OP_GLUE) && ty->argc == 3u)
      return hcomp_glue(m, ty, face, sys, base);
    return hcomp_data(m, ty, face, sys, base);
  case VAL_UNIV:
    return hcomp_univ(m, face, sys, base);
  case VAL_NAT:
  case VAL_LAM:
  case VAL_PLAM:
  case VAL_IVAL:
    return internal(m, "an hcomp in a value that is not a type");
  case VAL_VAR:
  case VAL_APP:
  case VAL_STUCK:
  case VAL_PAPP:
    break;
  }
  return hcomp_stuck(m, ty, face, sys, base);
}

/* A constructor value (S4 R2 (a)). The boundary of a path constructor is
   over the parameters, the point fields and the interval fields, in that
   order: at a true face the value is the branch, else it is the OP_CTOR
   value. `loop i0` is `base`. A point constructor has no boundary. */
static const Value *reduce_ctor(Machine *m, uint32_t inst, uint32_t field, const Value *const *a, uint32_t n) {
  const Env *env = NULL;
  const Value *sys;
  uint32_t i;
  uint32_t k;
  if (inst >= m->ctor_count || m->ctors[inst].boundary == NULL)
    return val_op(m, VAL_OP, OP_CTOR, inst, field, a, n);
  for (i = 0; i < n; i++) {
    env = env_push(m, env, a[i]);
    if (env == NULL)
      return NULL;
  }
  sys = eval_core(m, env, m->ctors[inst].boundary);
  if (sys == NULL)
    return NULL;
  k = true_branch(m, sys);
  return k < sys->argc ? closure_apply(m, sys->args[k], val_iend(m, 1)) : val_op(m, VAL_OP, OP_CTOR, inst, field, a, n);
}

const Value *val_ctor(Machine *m, uint32_t inst, const Value *const *a, uint32_t n) {
  return reduce_ctor(m, inst, 0, a, n);
}

/* Glue. SYS is an OP_SYSTEM value as hcomp
   stores it. A Glue branch does not use its tube variable, so the branch
   at i1 is the branch at any point. */

/* The Glue operation OP over the N arguments A, with the face at index PHI
   normalized, as hcomp stores its face. */
static const Value *glue_op(Machine *m, ValKind kind, Op op, const Value *const *a, uint32_t n, uint32_t phi) {
  const Value *args[4];
  uint32_t i;
  for (i = 0; i < n && i < 4u; i++)
    args[i] = i == phi ? face_norm(m, a[i]) : a[i];
  return val_op(m, kind, op, 0, 0, args, i);
}

/* The branch of SYS under its first true key, at i1, in *OUT. 0 when no
   key is true. */
static int glue_true(Machine *m, const Value *sys, const Value **out) {
  uint32_t k = true_branch(m, sys);
  if (k >= sys->argc)
    return 0;
  *out = line_at(m, sys->args[k], val_iend(m, 1));
  return 1;
}

/* Glue A phi sys: a true key gives T, the witness of its branch pack T e.
   Else Glue is a type. */
static const Value *reduce_glue(Machine *m, const Value *const *a, uint32_t n) {
  const Value *branch = NULL;
  const Value *t;
  const Value *raw;
  Value *out;
  GlueRec *rec;
  if (!glue_true(m, a[2], &branch))
    return glue_op(m, VAL_OP, OP_GLUE, a, n, 1);
  /* Record after the branch eval, so a nested Glue does not win. The
     result is a fresh copy of T: glue_at finds a record by pointer, and a
     cached T can be the result of two Glue values. */
  t = sigma_part(m, branch, 0);
  raw = glue_op(m, VAL_OP, OP_GLUE, a, n, 1);
  if (t == NULL)
    return NULL;
  out = arena_alloc(m->arena, sizeof *out);
  rec = arena_alloc(m->arena, sizeof *rec);
  if (out == NULL || rec == NULL)
    return oom(m);
  *out = *t;
  rec->out = out;
  rec->raw = raw;
  rec->next = m->glue_recs;
  m->glue_recs = rec;
  return out;
}

/* glue sys a (args phi, sys, a): a true key gives t, its branch. Else glue
   is canonical. */
static const Value *reduce_glue_elem(Machine *m, const Value *const *a, uint32_t n) {
  const Value *branch = NULL;
  return glue_true(m, a[1], &branch) ? branch : glue_op(m, VAL_OP, OP_GLUE_ELEM, a, n, 0);
}

/* unglue A phi sys g. A true key gives witness e
   g, with e the payload of its branch pack T e. Test this first: its
   branch type may itself be Glue, with a glue constructor for g. Else
   unglue (glue sys a) is a, and a neutral g leaves unglue stuck. */
static const Value *reduce_unglue(Machine *m, const Value *const *a, uint32_t n) {
  const Value *branch = NULL;
  if (glue_true(m, a[2], &branch))
    return apply_value(m, sigma_part(m, sigma_part(m, branch, 1), 0), a[3]);
  if (val_is(a[3], OP_GLUE_ELEM) && a[3]->argc == 3u)
    return a[3]->args[2];
  return glue_op(m, VAL_STUCK, OP_UNGLUE, a, n, 1);
}

/* unglue G at the Glue type TY (args A, phi, sys), or NULL for a NULL G. */
static const Value *unglue_value(Machine *m, const Value *ty, const Value *g) {
  const Value *ua[4];
  if (g == NULL)
    return NULL;
  ua[0] = ty->args[0];
  ua[1] = ty->args[1];
  ua[2] = ty->args[2];
  ua[3] = g;
  return reduce_unglue(m, ua, 4);
}

/* X restricted to the Glue key KEY. For a glue element X (args phi, sys,
   a), this is the branch at i1 of a system key implied by KEY.
   Else X. There is no value-level face substitution: under KEY, u0 and
   the tubes of hcomp at Glue are glue elements, not T elements. */
static const Value *glue_restrict(Machine *m, const Value *x, const Value *key) {
  const Value *sys;
  uint32_t k;
  if (x == NULL || !val_is(x, OP_GLUE_ELEM) || x->argc != 3u)
    return x;
  sys = x->args[1];
  for (k = 0; k + 1u < sys->argc; k += 2u)
    if (face_implies(m, key, sys->args[k]))
      return line_at(m, sys->args[k + 1u], val_iend(m, 1));
  return x;
}

/* hcomp at Glue A phi sys (S3c item 11, CCHM): glue [phi_k -> hcomp T_k
   psi u u0] a1, with a1 = hcomp A (psi \/ phi) [psi -> unglue (u j), phi_k
   -> witness e_k (hfill T_k psi u u0 j)] (unglue u0). One branch for each
   key phi_k of the Glue system, as transp_glue. u and u0 are restricted
   to phi_k (glue_restrict) in the T_k parts. */
static const Value *hcomp_glue(Machine *m, const Value *ty, const Value *phi, const Value *sys, const Value *base) {
  const Value *gs = ty->args[2];
  const Value *sys_a = sys_map(m, sys, CLOS_SYS_UNGLUE, 0, 1, ty, NULL, NULL);
  const Value **sg;
  const Value *pack;
  const Value *sys_k;
  const Value *base_k;
  const Value *ga[3];
  uint32_t k;
  sg = arena_alloc(m->arena, ((size_t)gs->argc + 1u) * sizeof *sg);
  if (sg == NULL)
    return oom(m);
  for (k = 0; k + 1u < gs->argc; k += 2u) {
    pack = line_at(m, gs->args[k + 1u], val_iend(m, 1));
    sys_k = sys_map(m, sys, CLOS_SYS_RESTRICT, 0, 1, gs->args[k], NULL, NULL);
    base_k = glue_restrict(m, base, gs->args[k]);
    if (sys_k == NULL)
      return NULL;
    sys_a = sys_add(m, sys_a, gs->args[k], kan_closure4(m, VAL_PLAM, CLOS_GLUE_HFILL, 0, 4, pack, phi, sys_k, base_k));
    sg[k] = gs->args[k];
    sg[k + 1u] = constant_line(m, hcomp(m, sigma_part(m, pack, 0), phi, sys_k, base_k));
    if (sg[k + 1u] == NULL || sys_a == NULL)
      return NULL;
  }
  ga[0] = ty->args[1];
  ga[1] = system_value(m, sg, gs->argc);
  ga[2] = hcomp(m, ty->args[0], face_join(m, phi, ty->args[1]), sys_a, unglue_value(m, ty, base));
  if (ga[1] == NULL || ga[2] == NULL)
    return NULL;
  return reduce_glue_elem(m, ga, 3);
}

/* transp at Glue (S3b item 8, CCHM as cubicaltt compGlue). */

/* forall i. PHI, with i the variable at LEVEL: the conjunctions of the
   face PHI that have no literal of LEVEL. */
static const Value *ival_forall(Machine *m, const Value *phi, uint32_t level) {
  IConj *cs;
  uint32_t i;
  uint32_t j;
  uint32_t k = 0;
  int has;
  if (phi == NULL)
    return NULL;
  cs = arena_alloc(m->arena, ((size_t)phi->conj_count + 1u) * sizeof *cs);
  if (cs == NULL)
    return oom(m);
  for (i = 0; i < phi->conj_count; i++) {
    has = 0;
    for (j = 0; j < phi->conj[i].count; j++)
      has = has || (phi->conj[i].lits[j] >> 1u) == level;
    if (!has)
      cs[k++] = phi->conj[i];
  }
  return face_norm(m, ival_make(m, cs, k));
}

/* The interval term PHI with S in place of the variable at LEVEL. */
static const Value *ival_replace(Machine *m, const Value *phi, uint32_t level, const Value *s) {
  const Value *out = val_iend(m, 0);
  const Value *ns = ival_neg(m, s);
  const Value *t;
  uint32_t i;
  uint32_t j;
  uint32_t x;
  if (phi == NULL || ns == NULL)
    return NULL;
  for (i = 0; i < phi->conj_count && out != NULL; i++) {
    t = val_iend(m, 1);
    for (j = 0; j < phi->conj[i].count; j++) {
      x = phi->conj[i].lits[j];
      t = ival_meet(m, t, (x >> 1u) != level ? ival_lit(m, x) : (x & 1u) != 0 ? ns : s);
    }
    out = ival_join(m, out, t);
  }
  return out;
}

/* Substitution in a face also removes inconsistent conjunctions. */
static const Value *ival_subst(Machine *m, const Value *phi, uint32_t level, const Value *s) {
  return face_norm(m, ival_replace(m, phi, level, s));
}

static const Value *val_isubst(Machine *m, const Value *v, uint32_t level, const Value *s);

/* ENV with val_isubst on each value, in *OUT. Returns 0 on an error. */
static int env_isubst(Machine *m, const Env *env, uint32_t level, const Value *s, const Env **out) {
  const Value **vals;
  const Env *e;
  uint32_t n = 0;
  uint32_t i;
  for (e = env; e != NULL; e = e->next)
    n++;
  vals = arena_alloc(m->arena, ((size_t)n + 1u) * sizeof *vals);
  if (vals == NULL) {
    oom(m);
    return 0;
  }
  for (e = env, i = 0; e != NULL; e = e->next, i++) {
    vals[i] = val_isubst(m, e->value, level, s);
    if (vals[i] == NULL)
      return 0;
  }
  *out = NULL;
  for (i = n; i > 0; i--) {
    *out = env_push(m, *out, vals[i - 1u]);
    if (*out == NULL)
      return 0;
  }
  return 1;
}

/* V with S for the interval variable at LEVEL in each interval value,
   argument and closure env (glue_at, S4a). Nothing reduces: a system only
   drops its false keys. A NULL part (a PAPP end) stays NULL. */
static const Value *val_isubst(Machine *m, const Value *v, uint32_t level, const Value *s) {
  const Value **args;
  const Value *r = v;
  Value *out;
  uint32_t i;
  if (v == NULL || !spend(m, 1) || !enter(m))
    return NULL;
  switch (v->kind) {
  case VAL_IVAL:
    r = ival_replace(m, v, level, s);
    break;
  case VAL_UNIV:
  case VAL_NAT:
  case VAL_VAR:
    break;
  case VAL_OP:
  case VAL_STUCK:
  case VAL_LAM:
  case VAL_PLAM:
  case VAL_PI:
  case VAL_SIGMA:
  case VAL_PATHP:
  case VAL_APP:
  case VAL_PAPP:
    args = arena_alloc(m->arena, ((size_t)v->argc + 1u) * sizeof *args);
    out = arena_alloc(m->arena, sizeof *out);
    if (args == NULL || out == NULL) {
      m->depth--;
      return oom(m);
    }
    *out = *v;
    out->args = args;
    r = out;
    for (i = 0; i < v->argc && r != NULL; i++) {
      args[i] = v->args[i] == NULL ? NULL : val_isubst(m, v->args[i], level, s);
      r = v->args[i] != NULL && args[i] == NULL ? NULL : r;
    }
    out->dom = r == NULL || v->dom == NULL ? v->dom : val_isubst(m, v->dom, level, s);
    out->arg = r == NULL || v->arg == NULL ? v->arg : val_isubst(m, v->arg, level, s);
    r = (v->dom != NULL && out->dom == NULL) || (v->arg != NULL && out->arg == NULL) ? NULL : r;
    if (r != NULL && v->env != NULL && !env_isubst(m, v->env, level, s, &out->env))
      r = NULL;
    if (r != NULL && v->kind == VAL_OP && v->op == OP_SYSTEM)
      r = system_value(m, args, v->argc);
    break;
  }
  m->depth--;
  return r;
}


/* The OP_GLUE value of the Glue line L at R. A true key reduces Glue to T,
   so then the record that reduce_glue makes gives A, phi and sys. */
static const Value *glue_at(Machine *m, const Value *line, const Value *r) {
  const GlueRec *h0 = m->glue_recs;
  const GlueRec *rec;
  const Value *t;
  const Value *fv;
  t = line_at(m, line, r);
  if (t == NULL)
    return NULL;
  /* Only the records of this evaluation, newest first. A reduced branch
     type can itself be Glue: the newest record for T is the outermost
     Glue that reduced to T, and it takes priority over the Glue metadata
     of T. A nested glue_at adds records but does not remove them. */
  for (rec = m->glue_recs; rec != NULL && rec != h0; rec = rec->next)
    if (rec->out == t && rec->raw != NULL)
      return rec->raw;
  if (val_is(t, OP_GLUE) && t->argc == 3u)
    return t;
  fv = fresh_ivar(m);
  t = fv == NULL ? NULL : line_at(m, line, fv);
  if (t == NULL)
    return NULL;
  if (!val_is(t, OP_GLUE) || t->argc != 3u)
    return internal(m, "a line that changes its type former");
  return val_isubst(m, t, fv->conj[0].lits[0] >> 1u, r);
}

/* The branch pack T e of the Glue line L at S whose key is KEYF at S. KEYF
   is a key at the fresh LEVEL. The system drops a false key, so a branch
   is found by its key, not by its index. */
static const Value *glue_branch_at(Machine *m, const Value *line, const Value *keyf, uint32_t level, const Value *s) {
  const Value *g = glue_at(m, line, s);
  const Value *want = ival_subst(m, keyf, level, s);
  const Value *sys;
  uint32_t k;
  if (g == NULL || want == NULL)
    return NULL;
  sys = g->args[2];
  for (k = 0; k + 1u < sys->argc; k += 2u)
    if (ival_equal(sys->args[k], want))
      return line_at(m, sys->args[k + 1u], val_iend(m, 1));
  return internal(m, "a Glue branch that changes its face");
}

/* The value of the domain library def NAME (the global lookup of R3 (a)). */
static const Value *domain_def(Machine *m, const char *name) {
  uint32_t i;
  for (i = 0; i < m->def_count; i++)
    if (m->defs[i].name != NULL && strcmp(m->defs[i].name, name) == 0)
      return def_value(m, i);
  return internal(m, "a Kan rule that needs a domain library def that is not there");
}

/* fiber T A f y of the domain library. */
static const Value *fiber_type(Machine *m, const Value *t, const Value *a, const Value *f, const Value *y) {
  return apply_value(m, apply_value(m, apply_value(m, apply_value(m, domain_def(m, "fiber"), t), a), f), y);
}

/* hcomp in the universe (S3c item 12, CCHM): hcomp (Type 0) psi [k -> A j]
   A0 = Glue A0 psi [k -> pack (A i1) e], with e = lineToEquiv (fun j => A
   (~j)) = transp (fun j => Equiv (A i1) (A (~j))) i0 (idEquiv (A i1)). A
   key that is i0 has no branch. */
static const Value *hcomp_univ(Machine *m, const Value *phi, const Value *sys, const Value *base) {
  const Value **sg;
  const Value *t1;
  const Value *e;
  const Value *ga[3];
  uint32_t k;
  uint32_t n = 0;
  sg = arena_alloc(m->arena, ((size_t)sys->argc + 1u) * sizeof *sg);
  if (sg == NULL)
    return oom(m);
  for (k = 0; k + 1u < sys->argc; k += 2u)
    if (!ival_is_end(face_norm(m, sys->args[k]), 0)) {
      t1 = closure_apply(m, sys->args[k + 1u], val_iend(m, 1));
      e = t1 == NULL ? NULL : transp(m, kan_closure(m, VAL_PLAM, CLOS_EQUIV_LINE, 0, 2, sys->args[k + 1u], t1, NULL), val_iend(m, 0), apply_value(m, domain_def(m, "idEquiv"), t1));
      sg[n] = sys->args[k];
      sg[n + 1u] = e == NULL ? NULL : constant_line(m, make(m, VAL_OP, OP_PACK, 0, 2, t1, e, NULL));
      if (sg[n + 1u] == NULL)
        return NULL;
      n += 2u;
    }
  ga[0] = base;
  ga[1] = phi;
  ga[2] = system_value(m, sg, n);
  if (ga[2] == NULL)
    return NULL;
  return reduce_glue(m, ga, 3);
}

/* transp L psi u0 with L(i) = Glue (A i) (phi i) sys(i). Branch k has the
   key key_k and delta_k = forall i. key_k. The result is glue [key_l(i1)
   -> t1_l] a1, with t1_l and w_l from the fiber extension of branch l at
   i1, and a1 = hcomp (A i1) (phi i1 \/ psi) [key_l(i1) -> w_l @ ~j, psi ->
   a1'] a1'. */
static const Value *transp_glue(Machine *m, const Value *line, const Value *psi, const Value *u0) {
  const Value *fv = fresh_ivar(m);
  const Value *gf;
  const Value *g0;
  const Value *g1;
  const Value *gs;
  const Value *s1;
  const Value **dks;
  const Value **sg;
  const Value *ua[4];
  const Value *ga[3];
  const Value *empty = val_op(m, VAL_OP, OP_SYSTEM, 0, 0, NULL, 0);
  const Value *delta = val_iend(m, 0);
  const Value *a0;
  const Value *a1p;
  const Value *a1;
  const Value *sys_a;
  const Value *sys_r;
  const Value *sys_f;
  const Value *b;
  const Value *e;
  const Value *f;
  const Value *cl;
  const Value *center;
  const Value *contr;
  const Value *refl;
  const Value *ext;
  const Value *t1;
  const Value *fill;
  const Value *cover;
  uint32_t level;
  uint32_t k;
  uint32_t l;
  if (fv == NULL || empty == NULL)
    return NULL;
  level = fv->conj[0].lits[0] >> 1u;
  gf = glue_at(m, line, fv);
  g0 = gf == NULL ? NULL : glue_at(m, line, val_iend(m, 0));
  g1 = g0 == NULL ? NULL : glue_at(m, line, val_iend(m, 1));
  if (g1 == NULL)
    return NULL;
  gs = gf->args[2];
  s1 = g1->args[2];
  dks = arena_alloc(m->arena, ((size_t)gs->argc + 1u) * sizeof *dks);
  sg = arena_alloc(m->arena, ((size_t)s1->argc + 1u) * sizeof *sg);
  if (dks == NULL || sg == NULL)
    return oom(m);
  /* a0 = unglue u0 at i0. */
  ua[0] = g0->args[0];
  ua[1] = g0->args[1];
  ua[2] = g0->args[2];
  ua[3] = u0;
  a0 = reduce_unglue(m, ua, 4);
  /* a1' = comp A (psi \/ delta) [psi -> a0, delta_k -> witness (e_k i)
     (fill_k i)] a0. No regularity, so the psi branch stays. Each T fill
     needs the branch of u0 on delta_k, rather than its glue constructor. */
  sys_a = sys_add(m, empty, psi, constant_line(m, a0));
  for (k = 0; k + 1u < gs->argc; k += 2u) {
    dks[k] = ival_forall(m, gs->args[k], level);
    if (dks[k] == NULL)
      return NULL;
    delta = face_join(m, delta, dks[k]);
    if (!ival_is_end(dks[k], 0))
      sys_a = sys_add(m, sys_a, dks[k], kan_closure4(m, VAL_PLAM, CLOS_GLUE_FILL, level, 4, line, gs->args[k], psi, glue_restrict(m, u0, dks[k])));
  }
  cover = face_join(m, psi, delta);
  a1p = comp(m, kan_closure(m, VAL_PLAM, CLOS_GLUE_BASE, 0, 1, line, NULL, NULL), cover, sys_a, a0);
  if (a1p == NULL || cover == NULL)
    return NULL;
  refl = constant_line(m, a1p);
  /* One fiber extension for each branch l at i1. */
  sys_r = sys_add(m, empty, psi, refl);
  for (l = 0; l + 1u < s1->argc; l += 2u) {
    b = line_at(m, s1->args[l + 1u], val_iend(m, 1));
    e = sigma_part(m, b, 1);
    f = sigma_part(m, e, 0);
    cl = apply_value(m, sigma_part(m, e, 1), a1p);
    center = sigma_part(m, cl, 0);
    contr = sigma_part(m, cl, 1);
    sys_f = sys_add(m, empty, psi, kan_closure(m, VAL_PLAM, CLOS_CONTR_AT, 0, 3, contr, make(m, VAL_OP, OP_PACK, 0, 2, glue_restrict(m, u0, face_meet(m, psi, s1->args[l])), refl, NULL), center));
    for (k = 0; k + 1u < gs->argc; k += 2u)
      if (!ival_is_end(dks[k], 0)) {
        fill = transp(m, kan_closure(m, VAL_PLAM, CLOS_GLUE_T, level, 3, line, gs->args[k], val_iend(m, 1)), psi, glue_restrict(m, u0, dks[k]));
        sys_f = sys_add(m, sys_f, dks[k], kan_closure(m, VAL_PLAM, CLOS_CONTR_AT, 0, 3, contr, make(m, VAL_OP, OP_PACK, 0, 2, fill, refl, NULL), center));
      }
    ext = hcomp(m, fiber_type(m, sigma_part(m, b, 0), g1->args[0], f, a1p), cover, sys_f, center);
    t1 = sigma_part(m, ext, 0);
    sys_r = sys_add(m, sys_r, s1->args[l], kan_closure(m, VAL_PLAM, CLOS_PATH_REV, 0, 3, sigma_part(m, ext, 1), apply_value(m, f, t1), a1p));
    sg[l] = s1->args[l];
    sg[l + 1u] = constant_line(m, t1);
    if (sg[l + 1u] == NULL || sys_r == NULL)
      return NULL;
  }
  a1 = hcomp(m, g1->args[0], face_join(m, g1->args[1], psi), sys_r, a1p);
  ga[0] = g1->args[1];
  ga[1] = system_value(m, sg, s1->argc);
  ga[2] = a1;
  if (a1 == NULL || ga[1] == NULL)
    return NULL;
  return reduce_glue_elem(m, ga, 3);
}

static const Value *reduce_op(Machine *m, Op op, uint32_t inst, uint32_t field, const Value *const *a, uint32_t n) {
  if (!arity_ok(m, op, inst, n))
    return internal(m, "an operation with the wrong number of arguments");
  switch (op) {
  case OP_NAT:
  case OP_FIN:
  case OP_FLAG:
  case OP_UNIT:
  case OP_PROD:
  case OP_SUM:
  case OP_OPTION:
  case OP_LIST:
  case OP_INTERVAL:
  case OP_FAMILY:
  case OP_UNIT_VAL:
  case OP_FLAG_YES:
  case OP_FLAG_NO:
  case OP_PAIR:
  case OP_INL:
  case OP_INR:
  case OP_NONE:
  case OP_SOME:
  case OP_NIL:
  case OP_CONS:
  case OP_PACK:
  case OP_KMAP:
  case OP_KMAP_OF:
  case OP_NONZERO:
  case OP_ADD_FITS:
  case OP_MUL_FITS:
  case OP_FITS:
  case OP_BOOL:
  case OP_TRUE:
  case OP_FALSE:
  case OP_U32:
  case OP_U64:
  case OP_BYTES:
  case OP_BYTES_VAL:
  case OP_SLICE_FITS:
  case OP_FIELD_ID:
  case OP_FIELD_BN254:
  case OP_FIELD_GOLDILOCKS:
  case OP_F:
  case OP_F_VAL:
  case OP_HASH_ID:
  case OP_HASH_SHA256:
  case OP_HASH_POSEIDON2:
  case OP_DIGEST:
  case OP_DIGEST_VAL:
  case OP_ROOT:
  case OP_ROOT_VAL:
  case OP_LOG:
  case OP_LOG_VAL:
  case OP_INCLUSION:
  case OP_INCLUSION_VAL:
  case OP_CONSISTENCY:
  case OP_CONSISTENCY_VAL:
  case OP_STMT:
  case OP_STMT_VAL:
  case OP_ZK_WITNESS:
  case OP_WITNESS_VAL:
  case OP_PROOF:
  case OP_PROOF_VAL:
  case OP_PK:
  case OP_SK:
  case OP_BK:
  case OP_CT:
  case OP_SK_VAL:
  case OP_PK_VAL:
  case OP_BK_VAL:
  case OP_CT_VAL:
  case OP_SHARE:
  case OP_MAC_KEY:
  case OP_TRIPLE:
  case OP_ABORT:
  case OP_ABORT_VAL:
  case OP_MAC_KEY_VAL:
  case OP_SHARE_VAL:
  case OP_TRIPLE_VAL:
  case OP_MODEL:
  case OP_PROMPT:
  case OP_GENOME:
  case OP_FITNESS:
  case OP_SEED:
  case OP_GOV_PROOF:
  case OP_GOV_REFUSAL:
  case OP_MODEL_VAL:
  case OP_PROMPT_VAL:
  case OP_GENOME_VAL:
  case OP_FITNESS_VAL:
  case OP_SEED_VAL:
  case OP_GOV_PROOF_VAL:
  case OP_GOV_REFUSAL_VAL:
    return val_op(m, VAL_OP, op, inst, field, a, n);
  case OP_CTOR:
    return reduce_ctor(m, inst, field, a, n);
  case OP_SYSTEM:
    return system_value(m, a, n);
  case OP_KMAP_GET:
    return reduce_kmap_get(m, a, n);
  case OP_KMAP_SET:
    return reduce_kmap_set(m, a, n);
  case OP_FIRST:
    return reduce_part(m, op, a, n, OP_PAIR, 0);
  case OP_SECOND:
    return reduce_part(m, op, a, n, OP_PAIR, 1);
  case OP_WITNESS:
    return reduce_part(m, op, a, n, OP_PACK, 0);
  case OP_PAYLOAD:
    return reduce_part(m, op, a, n, OP_PACK, 1);
  case OP_EITHER:
    return reduce_either(m, a, n);
  case OP_OPTION_ELIM:
    return reduce_option(m, a, n);
  case OP_ELIM:
    return reduce_elim(m, inst, field, a, n);
  case OP_PURE:
    return reduce_pure(m, inst, a[0]);
  case OP_MAP:
    return reduce_map(m, inst, a, n);
  case OP_BIND:
    return reduce_bind(m, inst, a, n);
  case OP_FOLD_NAT:
    return reduce_fold_nat(m, a, n);
  case OP_FOLD_LIST:
    return reduce_fold_list(m, a);
  case OP_FOLD_FAMILY:
    return fold_family(m, inst, a, n - 2u, a[n - 1u]);
  case OP_UNFOLD:
    return reduce_unfold(m, a, n);
  case OP_FILTER:
    return reduce_filter(m, inst, a, n);
  case OP_NAT_ADD:
  case OP_NAT_MUL:
  case OP_U32_ADD:
  case OP_U32_MUL:
  case OP_U64_ADD:
  case OP_U64_MUL:
    return nat_arith(m, op, a, n);
  case OP_ADD_FITS_OF:
  case OP_MUL_FITS_OF:
    return fits_of(m, op, a, n);
  case OP_NAT_SUB:
  case OP_U32_SUB:
  case OP_U64_SUB:
    return nat_sub(m, op, a, n);
  case OP_FIN_ADD:
    return fin_add(m, a, n);
  case OP_FIN_NEG:
    return fin_neg(m, a, n);
  case OP_FIN_CASE:
    return fin_case(m, a, n);
  case OP_NAT_EQ:
  case OP_NAT_LE:
    return nat_test(m, op, a, n);
  case OP_NAT_DIV:
  case OP_NAT_MOD:
  case OP_U32_DIV:
  case OP_U32_MOD:
  case OP_U64_DIV:
  case OP_U64_MOD:
    return nat_divmod(m, op, a, n);
  case OP_U32_EQ:
  case OP_U32_LE:
  case OP_U32_LT:
  case OP_U64_EQ:
  case OP_U64_LE:
  case OP_U64_LT:
    return word_cmp(m, op, a, n);
  case OP_U32_TO_U64:
    return word_u32_to_u64(m, a, n);
  case OP_U64_TO_U32:
    return word_u64_to_u32(m, a, n);
  case OP_BYTES_ZERO:
    return bytes_zero(m, a, n);
  case OP_BYTES_EQ:
    return bytes_eq(m, a, n);
  case OP_BYTES_CONCAT:
    return bytes_concat(m, a, n);
  case OP_BYTES_AT:
    return bytes_index(m, a, n);
  case OP_SLICE_FITS_OF:
    return slice_fits_of(m, a, n);
  case OP_BYTES_SLICE:
    return bytes_slice(m, a, n);
  case OP_FIN_TO_U64:
    return fin_to_u64(m, a, n);
  case OP_FIN_OF:
    return fin_of(m, a, n);
  case OP_FIN_EQ:
  case OP_FIN_LT:
    return fin_cmp(m, op, a, n);
  case OP_F_ZERO:
  case OP_F_ONE:
    return f_const(m, op, a, n);
  case OP_F_ADD:
  case OP_F_SUB:
  case OP_F_MUL:
    return f_bin(m, op, a, n);
  case OP_F_NEG:
  case OP_F_INV:
    return f_un(m, op, a, n);
  case OP_F_EQ:
    return f_eq_op(m, a, n);
  case OP_F_FROM_U64:
    return f_from_u64(m, a, n);
  case OP_F_FROM_BYTES:
    return f_from_bytes(m, a, n);
  case OP_F_TO_BYTES:
    return f_to_bytes(m, a, n);
  case OP_DIGEST_OF:
    return rec_digest_of(m, OP_DIGEST_OF, OP_DIGEST_VAL, a, n);
  case OP_ROOT_OF:
    return rec_digest_of(m, OP_ROOT_OF, OP_ROOT_VAL, a, n);
  case OP_DIGEST_BYTES:
    return rec_digest_bytes(m, OP_DIGEST_BYTES, OP_DIGEST_VAL, a, n);
  case OP_ROOT_BYTES:
    return rec_digest_bytes(m, OP_ROOT_BYTES, OP_ROOT_VAL, a, n);
  case OP_DIGEST_EQ:
    return rec_digest_eq(m, OP_DIGEST_EQ, OP_DIGEST_VAL, a, n);
  case OP_ROOT_EQ:
    return rec_digest_eq(m, OP_ROOT_EQ, OP_ROOT_VAL, a, n);
  case OP_HASH_LEAF:
    return rec_hash_leaf(m, a, n);
  case OP_HASH_NODE:
    return rec_hash_node(m, a, n);
  case OP_LOG_EMPTY:
    return rec_log_empty(m, a, n);
  case OP_LOG_SIZE:
    return rec_log_size(m, a, n);
  case OP_LOG_APPEND:
    return rec_log_append(m, a, n);
  case OP_LOG_ROOT:
    return rec_log_root(m, a, n);
  case OP_VERIFY_INCLUSION:
    return rec_verify_inclusion(m, a, n);
  case OP_VERIFY_CONSISTENCY:
    return rec_verify_consistency(m, a, n);
  case OP_STMT_PUB:
    return zk_wrap_get(m, OP_STMT_PUB, OP_STMT_VAL, a, n);
  case OP_WITNESS_GET:
    return zk_wrap_get(m, OP_WITNESS_GET, OP_WITNESS_VAL, a, n);
  case OP_PROOF_BYTES:
    return zk_proof_bytes(m, a, n);
  case OP_PROOF_FROM_BYTES:
    return zk_proof_from_bytes(m, a, n);
  case OP_PROOF_EQ:
    return zk_proof_eq(m, a, n);
  case OP_ZK_PROVE:
    return zk_prove(m, a, n);
  case OP_ZK_VERIFY:
    return zk_verify(m, a, n);
  case OP_FHE_SK:
    return fhe_sk(m, a, n);
  case OP_FHE_PK:
    return fhe_pk(m, a, n);
  case OP_FHE_BK:
    return fhe_bk(m, a, n);
  case OP_FHE_ENCRYPT:
    return fhe_encrypt(m, a, n);
  case OP_FHE_DECRYPT:
    return fhe_decrypt(m, a, n);
  case OP_FHE_NOT:
    return fhe_not(m, a, n);
  case OP_FHE_AND:
  case OP_FHE_OR:
  case OP_FHE_XOR:
    return fhe_bin(m, op, a, n);
  case OP_FHE_MUX:
    return fhe_mux(m, a, n);
  case OP_MPC_MAC_KEY:
    return mpc_mac_key(m, a, n);
  case OP_MPC_TRIPLE:
    return mpc_triple(m, a, n);
  case OP_MPC_SHARE:
    return mpc_share(m, a, n);
  case OP_MPC_ADD:
  case OP_MPC_SUB:
    return mpc_bin(m, op, a, n);
  case OP_MPC_SCALE:
    return mpc_scale(m, a, n);
  case OP_MPC_MUL:
    return mpc_mul(m, a, n);
  case OP_MPC_CORRUPT:
    return mpc_corrupt(m, a, n);
  case OP_MPC_OPEN:
    return mpc_open(m, a, n);
  case OP_MK_MODEL:
    return gov_mk_model(m, a, n);
  case OP_MK_PROMPT:
    return gov_mk_prompt(m, a, n);
  case OP_PROMPT_BYTES:
    return gov_prompt_bytes(m, a, n);
  case OP_MK_GENOME:
    return gov_mk_genome(m, a, n);
  case OP_GENOME_BYTES:
    return gov_genome_part(m, op, 0u, a, n);
  case OP_GENOME_NAME:
    return gov_genome_part(m, op, 1u, a, n);
  case OP_SEED_FROM_ROOT:
    return gov_seed_from_root(m, a, n);
  case OP_INFER:
    return gov_infer(m, a, n);
  case OP_SCORE:
    return gov_score(m, a, n);
  case OP_GOV_SELECT:
    return gov_select(m, a, n);
  case OP_GOV_CROSSOVER:
    return gov_crossover(m, a, n);
  case OP_GOV_MUTATE:
    return gov_mutate(m, a, n);
  case OP_GOV_EVOLVE:
    return gov_evolve(m, a, n);
  case OP_GOV_PROVE:
    return gov_prove(m, a, n);
  case OP_GOV_VERIFY:
    return gov_verify(m, a, n);
  case OP_AMEND:
    return gov_amend(m, a, n);
  case OP_BOOL_IF:
    return reduce_bool_if(m, a, n);
  case OP_BOOL_NOT:
    return reduce_bool_not(m, a, n);
  case OP_BOOL_AND:
  case OP_BOOL_OR:
  case OP_BOOL_XOR:
  case OP_BOOL_EQ:
    return reduce_bool_bin(m, op, a, n);
  case OP_NONZERO_OF:
    return nonzero_of(m, a, n);
  case OP_NONZERO_VALUE:
    return nonzero_value(m, a, n);
  case OP_FM_LEN:
    return fm_len(m, a, n);
  case OP_FLAG_IF:
    return reduce_flag_if(m, a, n);
  case OP_PROJ:
    return reduce_proj(m, inst, field, a, n);
  case OP_TRANSP:
    return transp(m, a[0], a[1], a[2]);
  case OP_HCOMP:
    return hcomp(m, a[0], a[1], a[2], a[3]);
  case OP_GLUE:
    return reduce_glue(m, a, n);
  case OP_GLUE_ELEM:
    return reduce_glue_elem(m, a, n);
  case OP_UNGLUE:
    return reduce_unglue(m, a, n);
  }
  return internal(m, "an unknown operation");
}

static const Value *eval_op(Machine *m, const Env *env, const Core *c) {
  const Value **args = arena_alloc(m->arena, ((size_t)c->argc + 1u) * sizeof *args);
  uint32_t i;
  if (args == NULL)
    return oom(m);
  for (i = 0; i < c->argc; i++) {
    args[i] = eval_core(m, env, c->args[i]);
    if (args[i] == NULL)
      return NULL;
    /* A finAll case at a literal: eval only the body of that literal. */
    if (i == 0 && c->op == OP_FIN_CASE && args[0]->kind == VAL_NAT)
      return args[0]->nat < c->argc - 1u ? eval_core(m, env, c->args[args[0]->nat + 1u]) : internal(m, "a Fin case on a value out of range");
  }
  return reduce_op(m, c->op, c->inst, c->field, args, c->argc);
}

static const Value *eval_pathp(Machine *m, const Env *env, const Core *c) {
  const Value **ends = arena_alloc(m->arena, 2u * sizeof *ends);
  Value *v;
  if (ends == NULL)
    return oom(m);
  ends[0] = eval_core(m, env, c->args[0]);
  ends[1] = eval_core(m, env, c->args[1]);
  v = (Value *)val_closure(m, VAL_PLAM, c->name, NULL, env, c->b);
  if (ends[0] == NULL || ends[1] == NULL || v == NULL)
    return NULL;
  v->kind = VAL_PATHP;
  v->args = ends;
  v->argc = 2;
  return v;
}

static const Value *eval_inner(Machine *m, const Env *env, const Core *c) {
  switch (c->kind) {
  case CORE_VAR:
    return env_lookup(m, env, c->index);
  case CORE_GLOBAL:
    return def_value(m, c->index);
  case CORE_NAT:
    return val_nat(m, c->nat);
  case CORE_UNIV:
    return val_univ(m, c->nat);
  case CORE_LAM:
    return val_closure(m, VAL_LAM, c->name, NULL, env, c->b);
  case CORE_PI:
    return val_closure(m, VAL_PI, c->name, eval_core(m, env, c->a), env, c->b);
  case CORE_SIGMA:
    return val_closure(m, VAL_SIGMA, c->name, eval_core(m, env, c->a), env, c->b);
  case CORE_APP:
    return apply_value(m, eval_core(m, env, c->a), eval_core(m, env, c->b));
  case CORE_OP:
    return eval_op(m, env, c);
  case CORE_PLAM:
    return val_closure(m, VAL_PLAM, c->name, NULL, env, c->b);
  case CORE_PATHP:
    return eval_pathp(m, env, c);
  case CORE_PAPP:
    return path_apply(m, eval_core(m, env, c->a), eval_core(m, env, c->b), eval_core(m, env, c->args[0]), eval_core(m, env, c->args[1]));
  case CORE_IZERO:
    return val_iend(m, 0);
  case CORE_IONE:
    return val_iend(m, 1);
  case CORE_INEG:
    return ival_neg(m, eval_core(m, env, c->a));
  case CORE_IMEET:
    return ival_meet(m, eval_core(m, env, c->a), eval_core(m, env, c->b));
  case CORE_IJOIN:
    return ival_join(m, eval_core(m, env, c->a), eval_core(m, env, c->b));
  }
  return internal(m, "an unknown core term");
}

const Value *eval_core(Machine *m, const Env *env, const Core *c) {
  const Value *v;
  if (c == NULL || !spend(m, 1) || !enter(m))
    return NULL;
  v = eval_inner(m, env, c);
  m->depth--;
  return v;
}

/* Eta: a function is equal to G when the two agree on a fresh variable. */
static int conv_fun(Machine *m, uint32_t level, const Value *a, const Value *b) {
  const Value *x = val_var(m, level);
  return conv_values(m, level + 1u, apply_value(m, a, x), apply_value(m, b, x));
}

static int conv_binder(Machine *m, uint32_t level, const Value *a, const Value *b) {
  const Value *x = val_var(m, level);
  return conv_values(m, level, a->dom, b->dom) && conv_values(m, level + 1u, closure_apply(m, a, x), closure_apply(m, b, x));
}

/* Path eta (R11): a path is equal to Q when the two agree at a fresh
   interval variable. A neutral Q there is a VAL_PAPP with no ends. */
static int conv_path(Machine *m, uint32_t level, const Value *a, const Value *b) {
  const Value *i = val_ivar(m, level);
  const Value *at_a = a->kind == VAL_PLAM ? closure_apply(m, a, i) : path_apply(m, a, i, NULL, NULL);
  const Value *at_b = b->kind == VAL_PLAM ? closure_apply(m, b, i) : path_apply(m, b, i, NULL, NULL);
  return conv_values(m, level + 1u, at_a, at_b);
}

/* Two path types: the lines at a fresh interval variable and both ends. */
static int conv_pathp(Machine *m, uint32_t level, const Value *a, const Value *b) {
  const Value *i = val_ivar(m, level);
  return conv_values(m, level, a->args[0], b->args[0]) && conv_values(m, level, a->args[1], b->args[1])
      && conv_values(m, level + 1u, closure_apply(m, a, i), closure_apply(m, b, i));
}

static int same_head(const Value *a, const Value *b) {
  return a->op == b->op && a->inst == b->inst && a->field == b->field && a->argc == b->argc;
}

/* Product and Sigma eta compare a pair with the projections of a neutral. */
static int conv_pair(Machine *m, uint32_t level, const Value *pair, const Value *neutral) {
  Op first = pair->op == OP_PAIR ? OP_FIRST : OP_WITNESS;
  Op second = pair->op == OP_PAIR ? OP_SECOND : OP_PAYLOAD;
  return conv_values(m, level, pair->args[0], make(m, VAL_STUCK, first, 0, 1, neutral, NULL, NULL))
      && conv_values(m, level, pair->args[1], make(m, VAL_STUCK, second, 0, 1, neutral, NULL, NULL));
}

/* Equal branches may cover a face in a different order or subdivision. */
static int conv_system(Machine *m, uint32_t level, const Value *a, const Value *b) {
  const Value *cover;
  uint32_t i;
  uint32_t j;
  for (i = 0; i + 1u < a->argc; i += 2u) {
    cover = val_iend(m, 0);
    for (j = 0; j + 1u < b->argc; j += 2u)
      if (conv_values(m, level, a->args[i + 1u], b->args[j + 1u]))
        cover = face_join(m, cover, b->args[j]);
    if (!face_implies(m, a->args[i], cover))
      return 0;
  }
  return 1;
}

/* The last argument of an operation is compared in the loop, so a long
   list does not nest. */
static int conv_loop(Machine *m, uint32_t level, const Value *a, const Value *b) {
  uint32_t i;
  while (a != NULL && b != NULL && spend(m, 1)) {
    if (a->kind == VAL_LAM || b->kind == VAL_LAM)
      return conv_fun(m, level, a, b);
    if (a->kind == VAL_PLAM || b->kind == VAL_PLAM)
      return conv_path(m, level, a, b);
    if ((val_is(a, OP_PAIR) || val_is(a, OP_PACK)) && scrut_of(b) == SCRUT_NEUTRAL)
      return conv_pair(m, level, a, b);
    if ((val_is(b, OP_PAIR) || val_is(b, OP_PACK)) && scrut_of(a) == SCRUT_NEUTRAL)
      return conv_pair(m, level, b, a);
    if (a->kind != b->kind)
      return 0;
    switch (a->kind) {
    case VAL_NAT:
    case VAL_UNIV:
    case VAL_VAR:
      return a->nat == b->nat;
    case VAL_LAM:
    case VAL_PLAM:
      return 0;
    case VAL_PI:
    case VAL_SIGMA:
      return conv_binder(m, level, a, b);
    case VAL_PATHP:
      return conv_pathp(m, level, a, b);
    case VAL_IVAL:
      return ival_equal(a, b);
    case VAL_PAPP:
    case VAL_APP:
      if (!conv_values(m, level, a->dom, b->dom))
        return 0;
      a = a->arg;
      b = b->arg;
      break;
    case VAL_OP:
    case VAL_STUCK:
      if (val_is(a, OP_SYSTEM) && val_is(b, OP_SYSTEM))
        return conv_system(m, level, a, b) && conv_system(m, level, b, a);
      if (!same_head(a, b))
        return 0;
      if (a->argc == 0)
        return 1;
      for (i = 0; i + 1u < a->argc; i++)
        if (!conv_values(m, level, a->args[i], b->args[i]))
          return 0;
      a = a->args[a->argc - 1u];
      b = b->args[b->argc - 1u];
      break;
    }
  }
  return 0;
}

int conv_values(Machine *m, uint32_t level, const Value *a, const Value *b) {
  int same;
  if (a == NULL || b == NULL || !enter(m))
    return 0;
  same = conv_loop(m, level, a, b);
  m->depth--;
  return same;
}

static Core *new_core(Machine *m, CoreKind kind) {
  Core *c = arena_alloc(m->arena, sizeof *c);
  if (c == NULL) {
    oom(m);
    return NULL;
  }
  c->kind = kind;
  return c;
}

static const Core *core_leaf(Machine *m, CoreKind kind, uint64_t nat) {
  Core *c = new_core(m, kind);
  if (c != NULL)
    c->nat = nat;
  return c;
}

static const Core *quote_var(Machine *m, uint32_t level, const Value *v) {
  Core *c;
  if (v->nat >= level) {
    internal(m, "a variable above its level");
    return NULL;
  }
  c = new_core(m, CORE_VAR);
  if (c != NULL)
    c->index = level - 1u - (uint32_t)v->nat;
  return c;
}

static const Core *quote_app(Machine *m, uint32_t level, const Value *v) {
  const Core *fn = quote_value(m, level, v->dom);
  const Core *arg = quote_value(m, level, v->arg);
  Core *c;
  if (fn == NULL || arg == NULL)
    return NULL;
  c = new_core(m, CORE_APP);
  if (c == NULL)
    return NULL;
  c->a = fn;
  c->b = arg;
  return c;
}

static const Core *core_pair(Machine *m, CoreKind kind, const Core *a, const Core *b) {
  Core *c;
  if (a == NULL || (b == NULL && kind != CORE_INEG))
    return NULL;
  c = new_core(m, kind);
  if (c == NULL)
    return NULL;
  c->a = a;
  c->b = b;
  return c;
}

/* The two ends of a PATHP or a PAPP value. */
static const Core *const *quote_ends(Machine *m, uint32_t level, const Value *v) {
  const Core **ends = arena_alloc(m->arena, 2u * sizeof *ends);
  if (ends == NULL) {
    oom(m);
    return NULL;
  }
  if (v->argc != 2 || v->args[0] == NULL || v->args[1] == NULL) {
    internal(m, "a path with no ends");
    return NULL;
  }
  ends[0] = quote_value(m, level, v->args[0]);
  ends[1] = quote_value(m, level, v->args[1]);
  return ends[0] != NULL && ends[1] != NULL ? ends : NULL;
}

static const Core *quote_binder(Machine *m, uint32_t level, const Value *v, CoreKind kind) {
  int has_dom = kind == CORE_PI || kind == CORE_SIGMA;
  int interval = kind == CORE_PLAM || kind == CORE_PATHP;
  const Core *dom = has_dom ? quote_value(m, level, v->dom) : NULL;
  const Core *body = quote_value(m, level + 1u, closure_apply(m, v, interval ? val_ivar(m, level) : val_var(m, level)));
  const Core *const *ends = kind == CORE_PATHP ? quote_ends(m, level, v) : NULL;
  Core *c;
  if (body == NULL || (dom == NULL && has_dom) || (ends == NULL && kind == CORE_PATHP))
    return NULL;
  c = new_core(m, kind);
  if (c == NULL)
    return NULL;
  c->name = v->name;
  c->a = dom;
  c->b = body;
  c->args = ends;
  c->argc = ends != NULL ? 2u : 0u;
  return c;
}

static const Core *quote_lit(Machine *m, uint32_t level, uint32_t lit) {
  Core *c;
  if ((lit >> 1u) >= level) {
    internal(m, "an interval variable above its level");
    return NULL;
  }
  c = new_core(m, CORE_VAR);
  if (c == NULL)
    return NULL;
  c->index = level - 1u - (lit >> 1u);
  return (lit & 1u) != 0u ? core_pair(m, CORE_INEG, c, NULL) : c;
}

static const Core *quote_ival(Machine *m, uint32_t level, const Value *v) {
  const Core *out = core_leaf(m, CORE_IZERO, 0);
  const Core *t;
  const IConj *k;
  uint32_t i;
  uint32_t j;
  for (i = 0; i < v->conj_count; i++) {
    k = &v->conj[i];
    t = k->count == 0 ? core_leaf(m, CORE_IONE, 0) : quote_lit(m, level, k->lits[0]);
    for (j = 1; j < k->count; j++)
      t = core_pair(m, CORE_IMEET, t, quote_lit(m, level, k->lits[j]));
    out = i == 0 ? t : core_pair(m, CORE_IJOIN, out, t);
  }
  return out;
}

static const Core *quote_papp(Machine *m, uint32_t level, const Value *v) {
  const Core *path = quote_value(m, level, v->dom);
  const Core *r = quote_value(m, level, v->arg);
  const Core *const *ends = quote_ends(m, level, v);
  Core *c;
  if (path == NULL || r == NULL || ends == NULL)
    return NULL;
  c = new_core(m, CORE_PAPP);
  if (c == NULL)
    return NULL;
  c->a = path;
  c->b = r;
  c->args = ends;
  c->argc = 2;
  return c;
}

static const Core *quote_op(Machine *m, uint32_t level, const Value *v) {
  const Core **args = arena_alloc(m->arena, ((size_t)v->argc + 1u) * sizeof *args);
  Core *c;
  uint32_t i;
  if (args == NULL) {
    oom(m);
    return NULL;
  }
  for (i = 0; i < v->argc; i++) {
    args[i] = quote_value(m, level, v->args[i]);
    if (args[i] == NULL)
      return NULL;
  }
  c = new_core(m, CORE_OP);
  if (c == NULL)
    return NULL;
  c->op = v->op;
  c->inst = v->inst;
  c->field = v->field;
  c->args = args;
  c->argc = v->argc;
  return c;
}

static const Core *quote_inner(Machine *m, uint32_t level, const Value *v) {
  switch (v->kind) {
  case VAL_NAT:
    return core_leaf(m, CORE_NAT, v->nat);
  case VAL_UNIV:
    return core_leaf(m, CORE_UNIV, v->nat);
  case VAL_VAR:
    return quote_var(m, level, v);
  case VAL_APP:
    return quote_app(m, level, v);
  case VAL_LAM:
    return quote_binder(m, level, v, CORE_LAM);
  case VAL_PI:
    return quote_binder(m, level, v, CORE_PI);
  case VAL_SIGMA:
    return quote_binder(m, level, v, CORE_SIGMA);
  case VAL_OP:
  case VAL_STUCK:
    return quote_op(m, level, v);
  case VAL_PLAM:
    return quote_binder(m, level, v, CORE_PLAM);
  case VAL_PATHP:
    return quote_binder(m, level, v, CORE_PATHP);
  case VAL_IVAL:
    return quote_ival(m, level, v);
  case VAL_PAPP:
    return quote_papp(m, level, v);
  }
  internal(m, "an unknown value");
  return NULL;
}

const Core *quote_value(Machine *m, uint32_t level, const Value *v) {
  const Core *c;
  if (v == NULL || !enter(m))
    return NULL;
  c = quote_inner(m, level, v);
  m->depth--;
  return c;
}

static int core_is_binder(CoreKind kind) {
  return kind == CORE_LAM || kind == CORE_PI || kind == CORE_SIGMA || kind == CORE_PLAM || kind == CORE_PATHP;
}

static const Core *zk_quote_value(Machine *m, uint32_t base, uint32_t level, const Value *v, int reject_sys, int *open);

static const Core *zk_quote_ival(Machine *m, uint32_t base, uint32_t level, const Value *v, int *open) {
  const Core *out = core_leaf(m, CORE_IZERO, 0);
  uint32_t i;
  uint32_t j;
  for (i = 0; i < v->conj_count; i++) {
    const IConj *k = &v->conj[i];
    const Core *t = k->count == 0 ? core_leaf(m, CORE_IONE, 0) : NULL;
    for (j = 0; j < k->count; j++) {
      uint32_t lit = k->lits[j];
      uint32_t lv = lit >> 1u;
      Core *vc;
      const Core *l;
      if (lv < base || lv >= level) {
        *open = 1;
        return NULL;
      }
      vc = new_core(m, CORE_VAR);
      if (vc == NULL)
        return NULL;
      vc->index = level - 1u - lv;
      l = (lit & 1u) != 0u ? core_pair(m, CORE_INEG, vc, NULL) : vc;
      t = j == 0 ? l : core_pair(m, CORE_IMEET, t, l);
    }
    out = i == 0 ? t : core_pair(m, CORE_IJOIN, out, t);
  }
  return out;
}

static const Core *zk_quote_binder(Machine *m, uint32_t base, uint32_t level, const Value *v, CoreKind kind, int reject_sys, int *open) {
  int has_dom = kind == CORE_PI || kind == CORE_SIGMA;
  int interval = kind == CORE_PLAM || kind == CORE_PATHP;
  const Core *dom = has_dom ? zk_quote_value(m, base, level, v->dom, reject_sys, open) : NULL;
  const Core *body;
  const Core **ends = NULL;
  Core *c;
  if (*open || (has_dom && dom == NULL))
    return NULL;
  body = zk_quote_value(m, base, level + 1u, closure_apply(m, v, interval ? val_ivar(m, level) : val_var(m, level)), reject_sys, open);
  if (*open || body == NULL)
    return NULL;
  if (kind == CORE_PATHP) {
    if (v->argc != 2u || v->args[0] == NULL || v->args[1] == NULL) {
      internal(m, "a path with no ends");
      return NULL;
    }
    ends = arena_alloc(m->arena, 2u * sizeof *ends);
    if (ends == NULL) {
      oom(m);
      return NULL;
    }
    ends[0] = zk_quote_value(m, base, level, v->args[0], reject_sys, open);
    if (*open || ends[0] == NULL)
      return NULL;
    ends[1] = zk_quote_value(m, base, level, v->args[1], reject_sys, open);
    if (*open || ends[1] == NULL)
      return NULL;
  }
  c = new_core(m, kind);
  if (c == NULL)
    return NULL;
  c->name = v->name;
  c->a = dom;
  c->b = body;
  c->args = ends;
  c->argc = ends != NULL ? 2u : 0u;
  return c;
}

static const Core *zk_quote_inner(Machine *m, uint32_t base, uint32_t level, const Value *v, int reject_sys, int *open) {
  switch (v->kind) {
  case VAL_NAT:
    return core_leaf(m, CORE_NAT, v->nat);
  case VAL_UNIV:
    return core_leaf(m, CORE_UNIV, v->nat);
  case VAL_VAR:
    if (v->nat < base || v->nat >= level) {
      *open = 1;
      return NULL;
    }
    {
      Core *c = new_core(m, CORE_VAR);
      if (c != NULL)
        c->index = level - 1u - (uint32_t)v->nat;
      return c;
    }
  case VAL_APP: {
    const Core *fn = zk_quote_value(m, base, level, v->dom, reject_sys, open);
    const Core *arg = fn == NULL ? NULL : zk_quote_value(m, base, level, v->arg, reject_sys, open);
    return arg == NULL ? NULL : core_pair(m, CORE_APP, fn, arg);
  }
  case VAL_PAPP: {
    /* conv_loop compares VAL_PAPP only on dom and arg, ignoring cached ends. */
    const Core *path = zk_quote_value(m, base, level, v->dom, reject_sys, open);
    const Core *r = path == NULL ? NULL : zk_quote_value(m, base, level, v->arg, reject_sys, open);
    return r == NULL ? NULL : core_pair(m, CORE_PAPP, path, r);
  }
  case VAL_LAM:
    return zk_quote_binder(m, base, level, v, CORE_LAM, reject_sys, open);
  case VAL_PI:
    return zk_quote_binder(m, base, level, v, CORE_PI, reject_sys, open);
  case VAL_SIGMA:
    return zk_quote_binder(m, base, level, v, CORE_SIGMA, reject_sys, open);
  case VAL_PLAM:
    return zk_quote_binder(m, base, level, v, CORE_PLAM, reject_sys, open);
  case VAL_PATHP:
    return zk_quote_binder(m, base, level, v, CORE_PATHP, reject_sys, open);
  case VAL_IVAL:
    return zk_quote_ival(m, base, level, v, open);
  case VAL_OP:
  case VAL_STUCK: {
    const Core **args;
    Core *c;
    uint32_t i;
    if (reject_sys && v->op == OP_SYSTEM) {
      *open = 1;
      return NULL;
    }
    args = arena_alloc(m->arena, ((size_t)v->argc + 1u) * sizeof *args);
    if (args == NULL) {
      oom(m);
      return NULL;
    }
    for (i = 0; i < v->argc; i++) {
      args[i] = zk_quote_value(m, base, level, v->args[i], reject_sys, open);
      if (*open || args[i] == NULL)
        return NULL;
    }
    c = new_core(m, CORE_OP);
    if (c == NULL)
      return NULL;
    c->op = v->op;
    c->inst = v->inst;
    c->field = v->field;
    c->args = args;
    c->argc = v->argc;
    return c;
  }
  }
  internal(m, "an unknown value");
  return NULL;
}

static const Core *zk_quote_value(Machine *m, uint32_t base, uint32_t level, const Value *v, int reject_sys, int *open) {
  const Core *c;
  if (v == NULL || *open || !spend(m, 1) || !enter(m))
    return NULL;
  c = zk_quote_inner(m, base, level, v, reject_sys, open);
  m->depth--;
  return c;
}

static int zk_core_uses(Machine *m, const Core *c, uint32_t depth, int *err) {
  uint32_t i;
  int hit = 0;
  if (c == NULL)
    return 0;
  if (!spend(m, 1) || !enter(m)) {
    *err = 1;
    return 0;
  }
  if (c->kind == CORE_VAR) {
    hit = c->index == depth;
  } else {
    hit = zk_core_uses(m, c->a, depth, err) || (!*err && zk_core_uses(m, c->b, depth + (uint32_t)core_is_binder(c->kind), err));
    for (i = 0; i < c->argc && !hit && !*err; i++)
      hit = zk_core_uses(m, c->args[i], depth, err);
  }
  m->depth--;
  return hit;
}

static const Core *zk_core_unshift(Machine *m, const Core *c, uint32_t depth) {
  Core *out;
  const Core **args = NULL;
  uint32_t i;
  if (c == NULL)
    return NULL;
  if (!spend(m, 1) || !enter(m))
    return NULL;
  out = new_core(m, c->kind);
  if (out == NULL) {
    m->depth--;
    return NULL;
  }
  *out = *c;
  if (c->kind == CORE_VAR) {
    if (out->index > depth)
      out->index--;
    m->depth--;
    return out;
  }
  if (c->a != NULL) {
    out->a = zk_core_unshift(m, c->a, depth);
    if (out->a == NULL) {
      m->depth--;
      return NULL;
    }
  }
  if (c->b != NULL) {
    out->b = zk_core_unshift(m, c->b, depth + (uint32_t)core_is_binder(c->kind));
    if (out->b == NULL) {
      m->depth--;
      return NULL;
    }
  }
  if (c->argc > 0u) {
    args = arena_alloc(m->arena, ((size_t)c->argc + 1u) * sizeof *args);
    if (args == NULL) {
      oom(m);
      m->depth--;
      return NULL;
    }
    for (i = 0; i < c->argc; i++) {
      args[i] = zk_core_unshift(m, c->args[i], depth);
      if (c->args[i] != NULL && args[i] == NULL) {
        m->depth--;
        return NULL;
      }
    }
    out->args = args;
  }
  m->depth--;
  return out;
}

static int zk_core_eq(Machine *m, const Core *a, const Core *b, int *err) {
  uint32_t i;
  int eq = 0;
  if (a == b)
    return 1;
  if (a == NULL || b == NULL || a->kind != b->kind)
    return 0;
  if (!spend(m, 1) || !enter(m)) {
    *err = 1;
    return 0;
  }
  switch (a->kind) {
  case CORE_VAR:
  case CORE_GLOBAL:
    eq = a->index == b->index;
    break;
  case CORE_NAT:
  case CORE_UNIV:
    eq = a->nat == b->nat;
    break;
  case CORE_IZERO:
  case CORE_IONE:
    eq = 1;
    break;
  case CORE_INEG:
    eq = zk_core_eq(m, a->a, b->a, err);
    break;
  case CORE_LAM:
  case CORE_PI:
  case CORE_SIGMA:
  case CORE_APP:
  case CORE_PLAM:
  case CORE_IMEET:
  case CORE_IJOIN:
    eq = zk_core_eq(m, a->a, b->a, err) && !*err && zk_core_eq(m, a->b, b->b, err);
    break;
  case CORE_PAPP:
  case CORE_PATHP:
    eq = a->argc == b->argc && zk_core_eq(m, a->a, b->a, err) && !*err && zk_core_eq(m, a->b, b->b, err);
    for (i = 0; eq && !*err && i < a->argc; i++)
      eq = zk_core_eq(m, a->args[i], b->args[i], err);
    break;
  case CORE_OP:
    eq = a->op == b->op && a->inst == b->inst && a->field == b->field && a->argc == b->argc;
    for (i = 0; eq && !*err && i < a->argc; i++)
      eq = zk_core_eq(m, a->args[i], b->args[i], err);
    break;
  }
  m->depth--;
  return eq;
}

/* Bottom-up eta contraction matching conv_fun, conv_path, and conv_pair so
   conv_values-equal closed terms without OP_SYSTEM hash to identical bytes. */
static const Core *zk_eta_norm(Machine *m, const Core *c) {
  const Core *na = NULL;
  const Core *nb = NULL;
  const Core **nargs = NULL;
  Core *out;
  uint32_t i;
  if (c == NULL)
    return NULL;
  if (!spend(m, 1) || !enter(m))
    return NULL;
  if (c->a != NULL) {
    na = zk_eta_norm(m, c->a);
    if (na == NULL) {
      m->depth--;
      return NULL;
    }
  }
  if (c->b != NULL) {
    nb = zk_eta_norm(m, c->b);
    if (nb == NULL) {
      m->depth--;
      return NULL;
    }
  }
  if (c->argc > 0u) {
    nargs = arena_alloc(m->arena, ((size_t)c->argc + 1u) * sizeof *nargs);
    if (nargs == NULL) {
      oom(m);
      m->depth--;
      return NULL;
    }
    for (i = 0; i < c->argc; i++) {
      nargs[i] = zk_eta_norm(m, c->args[i]);
      if (c->args[i] != NULL && nargs[i] == NULL) {
        m->depth--;
        return NULL;
      }
    }
  }
  if (c->kind == CORE_LAM && nb != NULL && nb->kind == CORE_APP && nb->b != NULL && nb->b->kind == CORE_VAR && nb->b->index == 0u) {
    int err = 0;
    int used = zk_core_uses(m, nb->a, 0u, &err);
    if (err) {
      m->depth--;
      return NULL;
    }
    if (!used) {
      const Core *res = zk_core_unshift(m, nb->a, 0u);
      m->depth--;
      return res;
    }
  }
  if (c->kind == CORE_PLAM && nb != NULL && nb->kind == CORE_PAPP && nb->b != NULL && nb->b->kind == CORE_VAR && nb->b->index == 0u) {
    int err = 0;
    int used = zk_core_uses(m, nb->a, 0u, &err);
    if (err) {
      m->depth--;
      return NULL;
    }
    if (!used) {
      const Core *res = zk_core_unshift(m, nb->a, 0u);
      m->depth--;
      return res;
    }
  }
  if (c->kind == CORE_OP && (c->op == OP_PAIR || c->op == OP_PACK) && c->argc == 2u) {
    Op p0 = c->op == OP_PAIR ? OP_FIRST : OP_WITNESS;
    Op p1 = c->op == OP_PAIR ? OP_SECOND : OP_PAYLOAD;
    if (nargs[0] != NULL && nargs[1] != NULL &&
        nargs[0]->kind == CORE_OP && nargs[0]->op == p0 && nargs[0]->argc == 1u &&
        nargs[1]->kind == CORE_OP && nargs[1]->op == p1 && nargs[1]->argc == 1u) {
      int err = 0;
      int eq = zk_core_eq(m, nargs[0]->args[0], nargs[1]->args[0], &err);
      if (err) {
        m->depth--;
        return NULL;
      }
      if (eq) {
        m->depth--;
        return nargs[0]->args[0];
      }
    }
  }
  out = new_core(m, c->kind);
  if (out == NULL) {
    m->depth--;
    return NULL;
  }
  *out = *c;
  out->a = na;
  out->b = nb;
  out->args = nargs;
  m->depth--;
  return out;
}

static const Core *zk_quote_canon(Machine *m, uint32_t base, const Value *v, int reject_sys, int *open) {
  const Core *c = zk_quote_value(m, base, base, v, reject_sys, open);
  if (c == NULL || *open)
    return NULL;
  return reject_sys ? zk_eta_norm(m, c) : c;
}

const char *op_name(const Machine *m, Op op, uint32_t inst, uint32_t field) {
  if (op == OP_FAMILY)
    return inst < m->family_count ? m->families[inst].name : "?";
  if (op == OP_CTOR)
    return inst < m->ctor_count ? m->ctors[inst].name : "?";
  if (op == OP_PROJ)
    return inst < m->ctor_count && field < m->ctors[inst].field_count ? m->ctors[inst].fields[field].name : "?";
  return (size_t)op < sizeof OP_NAMES / sizeof OP_NAMES[0] ? OP_NAMES[op] : "?";
}

/* The printer keeps len + 4 <= cap, so "..." always fits. */
typedef struct {
  Machine *m;
  char *buf;
  size_t cap;
  size_t len;
  int full;
  const char *const *names;
  uint32_t name_count;
  const char *extra[PRINT_NAMES_MAX];
  uint32_t extra_count;
  unsigned depth;
} Printer;

static void put(Printer *p, const char *s) {
  size_t n = strlen(s);
  if (p->full)
    return;
  if (p->len + n + 4u <= p->cap) {
    memcpy(p->buf + p->len, s, n + 1u);
    p->len += n;
    return;
  }
  memcpy(p->buf + p->len, "...", 4u);
  p->len += 3u;
  p->full = 1;
}

static void print_op_name(Printer *p, const Value *v) {
  const char *name = op_name(p->m, v->op, v->inst, v->field);
  /* Generated cofamily names have no spelling in the surface lexer. */
  if (strchr(name, '.') != NULL || strcmp(name, "?") == 0) {
    put(p, "?");
    p->full = 1;
    return;
  }
  put(p, name);
}

static const char *var_name(const Printer *p, uint64_t level) {
  if (level < p->name_count && p->names[level] != NULL)
    return p->names[level];
  if (level >= p->name_count && level - p->name_count < p->extra_count && level - p->name_count < PRINT_NAMES_MAX)
    return p->extra[level - p->name_count];
  return "_";
}

static void print_value(Printer *p, const Value *v, int atom);

static int is_glue(const Value *v) {
  return v != NULL && (v->kind == VAL_OP || v->kind == VAL_STUCK) && (v->op == OP_GLUE || v->op == OP_GLUE_ELEM || v->op == OP_UNGLUE);
}

static int is_chain(const Value *v) {
  return v != NULL && (v->kind == VAL_OP || v->kind == VAL_STUCK) && v->argc > 0 && v->op != OP_SYSTEM && v->op != OP_FIN_CASE && !is_glue(v);
}

static int print_name_taken(const Printer *p, const char *name) {
  if (strcmp(name, "PathP") == 0 || strcmp(name, "i0") == 0 || strcmp(name, "i1") == 0 || strcmp(name, "bytesEmpty") == 0)
    return 1; /* printed path types and interval ends are outside OP_NAMES */
  for (uint32_t i = 0; i < p->name_count; i++)
    if (p->names[i] != NULL && strcmp(p->names[i], name) == 0)
      return 1;
  for (uint32_t i = 0; i < p->extra_count && i < PRINT_NAMES_MAX; i++)
    if (strcmp(p->extra[i], name) == 0)
      return 1;
  for (size_t i = 0; i < sizeof OP_NAMES / sizeof OP_NAMES[0]; i++)
    if (strcmp(OP_NAMES[i], name) == 0)
      return 1;
  for (uint32_t i = 0; i < p->m->family_count; i++)
    if (strcmp(p->m->families[i].name, name) == 0)
      return 1;
  for (uint32_t i = 0; i < p->m->ctor_count; i++) {
    const CtorInfo *ctor = &p->m->ctors[i];
    if (ctor->name != NULL && strcmp(ctor->name, name) == 0)
      return 1;
    for (uint32_t j = 0; j < ctor->field_count; j++)
      if (strcmp(ctor->fields[j].name, name) == 0)
        return 1;
  }
  return 0;
}

static void print_binder(Printer *p, const Value *v) {
  uint32_t level = p->name_count + p->extra_count;
  const char *name = v->name != NULL ? v->name : "x";
  char fresh[32];
  uint32_t suffix = 0;
  /* These generated closures can depend on hidden position types. */
  if (name[0] == '.') {
    put(p, "?");
    p->full = 1;
    return;
  }
  while (print_name_taken(p, name) || name[0] == '%') {
    snprintf(fresh, sizeof fresh, "x%u", ++suffix);
    name = fresh;
  }
  int interval = v->kind == VAL_PLAM || v->kind == VAL_PATHP;
  const Value *body = closure_apply(p->m, v, interval ? val_ivar(p->m, level) : val_var(p->m, level));
  int binder_dom = v->dom != NULL && (v->dom->kind == VAL_PI || v->dom->kind == VAL_SIGMA || v->dom->kind == VAL_LAM || v->dom->kind == VAL_UNIV);
  switch (v->kind) {
  case VAL_LAM:
  case VAL_PLAM:
    put(p, "fun ");
    put(p, name);
    put(p, " => ");
    break;
  case VAL_PATHP:
    put(p, "PathP (fun ");
    put(p, name);
    put(p, " => ");
    break;
  case VAL_PI:
    if (v->name == NULL) {
      print_value(p, v->dom, binder_dom);
      put(p, " -> ");
      break;
    }
    put(p, "(");
    put(p, name);
    put(p, " : ");
    print_value(p, v->dom, 0);
    put(p, ") -> ");
    break;
  case VAL_SIGMA:
    put(p, "Sigma (");
    put(p, name);
    put(p, " : ");
    print_value(p, v->dom, 0);
    put(p, ") ");
    break;
  case VAL_NAT:
  case VAL_UNIV:
  case VAL_OP:
  case VAL_VAR:
  case VAL_APP:
  case VAL_STUCK:
  case VAL_IVAL:
  case VAL_PAPP:
    break;
  }
  if (p->extra_count < PRINT_NAMES_MAX)
    p->extra[p->extra_count] = name;
  p->extra_count++;
  print_value(p, body, v->kind == VAL_SIGMA);
  p->extra_count--;
  if (v->kind == VAL_PATHP) {
    put(p, ") ");
    print_value(p, v->args[0], 1);
    put(p, " ");
    print_value(p, v->args[1], 1);
  }
}

/* A join of meets: a meet binds closer than a join, so only an atom
   position needs parentheses. */
static void print_ival(Printer *p, const Value *v, int atom) {
  int parens = atom && (v->conj_count > 1u || (v->conj_count == 1u && v->conj[0].count > 1u));
  uint32_t i;
  uint32_t j;
  uint32_t lit;
  put(p, v->conj_count == 0 ? "i0" : "");
  put(p, parens ? "(" : "");
  for (i = 0; i < v->conj_count; i++) {
    put(p, i == 0 ? "" : " \\/ ");
    put(p, v->conj[i].count == 0 ? "i1" : "");
    for (j = 0; j < v->conj[i].count; j++) {
      lit = v->conj[i].lits[j];
      put(p, j == 0 ? "" : " /\\ ");
      put(p, (lit & 1u) != 0 ? "~" : "");
      put(p, var_name(p, lit >> 1u));
    }
  }
  put(p, parens ? ")" : "");
}

/* A system prints as its tube, `fun i => [ k -> t, ... ]`: each branch is
   applied to ONE fresh interval name, so all bodies share that binder. A
   key is in the outer context. A GLUE tube prints `fun (_ : I) => [ ... ]`:
   the Glue rules refuse other binders, and a Glue branch does not use it. */
static void print_system(Printer *p, const Value *v, int atom, int glue) {
  uint32_t level = p->name_count + p->extra_count;
  const Value *first = v->argc >= 2u ? v->args[1] : NULL;
  const char *name = first != NULL && first->kind == VAL_PLAM && first->name != NULL ? first->name : "i";
  char fresh[32];
  uint32_t suffix = 0;
  uint32_t k;
  name = glue ? "_" : name;
  while (!glue && (print_name_taken(p, name) || name[0] == '%')) {
    snprintf(fresh, sizeof fresh, "_x%u", suffix++);
    name = fresh;
  }
  put(p, atom ? "(" : "");
  put(p, "fun ");
  put(p, glue ? "(_ : I)" : name);
  put(p, " => [");
  if (p->extra_count < PRINT_NAMES_MAX)
    p->extra[p->extra_count] = name;
  p->extra_count++;
  for (k = 0; k + 1u < v->argc; k += 2u) {
    put(p, k == 0 ? " " : ", ");
    print_value(p, v->args[k], 0);
    put(p, " -> ");
    print_value(p, line_at(p->m, v->args[k + 1u], val_ivar(p->m, level)), 0);
  }
  p->extra_count--;
  put(p, " ]");
  put(p, atom ? ")" : "");
}

/* Glue A phi sys, glue sys a and unglue g. glue does not print phi, and
   unglue does not print A, phi and sys: the checker reads them from the
   type. */
static void print_glue(Printer *p, const Value *v, int atom) {
  uint32_t first = v->op == OP_UNGLUE ? 3u : v->op == OP_GLUE_ELEM ? 1u : 0u;
  uint32_t i;
  put(p, atom ? "(" : "");
  print_op_name(p, v);
  for (i = first; i < v->argc; i++) {
    put(p, " ");
    if (val_is(v->args[i], OP_SYSTEM))
      print_system(p, v->args[i], 1, 1);
    else
      print_value(p, v->args[i], 1);
  }
  put(p, atom ? ")" : "");
}

static void print_other(Printer *p, const Value *v, int atom) {
  char num[96];
  if (v == NULL) {
    put(p, "?");
    return;
  }
  /* Internal finite cases have no surface form. Do not report printable
     source syntax when replay would resolve an unknown or unrelated name. */
  if ((v->kind == VAL_OP || v->kind == VAL_STUCK) && v->op == OP_FIN_CASE) {
    put(p, "?");
    p->full = 1;
    return;
  }
  if (v->kind == VAL_OP && v->op == OP_SYSTEM) {
    print_system(p, v, atom, 0);
    return;
  }
  if (is_glue(v)) {
    print_glue(p, v, atom);
    return;
  }
  switch (v->kind) {
  case VAL_NAT:
    snprintf(num, sizeof num, "%llu", (unsigned long long)v->nat);
    put(p, num);
    return;
  case VAL_VAR:
    put(p, var_name(p, v->nat));
    return;
  case VAL_OP:
  case VAL_STUCK:
    print_op_name(p, v);
    return;
  case VAL_IVAL:
    print_ival(p, v, atom);
    return;
  case VAL_UNIV:
  case VAL_APP:
  case VAL_LAM:
  case VAL_PI:
  case VAL_SIGMA:
  case VAL_PLAM:
  case VAL_PATHP:
  case VAL_PAPP:
    break;
  }
  if (atom)
    put(p, "(");
  switch (v->kind) {
  case VAL_UNIV:
    snprintf(num, sizeof num, "Type %llu", (unsigned long long)v->nat);
    put(p, num);
    break;
  case VAL_APP:
    print_value(p, v->dom, v->dom->kind != VAL_APP && v->dom->kind != VAL_VAR);
    put(p, " ");
    print_value(p, v->arg, 1);
    break;
  case VAL_LAM:
  case VAL_PI:
  case VAL_SIGMA:
  case VAL_PLAM:
  case VAL_PATHP:
    print_binder(p, v);
    break;
  case VAL_PAPP:
    print_value(p, v->dom, v->dom->kind != VAL_PAPP && v->dom->kind != VAL_APP && v->dom->kind != VAL_VAR);
    put(p, " @ ");
    print_value(p, v->arg, 1);
    break;
  case VAL_NAT:
  case VAL_VAR:
  case VAL_OP:
  case VAL_STUCK:
  case VAL_IVAL:
    break;
  }
  if (atom)
    put(p, ")");
}

/* A map prints as mapOf [(K, V), (K, V)] (slice K4a0). */
static void print_kmap(Printer *p, const Value *v, int atom) {
  uint32_t i;
  if (atom)
    put(p, "(");
  put(p, "mapOf [");
  for (i = 0; i + 1u < v->argc && !p->full; i += 2u) {
    put(p, i == 0u ? "(" : ", (");
    print_value(p, v->args[i], 0);
    put(p, ", ");
    print_value(p, v->args[i + 1u], 0);
    put(p, ")");
  }
  put(p, "]");
  if (atom)
    put(p, ")");
}

/* An operation prints as its name and its arguments. The last argument is
   printed in the loop, so a long list does not nest. */
/* Slice U2c: bytesEmpty, or 0x and 2 lowercase hex digits for each byte. */
static void print_bytes_val(Printer *p, const Value *v, int atom) {
  static const char pb_hex[] = "0123456789abcdef";
  char pb_two[3];
  uint64_t len;
  uint64_t i;
  if (!bytes_ok(v)) {
    print_other(p, v, atom);
    return;
  }
  len = v->args[0]->nat;
  if (len == 0u) {
    put(p, "bytesEmpty");
    return;
  }
  put(p, "0x");
  pb_two[2] = '\0';
  for (i = 0; i < len; i++) {
    uint64_t byte = bytes_at(v, i);
    pb_two[0] = pb_hex[byte >> 4];
    pb_two[1] = pb_hex[byte & 0xfu];
    put(p, pb_two);
  }
}

/* Slice U2d: 0x and minimal lowercase hex digits for a canonical fVal. */
static void print_f_val(Printer *p, const Value *v, int atom) {
  char pf_buf[67];
  if (!f_val_ok(v)) {
    print_other(p, v, atom);
    return;
  }
  if (val_is(v->args[0], OP_FIELD_BN254)) {
    uint64_t w[4];
    Fe fe;
    w[0] = v->args[1]->nat;
    w[1] = v->args[2]->nat;
    w[2] = v->args[3]->nat;
    w[3] = v->args[4]->nat;
    (void)fr_from_u64x4(&fe, w);
    fr_to_hex(pf_buf, &fe);
  } else {
    fg_to_hex(pf_buf, v->args[1]->nat);
  }
  put(p, pf_buf);
}

/* Slice U3: 0x and 64 lowercase hex digits for a canonical digestVal or rootVal. */
static void print_digest_words(Printer *p, const Value *const *words) {
  static const char pd_hex[] = "0123456789abcdef";
  char pd_two[3];
  uint32_t i;
  uint32_t j;
  put(p, "0x");
  pd_two[2] = '\0';
  for (i = 0; i < 4u; i++) {
    uint64_t w = words[i]->nat;
    for (j = 0; j < 8u; j++) {
      uint64_t byte = (w >> (56u - 8u * j)) & 0xffu;
      pd_two[0] = pd_hex[byte >> 4];
      pd_two[1] = pd_hex[byte & 0xfu];
      put(p, pd_two);
    }
  }
}

static void print_digest_val(Printer *p, const Value *v, int atom) {
  if (!rec_digest_ok(v, v->op)) {
    print_other(p, v, atom);
    return;
  }
  print_digest_words(p, v->args + 1u);
}

static void print_proof_val(Printer *p, const Value *v, int atom) {
  if (!zk_proof_ok(v)) {
    print_other(p, v, atom);
    return;
  }
  print_digest_words(p, v->args);
}

static void print_log_val(Printer *p, const Value *v, int atom) {
  char pl_num[32];
  uint32_t pos;
  if (!rec_log_ok(v)) {
    print_other(p, v, atom);
    return;
  }
  if (atom)
    put(p, "(");
  put(p, "logVal ");
  put(p, val_is(v->args[0], OP_HASH_SHA256) ? "Sha256 " : "Poseidon2 ");
  snprintf(pl_num, sizeof pl_num, "%llu", (unsigned long long)v->args[1]->nat);
  put(p, pl_num);
  put(p, " [");
  for (pos = 2u; pos + 3u < v->argc && !p->full; pos += 4u) {
    if (pos > 2u)
      put(p, ", ");
    print_digest_words(p, v->args + pos);
  }
  put(p, "]");
  if (atom)
    put(p, ")");
}

static void print_mac_key_val(Printer *p, const Value *v, int atom) {
  char pm_num[32];
  uint32_t parties;
  uint32_t i;
  if (!mpc_key_ok(v)) {
    print_other(p, v, atom);
    return;
  }
  parties = (uint32_t)v->args[1]->nat;
  if (atom)
    put(p, "(");
  put(p, "macKeyVal ");
  put(p, val_is(v->args[0], OP_FIELD_BN254) ? "BN254 " : "Goldilocks ");
  snprintf(pm_num, sizeof pm_num, "%u", parties);
  put(p, pm_num);
  put(p, " [");
  for (i = 0; i < parties && !p->full; i++) {
    if (i > 0u)
      put(p, ", ");
    print_f_val(p, v->args[2u + i], 1);
  }
  put(p, "]");
  if (atom)
    put(p, ")");
}

static void print_share_val(Printer *p, const Value *v, int atom) {
  char ps_num[32];
  uint32_t parties;
  uint32_t i;
  if (!mpc_share_ok(v)) {
    print_other(p, v, atom);
    return;
  }
  parties = (uint32_t)v->args[1]->nat;
  if (atom)
    put(p, "(");
  put(p, "shareVal ");
  put(p, val_is(v->args[0], OP_FIELD_BN254) ? "BN254 " : "Goldilocks ");
  snprintf(ps_num, sizeof ps_num, "%u %llu", parties, (unsigned long long)v->args[2]->nat);
  put(p, ps_num);
  put(p, " [");
  for (i = 0; i < parties && !p->full; i++) {
    if (i > 0u)
      put(p, ", ");
    print_f_val(p, v->args[3u + i], 1);
  }
  put(p, "] [");
  for (i = 0; i < parties && !p->full; i++) {
    if (i > 0u)
      put(p, ", ");
    print_f_val(p, v->args[3u + parties + i], 1);
  }
  put(p, "]");
  if (atom)
    put(p, ")");
}

static void print_value(Printer *p, const Value *v, int atom) {
  uint32_t open = 0;
  uint32_t i;
  if (p->depth >= PRINT_DEPTH_MAX) {
    put(p, "...");
    p->full = 1;
    return;
  }
  p->depth++;
  while (is_chain(v) && !val_is(v, OP_KMAP_OF) && !val_is(v, OP_BYTES_VAL) && !val_is(v, OP_F_VAL) && !val_is(v, OP_DIGEST_VAL) && !val_is(v, OP_ROOT_VAL) && !val_is(v, OP_LOG_VAL) && !val_is(v, OP_PROOF_VAL) && !val_is(v, OP_MAC_KEY_VAL) && !val_is(v, OP_SHARE_VAL) && !p->full) {
    uint32_t count = v->argc - 1u;
    if (atom) {
      put(p, "(");
      open++;
    }
    print_op_name(p, v);
    /* A family fold omits RES. A block fold prints its targets first. */
    if (v->op == OP_FOLD_FAMILY) {
      const FamilyInfo *f = &p->m->families[v->inst];
      count--;
      if (f->block_count > 1u) {
        count -= f->block_count;
        for (i = 0; i < f->block_count; i++) {
          put(p, " ");
          print_value(p, v->args[count + i], 1);
        }
      }
    }
    /* The value type of mapGet and mapSet is inferred by the surface form. */
    for (i = v->op == OP_KMAP_GET || v->op == OP_KMAP_SET ? 1u : 0u; i < count; i++) {
      put(p, " ");
      print_value(p, v->args[i], 1);
    }
    put(p, " ");
    v = v->args[v->argc - 1u];
    atom = 1;
  }
  if (val_is(v, OP_KMAP_OF))
    print_kmap(p, v, atom);
  else if (val_is(v, OP_BYTES_VAL))
    print_bytes_val(p, v, atom);
  else if (val_is(v, OP_F_VAL))
    print_f_val(p, v, atom);
  else if (val_is(v, OP_DIGEST_VAL) || val_is(v, OP_ROOT_VAL))
    print_digest_val(p, v, atom);
  else if (val_is(v, OP_LOG_VAL))
    print_log_val(p, v, atom);
  else if (val_is(v, OP_PROOF_VAL))
    print_proof_val(p, v, atom);
  else if (val_is(v, OP_MAC_KEY_VAL))
    print_mac_key_val(p, v, atom);
  else if (val_is(v, OP_SHARE_VAL))
    print_share_val(p, v, atom);
  else
    print_other(p, v, atom);
  for (i = 0; i < open; i++)
    put(p, ")");
  p->depth--;
}

int value_print(Machine *m, const char *const *names, uint32_t name_count, const Value *v, char *buf, size_t cap) {
  Printer p;
  if (cap == 0)
    return 0;
  buf[0] = '\0';
  if (cap < 4u)
    return 0;
  memset(&p, 0, sizeof p);
  p.m = m;
  p.buf = buf;
  p.cap = cap;
  p.names = names;
  p.name_count = name_count;
  print_value(&p, v, 0);
  return !p.full && !m->diag->set;
}

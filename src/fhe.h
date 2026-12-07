/* FHE op graph IR, lowering, in-process E-5 noise/plain checker, and
 * notary-fhe v1 JSON printer (S7 U3).
 * C99 and TinyCC safe: no 128-bit integers, exhaustive enum switches. */
#ifndef NOTARY_FHE_H
#define NOTARY_FHE_H

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#include "front/base.h"
#include "front/core.h"

#define FHE_MAX_GRAPHS 1024u
#define FHE_MAX_INPUTS 16u
#define FHE_MAX_NODES 4096u
#define FHE_MAX_OUTPUTS 16u
#define FHE_MAX_WITNESS 64u
#define FHE_WITNESS_KEY 1u

typedef enum {
  FHE_IN_BK,
  FHE_IN_CT
} FheInKind;

typedef enum {
  FHE_NODE_INPUT,
  FHE_NODE_CONST,
  FHE_NODE_BK,
  FHE_NODE_NOT,
  FHE_NODE_AND,
  FHE_NODE_OR,
  FHE_NODE_XOR,
  FHE_NODE_MUX,
  FHE_NODE_BOOT
} FheNodeOp;

typedef struct {
  FheNodeOp op;
  uint32_t input;   /* FHE_NODE_INPUT: index into graph inputs */
  uint64_t key;     /* FHE_NODE_CONST, FHE_NODE_BK */
  uint8_t bit;      /* FHE_NODE_CONST: 0 or 1 */
  uint32_t bk;      /* FHE_NODE_AND, OR, XOR, MUX, BOOT: node index of bk */
  uint32_t args[3]; /* FHE_NODE_NOT/BOOT: [0]; AND/OR/XOR: [0..1]; MUX: [0..2] */
} FheNode;

typedef struct {
  char in[FHE_MAX_INPUTS + 1u];
  char out[FHE_MAX_OUTPUTS + 1u];
} FheWitnessRow;

typedef struct {
  const char *name;
  uint64_t key;
  FheInKind inputs[FHE_MAX_INPUTS];
  uint32_t input_count;
  FheNode *nodes;
  uint32_t node_count;
  uint32_t outputs[FHE_MAX_OUTPUTS];
  uint32_t output_count;
  FheWitnessRow *witness;
  uint32_t witness_count;
} FheGraph;

typedef struct {
  FheGraph *graphs;
  size_t graph_count;
} FheProgram;

/* In-process check (order: structure -> E-5 noise -> plain agreement).
 * Returns 1 when G passes every check, else 0 with FHE_CHECK or FHE_NOISE. */
int fhe_check(const FheGraph *g, Diag *diag);

/* Lowers every top-level FHE entry of M into PROG and runs fhe_check on each
 * graph. Returns 1, or 0 after a diagnostic. */
int fhe_lower_program(Machine *m, FheProgram *prog);

/* Writes PROG as notary-fhe v1 JSON (params "tfhe-128-bin-v1").
 * Returns 1, or 0 after a diagnostic. */
int fhe_write(const FheProgram *prog, FILE *out, Diag *diag);

#endif

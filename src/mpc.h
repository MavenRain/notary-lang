/* MPC circuit IR (plain SPDZ + optional Bristol Fashion boolean sub-circuit),
 * lowering, in-process E-6 MAC/plain checker, and notary-mpc v1 JSON printer
 * (S7 U4). C99 and TinyCC safe: no 128-bit integers, exhaustive enum switches. */
#ifndef NOTARY_MPC_H
#define NOTARY_MPC_H

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#include "front/base.h"
#include "front/core.h"

#define MPC_MAX_CIRCUITS 1024u
#define MPC_MAX_SHARES 16u
#define MPC_MAX_TRIPLES 64u
#define MPC_MAX_BITS 16u
#define MPC_MAX_GATES 4096u
#define MPC_MAX_BRISTOL_GATES 4096u
#define MPC_MAX_WITNESS 64u
#define MPC_MIN_PARTIES 2u

typedef enum {
  MPC_FIELD_BN254,
  MPC_FIELD_GOLDILOCKS
} MpcField;

/* Canonical field element: 4 x u64 limbs, low-first, value < p.
 * For Goldilocks, w[0] < FG_MODULUS and w[1..3] == 0. */
typedef struct {
  uint64_t w[4];
} MpcVal;

typedef enum {
  MPC_GATE_INPUT,
  MPC_GATE_ADD,
  MPC_GATE_SUB,
  MPC_GATE_SCALE,
  MPC_GATE_MUL,
  MPC_GATE_CORRUPT,
  MPC_GATE_SELECT
} MpcGateOp;

typedef struct {
  MpcGateOp op;
  uint32_t input;   /* MPC_GATE_INPUT: share index 0..shares-1 */
  MpcVal k;         /* MPC_GATE_SCALE: public scalar < p */
  uint32_t triple;  /* MPC_GATE_MUL: triple index 0..triples-1 */
  uint32_t wire;    /* MPC_GATE_SELECT: Bristol output index 0..out_count-1 */
  uint32_t args[2]; /* SCALE/CORRUPT: [0]; ADD/SUB/MUL/SELECT: [0..1] */
} MpcGate;

typedef enum {
  MPC_BR_XOR,
  MPC_BR_AND,
  MPC_BR_INV,
  MPC_BR_EQW,
  MPC_BR_EQ
} MpcBristolOp;

typedef struct {
  MpcBristolOp op;
  uint32_t in_a;     /* XOR/AND/INV/EQW: wire; EQ: constant 0 or 1 */
  uint32_t in_b;     /* XOR/AND: second input wire */
  uint32_t out_wire; /* output wire index (must be bit_count + gate_index) */
} MpcBristolGate;

typedef struct {
  uint32_t gate_count;
  uint32_t wire_count;
  uint32_t bit_count;
  uint32_t out_count;
  MpcBristolGate *gates;
} MpcBristol;

typedef struct {
  MpcVal x[MPC_MAX_PARTIES];
  uint32_t x_len;
  MpcVal m[MPC_MAX_PARTIES];
  uint32_t m_len;
} MpcShareParts;

typedef struct {
  MpcShareParts sh[3];
} MpcTripleParts;

typedef struct {
  MpcVal key[MPC_MAX_PARTIES];
  uint32_t key_len;
  MpcShareParts *shares;
  uint32_t share_count;
  MpcTripleParts *triples;
  uint32_t triple_count;
  char bits[MPC_MAX_BITS + 1u];
  uint32_t bits_len;
  MpcVal *mac;
  uint32_t mac_count;
  uint8_t out_ok;
  MpcVal out_val;
} MpcWitnessRow;

typedef struct {
  const char *name;
  MpcField field;
  uint32_t n;
  uint32_t shares;
  uint32_t triples;
  uint32_t bits;
  MpcGate *gates;
  uint32_t gate_count;
  uint32_t output;
  uint8_t has_bristol;
  MpcBristol bristol;
  MpcWitnessRow *witness;
  uint32_t witness_count;
} MpcCircuit;

typedef struct {
  MpcCircuit *circuits;
  size_t circuit_count;
} MpcProgram;

/* In-process check (order: parties -> structure -> bristol -> plain agreement).
 * Public for U5 tamper testing. Returns 1 on pass, else 0 with MPC_PARTIES or
 * MPC_CHECK. */
int mpc_check(const MpcCircuit *c, Diag *diag);

/* Lowers every top-level MPC entry of M into PROG and runs mpc_check on each
 * circuit. Returns 1, or 0 after a diagnostic. */
int mpc_lower_program(Machine *m, MpcProgram *prog);

/* Writes PROG as notary-mpc v1 JSON. Returns 1, or 0 after a diagnostic. */
int mpc_write(const MpcProgram *prog, FILE *out, Diag *diag);

#endif

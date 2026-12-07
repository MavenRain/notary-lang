/* In-process E-5 / E-6 tamper fixture for fhe_check and mpc_check
 * (notary-lang S7 U5). Lowers examples/fhe-graph.lang and
 * examples/mpc-circuit.lang, checks that the clean graphs and circuits pass,
 * then changes one field of a lowered graph or circuit for each row and checks
 * that fhe_check / mpc_check refuses with the required code and message.
 * Each row restores the field; the clean checks run again at the end.
 * Prints `ok LABEL: CODE` per row and `s7 check rows: 44 checked`; exits 0
 * when all 44 rows pass, 1 on any miss. Run from the repo root. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "fhe.h"
#include "mpc.h"
#include "front/check.h"
#include "front/front.h"

#define S7_MAX_SRC (1u << 20)
#define S7_ROWS 44u

static unsigned s7_checked;

static int s7_load(Arena *a, const char *path, Machine *m, Diag *d) {
  DeclList decls;
  FILE *f = fopen(path, "rb");
  char *src;
  size_t len;
  if (f == NULL)
    return 0;
  src = malloc(S7_MAX_SRC);
  if (src == NULL) {
    fclose(f);
    return 0;
  }
  len = fread(src, 1u, S7_MAX_SRC - 1u, f);
  fclose(f);
  src[len] = '\0';
  /* SRC stays allocated: the declarations refer to it until exit. */
  return front_load(a, path, src, len, &decls, d) && check_program(a, &decls, m, d, CHECK_GUEST);
}

static int s7_refused(int passed, const Diag *d, const char *label, const char *code,
                      const char *part, int prefix) {
  int has;
  s7_checked++;
  if (passed) {
    printf("FAIL %s: expected %s, got ok\n", label, code);
    return 0;
  }
  if (d->code == NULL || strcmp(d->code, code) != 0) {
    printf("FAIL %s: expected %s, got %s\n", label, code, d->code ? d->code : "NULL");
    return 0;
  }
  if (prefix)
    has = strncmp(d->msg, part, strlen(part)) == 0;
  else
    has = strstr(d->msg, part) != NULL;
  if (!has) {
    printf("FAIL %s: message '%s' lacks '%s'\n", label, d->msg, part);
    return 0;
  }
  printf("ok %s: %s\n", label, code);
  return 1;
}

static int s7_passed(int passed, const Diag *d, const char *label) {
  s7_checked++;
  if (!passed) {
    printf("FAIL %s: expected pass, got %s (%s)\n", label, d->code ? d->code : "NULL", d->msg);
    return 0;
  }
  printf("ok %s: pass\n", label);
  return 1;
}

static int s7_fhe(const FheGraph *g, const char *label, const char *code, const char *part) {
  Diag d;
  diag_init(&d);
  return s7_refused(fhe_check(g, &d), &d, label, code, part, 0);
}

static int s7_fhe_clean(const FheGraph *g, const char *label) {
  Diag d;
  diag_init(&d);
  return s7_passed(fhe_check(g, &d), &d, label);
}

static int s7_mpc(const MpcCircuit *c, const char *label, const char *code, const char *part,
                  int prefix) {
  Diag d;
  diag_init(&d);
  return s7_refused(mpc_check(c, &d), &d, label, code, part, prefix);
}

static int s7_mpc_clean(const MpcCircuit *c, const char *label) {
  Diag d;
  diag_init(&d);
  return s7_passed(mpc_check(c, &d), &d, label);
}

static FheGraph *s7_graph(FheProgram *p, const char *name) {
  size_t i;
  for (i = 0u; i < p->graph_count; i++) {
    if (strcmp(p->graphs[i].name, name) == 0)
      return &p->graphs[i];
  }
  return NULL;
}

static MpcCircuit *s7_circuit(MpcProgram *p, const char *name) {
  size_t i;
  for (i = 0u; i < p->circuit_count; i++) {
    if (strcmp(p->circuits[i].name, name) == 0)
      return &p->circuits[i];
  }
  return NULL;
}

static int s7_fhe_node(const FheGraph *g, FheNodeOp op, uint32_t *out) {
  uint32_t i;
  for (i = 0u; i < g->node_count; i++) {
    if (g->nodes[i].op == op) {
      *out = i;
      return 1;
    }
  }
  return 0;
}

static int s7_fhe_input(const FheGraph *g, FheInKind kind, uint32_t *out) {
  uint32_t i;
  for (i = 0u; i < g->node_count; i++) {
    if (g->nodes[i].op == FHE_NODE_INPUT && g->nodes[i].input < g->input_count &&
        g->inputs[g->nodes[i].input] == kind) {
      *out = i;
      return 1;
    }
  }
  return 0;
}

/* Finds the gate with operation OP after SKIP earlier gates of that operation. */
static int s7_mpc_gate(const MpcCircuit *c, MpcGateOp op, uint32_t skip, uint32_t *out) {
  uint32_t i;
  for (i = 0u; i < c->gate_count; i++) {
    if (c->gates[i].op == op) {
      if (skip == 0u) {
        *out = i;
        return 1;
      }
      skip--;
    }
  }
  return 0;
}

static int s7_fhe_rows(FheProgram *fp) {
  FheGraph *g = s7_graph(fp, "gAnd");
  uint32_t ia = 0u, ib = 0u, nbk = 0u, nct = 0u, so;
  FheNode sn;
  char sc;
  int ok = 1;

  if (g == NULL || !s7_fhe_node(g, FHE_NODE_AND, &ia) || !s7_fhe_node(g, FHE_NODE_BOOT, &ib) ||
      !s7_fhe_input(g, FHE_IN_BK, &nbk) || !s7_fhe_input(g, FHE_IN_CT, &nct) ||
      g->nodes[ib].args[0] != ia || g->output_count != 1u || g->witness_count == 0u) {
    printf("FAIL fhe pick\n");
    return 0;
  }
  ok &= s7_fhe_clean(g, "fhe-clean");

  /* E-5 (a): the boot becomes a second gate on the unbooted gate. */
  sn = g->nodes[ib];
  g->nodes[ib].op = FHE_NODE_AND;
  g->nodes[ib].args[1] = ia;
  ok &= s7_fhe(g, "fhe-noise-depth2", "FHE_NOISE", "noise depth 2 at node");
  g->nodes[ib] = sn;

  /* E-5 (b): the output reads the gate, not its boot. */
  so = g->outputs[0];
  g->outputs[0] = ia;
  ok &= s7_fhe(g, "fhe-unbooted-output", "FHE_NOISE", "has no boot");
  g->outputs[0] = so;

  /* E-5 (b): a not node reads the gate. */
  sn = g->nodes[ib];
  g->nodes[ib].op = FHE_NODE_NOT;
  ok &= s7_fhe(g, "fhe-unbooted-not", "FHE_NOISE", "has no boot");
  g->nodes[ib] = sn;

  /* Structure: cycle (self ref) and forward ref. */
  sn = g->nodes[ib];
  g->nodes[ib].args[0] = ib;
  ok &= s7_fhe(g, "fhe-self-ref", "FHE_CHECK", "invalid ct arg");
  g->nodes[ib] = sn;

  sn = g->nodes[ia];
  g->nodes[ia].args[0] = g->node_count;
  ok &= s7_fhe(g, "fhe-forward-ref", "FHE_CHECK", "invalid ct arg");
  g->nodes[ia] = sn;

  /* Structure: a ct node as bk, a bk node as ct arg, an input index out of range. */
  sn = g->nodes[ia];
  g->nodes[ia].bk = nct;
  ok &= s7_fhe(g, "fhe-bk-kind", "FHE_CHECK", "invalid bk ref");
  g->nodes[ia] = sn;

  sn = g->nodes[ia];
  g->nodes[ia].args[0] = nbk;
  ok &= s7_fhe(g, "fhe-ct-kind", "FHE_CHECK", "invalid ct arg");
  g->nodes[ia] = sn;

  sn = g->nodes[nct];
  g->nodes[nct].input = g->input_count;
  ok &= s7_fhe(g, "fhe-input-range", "FHE_CHECK", "input index");
  g->nodes[nct] = sn;

  so = g->outputs[0];
  g->outputs[0] = g->node_count;
  ok &= s7_fhe(g, "fhe-output-range", "FHE_CHECK", "invalid ct node");
  g->outputs[0] = so;

  /* Plain agreement: a witness out bit that eval does not give. */
  sc = g->witness[0].out[0];
  g->witness[0].out[0] = (sc == '0') ? '1' : '0';
  ok &= s7_fhe(g, "fhe-witness-out", "FHE_CHECK", "disagrees");
  g->witness[0].out[0] = sc;

  sc = g->witness[0].in[0];
  g->witness[0].in[0] = '2';
  ok &= s7_fhe(g, "fhe-witness-in", "FHE_CHECK", "bad in bit string");
  g->witness[0].in[0] = sc;

  ok &= s7_fhe_clean(g, "fhe-clean-after");
  return ok;
}

static int s7_mpc_rows(MpcProgram *mp) {
  MpcCircuit *cm = s7_circuit(mp, "bnMul");
  MpcCircuit *c2 = s7_circuit(mp, "bnMulChain");
  MpcCircuit *cc = s7_circuit(mp, "bnCorruptMul");
  MpcCircuit *cb = s7_circuit(mp, "bnSelect");
  MpcCircuit *cg = s7_circuit(mp, "glMul");
  MpcWitnessRow *w;
  MpcVal sv;
  MpcGate sg;
  MpcBristolGate sbg;
  uint32_t su, g1 = 0u, g2 = 0u, gs = 0u, r;
  uint8_t sb;
  int ok = 1;

  if (cm == NULL || c2 == NULL || cc == NULL || cb == NULL || cg == NULL || cm->n != 2u ||
      cm->has_bristol || cm->bits != 0u || cm->witness_count == 0u ||
      cm->witness[0].share_count == 0u || cm->witness[0].mac_count == 0u ||
      !cm->witness[0].out_ok || !s7_mpc_gate(cm, MPC_GATE_MUL, 0u, &g1) ||
      cg->witness_count == 0u || cg->witness[0].share_count == 0u ||
      cg->field != MPC_FIELD_GOLDILOCKS || !cb->has_bristol || cb->bristol.gate_count == 0u ||
      !s7_mpc_gate(cb, MPC_GATE_SELECT, 0u, &gs)) {
    printf("FAIL mpc pick\n");
    return 0;
  }
  ok &= s7_mpc_clean(cm, "mpc-clean-bnMul");
  ok &= s7_mpc_clean(c2, "mpc-clean-bnMulChain");
  ok &= s7_mpc_clean(cc, "mpc-clean-bnCorruptMul");
  ok &= s7_mpc_clean(cb, "mpc-clean-bnSelect");
  ok &= s7_mpc_clean(cg, "mpc-clean-glMul");
  w = &cm->witness[0];

  /* Parties: n out of 2..8, then a key / x / m list that does not have n parts. */
  su = cm->n;
  cm->n = 1u;
  ok &= s7_mpc(cm, "mpc-n-low", "MPC_PARTIES", "party count", 0);
  cm->n = 9u;
  ok &= s7_mpc(cm, "mpc-n-high", "MPC_PARTIES", "party count", 0);
  cm->n = su;

  su = w->key_len;
  w->key_len = su - 1u;
  ok &= s7_mpc(cm, "mpc-key-len", "MPC_PARTIES", "key length", 0);
  w->key_len = su;

  su = w->shares[0].x_len;
  w->shares[0].x_len = su - 1u;
  ok &= s7_mpc(cm, "mpc-x-len", "MPC_PARTIES", "witness[0]", 0);
  w->shares[0].x_len = su;

  su = w->shares[0].m_len;
  w->shares[0].m_len = su - 1u;
  ok &= s7_mpc(cm, "mpc-m-len", "MPC_PARTIES", "witness[0]", 0);
  w->shares[0].m_len = su;

  /* E-6: a changed MAC part (the row says ok), a changed mac trace entry. */
  sv = w->shares[0].m[0];
  w->shares[0].m[0].w[0] ^= 1u;
  ok &= s7_mpc(cm, "mpc-m-tamper", "MPC_CHECK", "mac", 0);
  w->shares[0].m[0] = sv;

  sv = w->mac[0];
  w->mac[0].w[0] ^= 1u;
  ok &= s7_mpc(cm, "mpc-mac-tamper", "MPC_CHECK", "mac", 0);
  w->mac[0] = sv;

  /* Plain agreement: a changed out value, an ok row that says abort. */
  sv = w->out_val;
  w->out_val.w[0] ^= 1u;
  ok &= s7_mpc(cm, "mpc-out-value", "MPC_CHECK", "out disagrees", 0);
  w->out_val = sv;

  sb = w->out_ok;
  w->out_ok = 0u;
  ok &= s7_mpc(cm, "mpc-out-status", "MPC_CHECK", "out disagrees", 0);
  w->out_ok = sb;

  /* Structure: a field element >= p, a gate that reads its own index. */
  sv = w->shares[0].x[0];
  w->shares[0].x[0].w[3] = 0xffffffffffffffffULL;
  ok &= s7_mpc(cm, "mpc-fe-range", "MPC_CHECK", ">= p", 0);
  w->shares[0].x[0] = sv;

  sg = cm->gates[g1];
  cm->gates[g1].args[0] = g1;
  ok &= s7_mpc(cm, "mpc-forward-ref", "MPC_CHECK", "arg ref out of range", 0);
  cm->gates[g1] = sg;

  /* Bristol: a section in a circuit with 0 bits. */
  sb = cm->has_bristol;
  cm->has_bristol = 1u;
  ok &= s7_mpc(cm, "bristol-bits0-section", "MPC_CHECK", "bristol", 1);
  cm->has_bristol = sb;

  /* Structure: 2 mul gates with the same triple. */
  if (!s7_mpc_gate(c2, MPC_GATE_MUL, 0u, &g1) || !s7_mpc_gate(c2, MPC_GATE_MUL, 1u, &g2)) {
    printf("FAIL mpc pick: bnMulChain has no 2 mul gates\n");
    return 0;
  }
  sg = c2->gates[g2];
  c2->gates[g2].triple = c2->gates[g1].triple;
  ok &= s7_mpc(c2, "mpc-triple-reuse", "MPC_CHECK", "already used", 0);
  c2->gates[g2] = sg;

  /* E-6: an abort row of the corrupt circuit that says ok. */
  for (r = 0u; r < cc->witness_count && cc->witness[r].out_ok; r++) {
  }
  if (r == cc->witness_count) {
    printf("FAIL mpc pick: bnCorruptMul has no abort row\n");
    return 0;
  }
  cc->witness[r].out_ok = 1u;
  ok &= s7_mpc(cc, "mpc-corrupt-ok", "MPC_CHECK", "witness says ok", 0);
  cc->witness[r].out_ok = 0u;

  /* Structure, Goldilocks: a second limb that is not 0. */
  w = &cg->witness[0];
  sv = w->shares[0].x[0];
  w->shares[0].x[0].w[1] = 1u;
  ok &= s7_mpc(cg, "mpc-gl-fe-range", "MPC_CHECK", ">= p", 0);
  w->shares[0].x[0] = sv;

  /* Bristol: no section with bits > 0, W != B + G, a bad output wire, an
   * unwritten operand wire, EQ constant 2, select.wire >= O. */
  cb->has_bristol = 0u;
  ok &= s7_mpc(cb, "bristol-missing-section", "MPC_CHECK", "bristol", 1);
  cb->has_bristol = 1u;

  su = cb->bristol.wire_count;
  cb->bristol.wire_count = su + 1u;
  ok &= s7_mpc(cb, "bristol-wire-count", "MPC_CHECK", "bristol", 1);
  cb->bristol.wire_count = su;

  sbg = cb->bristol.gates[0];
  cb->bristol.gates[0].out_wire = sbg.out_wire + 1u;
  ok &= s7_mpc(cb, "bristol-out-wire", "MPC_CHECK", "bristol", 1);
  cb->bristol.gates[0] = sbg;

  cb->bristol.gates[0].op = MPC_BR_INV;
  cb->bristol.gates[0].in_a = cb->bristol.wire_count;
  ok &= s7_mpc(cb, "bristol-unwritten-wire", "MPC_CHECK", "bristol", 1);
  cb->bristol.gates[0] = sbg;

  cb->bristol.gates[0].op = MPC_BR_EQ;
  cb->bristol.gates[0].in_a = 2u;
  ok &= s7_mpc(cb, "bristol-eq-const", "MPC_CHECK", "bristol", 1);
  cb->bristol.gates[0] = sbg;

  sg = cb->gates[gs];
  cb->gates[gs].wire = cb->bristol.out_count;
  ok &= s7_mpc(cb, "bristol-select-wire", "MPC_CHECK", "bristol", 1);
  cb->gates[gs] = sg;

  ok &= s7_mpc_clean(cm, "mpc-clean-after-bnMul");
  ok &= s7_mpc_clean(c2, "mpc-clean-after-bnMulChain");
  ok &= s7_mpc_clean(cc, "mpc-clean-after-bnCorruptMul");
  ok &= s7_mpc_clean(cb, "mpc-clean-after-bnSelect");
  ok &= s7_mpc_clean(cg, "mpc-clean-after-glMul");
  return ok;
}

int main(void) {
  Arena fa, ma;
  Diag d;
  Machine m;
  FheProgram fp;
  MpcProgram mp;
  int ok = 1;

  arena_init(&fa, 1u << 27);
  diag_init(&d);
  if (!s7_load(&fa, "examples/fhe-graph.lang", &m, &d) || !fhe_lower_program(&m, &fp)) {
    printf("FAIL fhe load: %s (%s)\n", d.code ? d.code : "NULL", d.msg);
    ok = 0;
  } else {
    ok &= s7_fhe_rows(&fp);
  }

  arena_init(&ma, 1u << 27);
  diag_init(&d);
  if (!s7_load(&ma, "examples/mpc-circuit.lang", &m, &d) || !mpc_lower_program(&m, &mp)) {
    printf("FAIL mpc load: %s (%s)\n", d.code ? d.code : "NULL", d.msg);
    ok = 0;
  } else {
    ok &= s7_mpc_rows(&mp);
  }

  printf("s7 check rows: %u checked\n", s7_checked);
  arena_release(&ma);
  arena_release(&fa);
  return (ok && s7_checked == S7_ROWS) ? 0 : 1;
}

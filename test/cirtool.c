/* In-process E-4 negative witness fixture for cir_check (notary-lang S6 U5).
 * Lowers one BN254 PLONKish circuit and one Goldilocks AIR circuit, mutates
 * each witness or lookup in 8 distinct failure modes, and checks that
 * cir_check refuses every case with CIRCUIT_UNSAT.
 * Prints `ok LABEL: CODE` per row and `cir unsat rows: 8 checked`; exits 0
 * when all 8 rows pass, 1 on any miss. */
#include <stdio.h>
#include <string.h>

#include "cir.h"
#include "front/check.h"
#include "front/front.h"

static int load_prog(Arena *a, const char *src, Machine *m, Diag *d) {
  DeclList decls;
  return front_load(a, "cirtool.lang", src, strlen(src), &decls, d) &&
         check_program(a, &decls, m, d, CHECK_GUEST);
}

static int want_unsat(const CirCircuit *c, const char *label, unsigned *checked) {
  Diag d;
  (*checked)++;
  diag_init(&d);
  if (cir_check(c, &d)) {
    printf("FAIL %s: expected CIRCUIT_UNSAT, got ok\n", label);
    return 0;
  }
  if (d.code == NULL || strcmp(d.code, "CIRCUIT_UNSAT") != 0) {
    printf("FAIL %s: expected CIRCUIT_UNSAT, got %s\n", label, d.code ? d.code : "NULL");
    return 0;
  }
  printf("ok %s: %s\n", label, d.code);
  return 1;
}

int main(void) {
  const char *bn_src =
      "def r : F BN254 -> F BN254 -> Type 0 := fun (p : F BN254) => fun (w : F BN254) => Path (F BN254) (fMul BN254 w w) p\n"
      "def pr : Proof := zkProve (F BN254) (F BN254) r (mkStmt (F BN254) 9) (mkWitness (F BN254) 3) refl\n";
  const char *gl_src =
      "def r : F Goldilocks -> U32 -> Type 0 := fun (p : F Goldilocks) => fun (w : U32) => Path (F Goldilocks) (fFromU64 Goldilocks (u32ToU64 w)) p\n"
      "def pr : Proof := zkProve (F Goldilocks) U32 r (mkStmt (F Goldilocks) 7) (mkWitness U32 7) refl\n";
  Arena a;
  Diag d;
  Machine m;
  CirProgram cp;
  CirVal saved;
  unsigned checked = 0u;
  int ok = 1;

  arena_init(&a, 1u << 26);
  diag_init(&d);
  if (!load_prog(&a, bn_src, &m, &d) || !circuit_lower_program(&m, CIR_MODE_PLONKISH, &cp) ||
      cp.circuit_count != 1u || cp.circuits[0].advice_count <= 2u ||
      cp.circuits[0].rows <= 2u || cp.circuits[0].instance_count == 0u) {
    printf("FAIL bn load\n");
    arena_release(&a);
    return 1;
  }

  /* 1. Corrupt advice c on mul row: gate arith fails. */
  saved = cp.circuits[0].advice[2][2];
  cp.circuits[0].advice[2][2] = cir_val_u64(CIR_FIELD_BN254, 10u);
  ok &= want_unsat(&cp.circuits[0], "bn-gate-arith", &checked);
  cp.circuits[0].advice[2][2] = saved;

  /* 2. Corrupt instance[0][0]: pub-to-instance copy fails. */
  saved = cp.circuits[0].instance[0][0];
  cp.circuits[0].instance[0][0] = cir_val_u64(CIR_FIELD_BN254, 10u);
  ok &= want_unsat(&cp.circuits[0], "bn-copy", &checked);
  cp.circuits[0].instance[0][0] = saved;

  /* 3. Non-canonical BN254 word (>= r). */
  saved = cp.circuits[0].advice[0][0];
  cp.circuits[0].advice[0][0].w[3] = 0xffffffffffffffffULL;
  ok &= want_unsat(&cp.circuits[0], "bn-noncanonical", &checked);
  cp.circuits[0].advice[0][0] = saved;

  /* 4. Synthetic lookup failure. */
  {
    CirExpr in_e, tab_e;
    const CirExpr *ins[1], *tabs[1];
    CirLookup lk;
    memset(&in_e, 0, sizeof in_e);
    in_e.kind = CIR_EXPR_QUERY;
    in_e.col_kind = CIR_COL_ADVICE;
    in_e.col = 0u;
    memset(&tab_e, 0, sizeof tab_e);
    tab_e.kind = CIR_EXPR_CONST;
    tab_e.val = cir_val_zero();
    ins[0] = &in_e;
    tabs[0] = &tab_e;
    lk.name = "test_lk";
    lk.inputs = ins;
    lk.tables = tabs;
    lk.width = 1u;
    cp.circuits[0].lookups = &lk;
    cp.circuits[0].lookup_count = 1u;
    ok &= want_unsat(&cp.circuits[0], "bn-lookup", &checked);
    cp.circuits[0].lookups = NULL;
    cp.circuits[0].lookup_count = 0u;
  }

  /* 5-8. Goldilocks AIR: boundary, transition hold, range bit, non-canonical. */
  diag_init(&d);
  if (!load_prog(&a, gl_src, &m, &d) || !circuit_lower_program(&m, CIR_MODE_AIR, &cp) ||
      cp.circuit_count != 1u || cp.circuits[0].advice_count <= 2u ||
      cp.circuits[0].rows <= 31u || cp.circuits[0].instance_count == 0u) {
    printf("FAIL gl load\n");
    arena_release(&a);
    return 1;
  }

  saved = cp.circuits[0].instance[0][0];
  cp.circuits[0].instance[0][0] = cir_val_u64(CIR_FIELD_GOLDILOCKS, 8u);
  ok &= want_unsat(&cp.circuits[0], "gl-boundary", &checked);
  cp.circuits[0].instance[0][0] = saved;

  saved = cp.circuits[0].advice[1][5];
  cp.circuits[0].advice[1][5] = cir_val_u64(CIR_FIELD_GOLDILOCKS, 8u);
  ok &= want_unsat(&cp.circuits[0], "gl-hold-transition", &checked);
  cp.circuits[0].advice[1][5] = saved;

  saved = cp.circuits[0].advice[2][31];
  cp.circuits[0].advice[2][31] = cir_val_u64(CIR_FIELD_GOLDILOCKS, 2u);
  ok &= want_unsat(&cp.circuits[0], "gl-bit-gate", &checked);
  cp.circuits[0].advice[2][31] = saved;

  saved = cp.circuits[0].advice[0][0];
  cp.circuits[0].advice[0][0].w[0] = 0xffffffff00000001ULL;
  ok &= want_unsat(&cp.circuits[0], "gl-noncanonical", &checked);
  cp.circuits[0].advice[0][0] = saved;

  printf("cir unsat rows: %u checked\n", checked);
  arena_release(&a);
  return (ok && checked == 8u) ? 0 : 1;
}

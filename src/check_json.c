/* Structured JSON output and hint table for `langc check --json` (S10 U2).
   See src/check_json.h and docs/CHECK-JSON.md. Pure C99, TinyCC clean. */
#include "check_json.h"

#include <string.h>

#include "front/front.h"

typedef struct {
  const char *code;
  const char *hint;
} HintRow;

static const char HINT_FALLBACK[] =
  "Read the message, correct the named definition, then run langc check again.";

/* Strictly sorted by code (strcmp order). 84 rows = 81 literal codes in
   src/front, src/db/query.c, and src/main.c, plus GOV_MODEL_FMT (nmod_code),
   GOV_PROOF (src/gov/proof.c), and FMT_DIFF (langc fmt --check). */
static const HintRow HINT_TABLE[] = {
  {"BLOCK_ORDER", "Reorder the mutual block or reference only earlier sorts of the block in the header."},
  {"BYTES_LEN", "Pad or trim the hex literal so its digit count matches the required byte length."},
  {"BYTES_RANGE", "Reduce the Bytes length argument so it stays within the maximum byte bound."},
  {"CHECK_DEPTH", "Split the deeply nested term into smaller helper definitions."},
  {"CIRCUIT_ENTRY", "Provide a valid non-law-only circuit entry with closed field arguments."},
  {"CIRCUIT_FIELD", "Change the circuit field type to match the target backend field."},
  {"CIRCUIT_LOWER", "Simplify the circuit definition so it stays within the wire and gate limits."},
  {"CIRCUIT_UNCONSTRAINED", "Bind every circuit witness cell in a polynomial or copy constraint."},
  {"CIRCUIT_UNSAT", "Fix the witness values and circuit constraints so every gate and lookup holds."},
  {"DB", "Check that the SQLite database path is accessible and holds a valid notary schema."},
  {"DOMAIN_FAMILY", "Fix the domain family declaration so its recursive fields satisfy strict positivity and parameter rules."},
  {"EVAL_ARGS", "Pass the expected number and types of Nat or Flag arguments to langc eval."},
  {"EVAL_DEPTH", "Reduce the evaluation or lowering nesting depth by factoring the term."},
  {"EVAL_ENTRY", "Name an existing program definition that evaluates to a printable value."},
  {"EVAL_FUEL", "Reduce the work of the normalization step so evaluation finishes within the fuel limit."},
  {"EVAL_PRINT", "Evaluate a definition whose normal form has a surface syntax representation."},
  {"FHE_CHECK", "Ensure the FHE circuit graph is non-empty and passes structural validation."},
  {"FHE_ENTRY", "Rewrite the FHE entry as a non-law-only definition with supported FHE types."},
  {"FHE_LOWER", "Reduce the number of FHE gates so the lowered graph stays within the node limit."},
  {"FHE_NOISE", "Reduce the multiplicative depth of the FHE expression to stay within the noise budget."},
  {"FIELD_RANGE", "Reduce the field literal so its value is strictly below the field modulus."},
  {"FIN_CASE", "Fix the failing branch of finCase so every Fin index satisfies the target type."},
  {"FIN_RANGE", "Use a closed Nat literal strictly smaller than the Fin bound."},
  {"FMT_DIFF", "Run langc fmt on the file and write the canonical output back to disk."},
  {"GLUE_BINDER", "Replace the Glue branch binder with _ because a Glue branch cannot use the tube variable."},
  {"GLUE_BOUNDARY", "Adjust the glue base term so unglue matches the branch where each face key holds."},
  {"GLUE_EQUIV", "Give each Glue branch a pair pack T e where T has type Type 0 and e is an Equiv."},
  {"GOV_AMEND", "Fix the governance amendment entry or database state so the winning candidate passes re-check."},
  {"GOV_LIMIT", "Keep governance max_tok, population, and generation bounds within the permitted limits."},
  {"GOV_MEM", "Lower the model size, max_tok, or population so peak governance memory fits within the E-8 budget."},
  {"GOV_MODEL_FMT", "Supply a valid NMOD v1 binary model file with a well-formed header and weights."},
  {"GOV_MODEL_SIZE", "Match the --model file size to the static Model byte count within the allowed range."},
  {"GOV_PROOF", "Adjust the governance scorer, population, or floor so a valid candidate meets the proof constraints."},
  {"GOV_SCORER", "Supply a valid SCORER v1 file with NSCR magic, version 1, and matching weight bytes."},
  {"HCOMP_CAP", "Match the hcomp base term to each tube branch evaluated at i0."},
  {"HCOMP_UNIVERSE", "Keep hcomp universe arguments at Type 0 where Glue is supported."},
  {"HIT_BOUNDARY", "Align the higher inductive constructor boundary fields with the earlier recursive fields."},
  {"HIT_INDEX", "Give each path constructor boundary term the same family index as the constructor result."},
  {"INTERNAL", "Report this internal compiler fault along with the minimal failing program."},
  {"INTERVAL_TYPE", "Bind interval variables only in path abstractions or PathP lines, not as ordinary types."},
  {"IO", "Verify that the input and output paths exist and have the required permissions."},
  {"IO_SIZE", "Reduce the source file size so it does not exceed the maximum byte limit."},
  {"LEX_CHAR", "Remove the unexpected character or use lowercase hex digits after 0x."},
  {"LEX_HEX_RANGE", "Shorten the hex literal so its digit count stays within the lexer limit."},
  {"LEX_NAT_RANGE", "Use a Nat literal that fits in an unsigned 64-bit integer."},
  {"MPC_CHECK", "Ensure every MPC circuit gate and witness value is canonical and valid."},
  {"MPC_ENTRY", "Rewrite the MPC entry as a non-law-only definition with supported MPC types."},
  {"MPC_LOWER", "Simplify the MPC definition so the lowered circuit stays within the gate and name limits."},
  {"MPC_PARTIES", "Set the MPC party count within the supported range."},
  {"NAME_UNKNOWN", "Declare the referenced name earlier in the file or correct its spelling."},
  {"OOM", "Reduce the program size or term expansion so it fits within the arena memory budget."},
  {"PARSE_DEPTH", "Flatten the nested expression into helper definitions to stay below the parser depth limit."},
  {"PARSE_EXPECT", "Fix the syntax error at the reported line and column to match the expected token."},
  {"PATH_END", "Update the path body so its endpoints at i0 and i1 normalize to the declared type."},
  {"PATH_UIP", "Provide an explicit path witness instead of relying on uniqueness of identity proofs."},
  {"QUERY_SIG", "Provide a non-empty closed Notary type expression with balanced parentheses and no declaration tokens."},
  {"REFUSE_AXIOM", "Replace the axiom with a proved def using an explicit term."},
  {"REFUSE_CELL", "Replace cons-list primitives with FreeMon operations from the domain."},
  {"REFUSE_DATA", "Remove family, cofamily, and law def declarations from guest programs and use domain types."},
  {"REFUSE_HISTORY_WRITE", "Do not write to or bypass history fields outside the checked state transition rules."},
  {"REFUSE_KIT", "Avoid kit-only primitives in guest code or run with langc --kit for kit tests."},
  {"REFUSE_LAW", "Give the definition a Path or Trunc1 return type or remove the law-only reference."},
  {"REFUSE_LOWER", "Rewrite the entry using first-order operations supported by the target lowering pass."},
  {"REFUSE_MAP", "Use Nat as the key type of Map."},
  {"REFUSE_NAME", "Rename the identifier so it does not use a forbidden or reserved name."},
  {"REFUSE_PARTIAL", "Replace the partial operation with its total counterpart using explicit proof evidence."},
  {"REFUSE_REC", "Remove recursion and forward references by defining helpers earlier and using fold or unfold."},
  {"REFUSE_RUNTIME_CLOSURE", "Inline or specialize the higher-order function so no closure survives to run time."},
  {"REFUSE_RUNTIME_TREE", "Keep folds over recursive trees static or rewrite the entry without runtime tree folds."},
  {"REFUSE_SIG", "Give the named governance or domain slot the exact type required by the signature."},
  {"REFUSE_STATE", "Declare at most one parameterless single-constructor state named State with first-order fields and Nat history fields."},
  {"REFUSE_TIME", "Replace the wall-clock time word with an operation-count name such as len r."},
  {"REFUSE_TRAP", "Obtain overflow or slice evidence dynamically via addFits, mulFits, sliceFits, or nonZero."},
  {"SYSTEM_COVER", "Add system branches so the join of the face keys covers the required face."},
  {"SYSTEM_OVERLAP", "Make overlapping system branches agree wherever their face keys both hold."},
  {"TRANSP_LINE", "Ensure the type line passed to transp is constant on the face where phi holds."},
  {"TYPE_ARITY", "Pass the exact number of arguments required by the primitive or constructor."},
  {"TYPE_INFER", "Add an explicit type annotation so the bidirectional checker can infer the term type."},
  {"TYPE_MISMATCH", "Change the term or its declared type annotation so both normalize to the same type."},
  {"TYPE_NOT_FUNCTION", "Remove the extra argument or apply a term that has a function type."},
  {"TYPE_UNIVERSE", "Lower the universe level so it stays within Type 0 or Type 1."},
  {"UNGLUE_TYPE", "Pass a term whose type normalizes to Glue A phi sys to unglue."},
  {"USAGE", "Check the langc command, flags, and positional arguments against the usage message."},
  {"WORD_RANGE", "Reduce the literal so it fits in the target U32 or U64 integer range."},
};

#define HINT_TABLE_COUNT (sizeof HINT_TABLE / sizeof HINT_TABLE[0])

static int is_utf8_cont(unsigned char b) {
  return b >= 0x80u && b <= 0xBFu;
}

/* Returns the length (2, 3, or 4) of a valid multi-byte UTF-8 sequence at P
   within REM available bytes, or 0 when P does not start a valid sequence. */
static size_t utf8_multi_len_n(const unsigned char *p, size_t rem) {
  unsigned char b0;
  if (rem == 0u) return 0u;
  b0 = p[0];
  if (b0 >= 0xC2u && b0 <= 0xDFu) {
    return rem >= 2u && is_utf8_cont(p[1]) ? 2u : 0u;
  }
  if (b0 >= 0xE0u && b0 <= 0xEFu) {
    unsigned char b1;
    int ok1;
    if (rem < 3u) return 0u;
    b1 = p[1];
    if (b0 == 0xE0u) {
      ok1 = b1 >= 0xA0u && b1 <= 0xBFu;
    } else if (b0 == 0xEDu) {
      ok1 = b1 >= 0x80u && b1 <= 0x9Fu;
    } else {
      ok1 = is_utf8_cont(b1);
    }
    return ok1 && is_utf8_cont(p[2]) ? 3u : 0u;
  }
  if (b0 >= 0xF0u && b0 <= 0xF4u) {
    unsigned char b1;
    int ok1;
    if (rem < 4u) return 0u;
    b1 = p[1];
    if (b0 == 0xF0u) {
      ok1 = b1 >= 0x90u && b1 <= 0xBFu;
    } else if (b0 == 0xF4u) {
      ok1 = b1 >= 0x80u && b1 <= 0x8Fu;
    } else {
      ok1 = is_utf8_cont(b1);
    }
    return ok1 && is_utf8_cont(p[2]) && is_utf8_cont(p[3]) ? 4u : 0u;
  }
  return 0u;
}

void check_json_string_n(FmtBuf *out, const char *text, size_t len) {
  static const char HEX[] = "0123456789abcdef";
  static const unsigned char FFFD[3] = {0xEFu, 0xBFu, 0xBDu};
  const unsigned char *p = (const unsigned char *)(text == NULL ? "" : text);
  size_t i = 0u;
  if (text == NULL) len = 0u;

  fmt_buf_put(out, "\"", 1u);
  while (i < len && !out->failed) {
    unsigned char b = p[i];
    if (b < 0x80u) {
      if (b == '"') {
        fmt_buf_put(out, "\\\"", 2u);
      } else if (b == '\\') {
        fmt_buf_put(out, "\\\\", 2u);
      } else if (b == '\n') {
        fmt_buf_put(out, "\\n", 2u);
      } else if (b == '\r') {
        fmt_buf_put(out, "\\r", 2u);
      } else if (b == '\t') {
        fmt_buf_put(out, "\\t", 2u);
      } else if (b < 0x20u) {
        char esc[6];
        esc[0] = '\\';
        esc[1] = 'u';
        esc[2] = '0';
        esc[3] = '0';
        esc[4] = HEX[(b >> 4) & 0xFu];
        esc[5] = HEX[b & 0xFu];
        fmt_buf_put(out, esc, 6u);
      } else {
        char ch = (char)b;
        fmt_buf_put(out, &ch, 1u);
      }
      i++;
    } else {
      size_t n = utf8_multi_len_n(p + i, len - i);
      if (n > 0u) {
        fmt_buf_put(out, (const char *)(p + i), n);
        i += n;
      } else {
        fmt_buf_put(out, (const char *)FFFD, 3u);
        i++;
      }
    }
  }
  fmt_buf_put(out, "\"", 1u);
}

void check_json_string(FmtBuf *out, const char *text) {
  check_json_string_n(out, text, text == NULL ? 0u : strlen(text));
}

const char *check_json_hint(const char *code) {
  size_t i;
  if (code == NULL || code[0] == '\0') return HINT_FALLBACK;
  for (i = 0u; i < HINT_TABLE_COUNT; i++) {
    int cmp = strcmp(HINT_TABLE[i].code, code);
    if (cmp == 0) return HINT_TABLE[i].hint;
    if (cmp > 0) break;
  }
  return HINT_FALLBACK;
}

void check_json_line(FmtBuf *out, int ok, const CheckCounts *counts, const Diag *diag) {
  CheckCounts zero = {0u, 0u, 0u};
  const CheckCounts *c = counts == NULL ? &zero : counts;

  fmt_buf_puts(out, "{\"schema\":\"notary-check-v1\",\"ok\":");
  fmt_buf_puts(out, ok ? "true" : "false");
  fmt_buf_puts(out, ",\"counts\":{\"parsed\":");
  fmt_buf_u64(out, c->parsed);
  fmt_buf_puts(out, ",\"typed\":");
  fmt_buf_u64(out, c->typed);
  fmt_buf_puts(out, ",\"laws\":");
  fmt_buf_u64(out, c->laws);
  fmt_buf_puts(out, "},\"diagnostics\":[");
  if (!ok && diag != NULL && diag->set) {
    const char *code = diag->code != NULL ? diag->code : "";
    const char *def = (diag->def[0] == '\0' || strcmp(diag->def, "-") == 0) ? "" : diag->def;
    fmt_buf_puts(out, "{\"code\":");
    check_json_string(out, code);
    fmt_buf_puts(out, ",\"def\":");
    check_json_string(out, def);
    fmt_buf_puts(out, ",\"message\":");
    check_json_string(out, diag->msg);
    fmt_buf_puts(out, ",\"hint\":");
    check_json_string(out, check_json_hint(code));
    fmt_buf_put(out, "}", 1u);
  }
  fmt_buf_puts(out, "]}\n");
}

int check_json_run(Arena *arena, CheckMode mode, const char *source, const char *text, size_t len, FmtBuf *out, Diag *diag) {
  DeclList decls;
  Machine machine;
  CheckCounts counts;
  int ok = 0;

  memset(&decls, 0, sizeof decls);
  memset(&machine, 0, sizeof machine);
  memset(&counts, 0, sizeof counts);
  fmt_buf_init(out, arena);

  if (front_load(arena, source, text, len, &decls, diag)) {
    size_t i;
    for (i = 0u; i < decls.count; i++) {
      if (decls.items[i].origin == ORIGIN_PROGRAM) counts.parsed++;
    }
    ok = check_program(arena, &decls, &machine, diag, mode);
    if (machine.defs != NULL) {
      uint32_t j;
      for (j = 0u; j < machine.def_count; j++) {
        if (machine.defs[j].origin == ORIGIN_PROGRAM) counts.typed++;
      }
      counts.laws = check_law_count(&machine);
    }
  }
  check_json_line(out, ok, &counts, ok ? NULL : diag);
  return ok ? 0 : 1;
}

size_t check_json_hint_count(void) {
  return HINT_TABLE_COUNT;
}

const char *check_json_hint_code_at(size_t index) {
  return index < HINT_TABLE_COUNT ? HINT_TABLE[index].code : NULL;
}

const char *check_json_hint_text_at(size_t index) {
  return index < HINT_TABLE_COUNT ? HINT_TABLE[index].hint : NULL;
}

const char *check_json_hint_fallback(void) {
  return HINT_FALLBACK;
}

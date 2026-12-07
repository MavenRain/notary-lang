/* notary-fhe v1 JSON printer (S7 U3).
 * Layout and field order follow u3-design.md section 4 and src/plonkish.c.
 * C99 and TinyCC safe: no 128-bit integers, exhaustive enum switches. */
#include "fhe.h"

#include <string.h>

static int fhe_io_fail(Diag *diag) {
  return diag_fail(diag, "IO", NULL, "failed to write fhe json");
}

static int fhe_put_raw(FILE *out, const char *s, Diag *diag) {
  if (fputs(s, out) == EOF)
    return fhe_io_fail(diag);
  return 1;
}

static int fhe_put_ch(FILE *out, int ch, Diag *diag) {
  if (fputc(ch, out) == EOF)
    return fhe_io_fail(diag);
  return 1;
}

static int fhe_put_u32(FILE *out, uint32_t v, Diag *diag) {
  if (fprintf(out, "%u", (unsigned)v) < 0)
    return fhe_io_fail(diag);
  return 1;
}

/* Writes a u64 as canonical decimal digits inside JSON quotes, portable on tcc and clang. */
static int fhe_put_u64_str(FILE *out, uint64_t v, Diag *diag) {
  char buf[24];
  size_t pos = sizeof buf;
  buf[--pos] = '\0';
  if (v == 0u) {
    buf[--pos] = '0';
  } else {
    while (v > 0u) {
      buf[--pos] = (char)('0' + (unsigned)(v % 10u));
      v /= 10u;
    }
  }
  return fhe_put_ch(out, '"', diag) && fhe_put_raw(out, buf + pos, diag) && fhe_put_ch(out, '"', diag);
}

static int fhe_put_name(FILE *out, const char *s, const char *def, Diag *diag) {
  size_t i;
  if (s == NULL || s[0] == '\0')
    return diag_fail(diag, "FHE_LOWER", def, "empty graph name in fhe json");
  if (!fhe_put_ch(out, '"', diag))
    return 0;
  for (i = 0u; s[i] != '\0'; i++) {
    unsigned char ch = (unsigned char)s[i];
    if (i >= 255u)
      return diag_fail(diag, "FHE_LOWER", def, "graph name exceeds 255 bytes");
    if (ch < 0x20u || ch == '\\' || ch == '"')
      return diag_fail(diag, "FHE_LOWER", def, "unsupported character in graph name");
    if (fputc((int)ch, out) == EOF)
      return fhe_io_fail(diag);
  }
  return fhe_put_ch(out, '"', diag);
}

static int fhe_put_bits(FILE *out, const char *s, const char *def, Diag *diag) {
  size_t i;
  if (s == NULL)
    return diag_fail(diag, "FHE_CHECK", def, "null bit string in fhe json");
  if (!fhe_put_ch(out, '"', diag))
    return 0;
  for (i = 0u; s[i] != '\0'; i++) {
    if (s[i] != '0' && s[i] != '1')
      return diag_fail(diag, "FHE_CHECK", def, "invalid bit character in witness");
    if (fputc((int)(unsigned char)s[i], out) == EOF)
      return fhe_io_fail(diag);
  }
  return fhe_put_ch(out, '"', diag);
}

static int fhe_put_node(FILE *out, const FheNode *n, Diag *diag) {
  switch (n->op) {
    case FHE_NODE_INPUT:
      return fhe_put_raw(out, "{\"op\":\"input\",\"input\":", diag) &&
             fhe_put_u32(out, n->input, diag) &&
             fhe_put_ch(out, '}', diag);
    case FHE_NODE_CONST:
      return fhe_put_raw(out, "{\"op\":\"const\",\"key\":", diag) &&
             fhe_put_u64_str(out, n->key, diag) &&
             fhe_put_raw(out, ",\"bit\":", diag) &&
             fhe_put_u32(out, (uint32_t)n->bit, diag) &&
             fhe_put_ch(out, '}', diag);
    case FHE_NODE_BK:
      return fhe_put_raw(out, "{\"op\":\"bk\",\"key\":", diag) &&
             fhe_put_u64_str(out, n->key, diag) &&
             fhe_put_ch(out, '}', diag);
    case FHE_NODE_NOT:
      return fhe_put_raw(out, "{\"op\":\"not\",\"args\":[", diag) &&
             fhe_put_u32(out, n->args[0], diag) &&
             fhe_put_raw(out, "]}", diag);
    case FHE_NODE_AND:
      return fhe_put_raw(out, "{\"op\":\"and\",\"bk\":", diag) &&
             fhe_put_u32(out, n->bk, diag) &&
             fhe_put_raw(out, ",\"args\":[", diag) &&
             fhe_put_u32(out, n->args[0], diag) &&
             fhe_put_ch(out, ',', diag) &&
             fhe_put_u32(out, n->args[1], diag) &&
             fhe_put_raw(out, "]}", diag);
    case FHE_NODE_OR:
      return fhe_put_raw(out, "{\"op\":\"or\",\"bk\":", diag) &&
             fhe_put_u32(out, n->bk, diag) &&
             fhe_put_raw(out, ",\"args\":[", diag) &&
             fhe_put_u32(out, n->args[0], diag) &&
             fhe_put_ch(out, ',', diag) &&
             fhe_put_u32(out, n->args[1], diag) &&
             fhe_put_raw(out, "]}", diag);
    case FHE_NODE_XOR:
      return fhe_put_raw(out, "{\"op\":\"xor\",\"bk\":", diag) &&
             fhe_put_u32(out, n->bk, diag) &&
             fhe_put_raw(out, ",\"args\":[", diag) &&
             fhe_put_u32(out, n->args[0], diag) &&
             fhe_put_ch(out, ',', diag) &&
             fhe_put_u32(out, n->args[1], diag) &&
             fhe_put_raw(out, "]}", diag);
    case FHE_NODE_MUX:
      return fhe_put_raw(out, "{\"op\":\"mux\",\"bk\":", diag) &&
             fhe_put_u32(out, n->bk, diag) &&
             fhe_put_raw(out, ",\"args\":[", diag) &&
             fhe_put_u32(out, n->args[0], diag) &&
             fhe_put_ch(out, ',', diag) &&
             fhe_put_u32(out, n->args[1], diag) &&
             fhe_put_ch(out, ',', diag) &&
             fhe_put_u32(out, n->args[2], diag) &&
             fhe_put_raw(out, "]}", diag);
    case FHE_NODE_BOOT:
      return fhe_put_raw(out, "{\"op\":\"boot\",\"bk\":", diag) &&
             fhe_put_u32(out, n->bk, diag) &&
             fhe_put_raw(out, ",\"args\":[", diag) &&
             fhe_put_u32(out, n->args[0], diag) &&
             fhe_put_raw(out, "]}", diag);
  }
  return diag_fail(diag, "FHE_CHECK", NULL, "unknown FHE node op");
}

static int fhe_put_graph(FILE *out, const FheGraph *g, Diag *diag) {
  uint32_t i;
  if (!fhe_put_raw(out, "{\"name\":", diag) ||
      !fhe_put_name(out, g->name, g->name, diag) ||
      !fhe_put_raw(out, ",\"key\":", diag) ||
      !fhe_put_u64_str(out, g->key, diag) ||
      !fhe_put_raw(out, ",\"inputs\":[", diag))
    return 0;

  for (i = 0u; i < g->input_count; i++) {
    const char *kstr = NULL;
    if (i > 0u && !fhe_put_ch(out, ',', diag))
      return 0;
    switch (g->inputs[i]) {
      case FHE_IN_BK:
        kstr = "\"bk\"";
        break;
      case FHE_IN_CT:
        kstr = "\"ct\"";
        break;
    }
    if (!fhe_put_raw(out, kstr, diag))
      return 0;
  }

  if (!fhe_put_raw(out, "],\"nodes\":[", diag))
    return 0;
  for (i = 0u; i < g->node_count; i++) {
    if (i > 0u && !fhe_put_ch(out, ',', diag))
      return 0;
    if (!fhe_put_node(out, &g->nodes[i], diag))
      return 0;
  }

  if (!fhe_put_raw(out, "],\"outputs\":[", diag))
    return 0;
  for (i = 0u; i < g->output_count; i++) {
    if (i > 0u && !fhe_put_ch(out, ',', diag))
      return 0;
    if (!fhe_put_u32(out, g->outputs[i], diag))
      return 0;
  }

  if (!fhe_put_raw(out, "],\"witness\":[", diag))
    return 0;
  for (i = 0u; i < g->witness_count; i++) {
    if (i > 0u && !fhe_put_ch(out, ',', diag))
      return 0;
    if (!fhe_put_raw(out, "{\"in\":", diag) ||
        !fhe_put_bits(out, g->witness[i].in, g->name, diag) ||
        !fhe_put_raw(out, ",\"out\":", diag) ||
        !fhe_put_bits(out, g->witness[i].out, g->name, diag) ||
        !fhe_put_ch(out, '}', diag))
      return 0;
  }

  return fhe_put_raw(out, "]}", diag);
}

int fhe_write(const FheProgram *prog, FILE *out, Diag *diag) {
  size_t i;
  if (prog == NULL || out == NULL)
    return diag_fail(diag, "IO", NULL, "invalid fhe writer argument");
  if (prog->graph_count == 0u)
    return diag_fail(diag, "FHE_ENTRY", NULL, "program has no FHE graphs to print");
  if (prog->graph_count > FHE_MAX_GRAPHS)
    return diag_fail(diag, "FHE_LOWER", NULL, "FHE graph count exceeds %u", FHE_MAX_GRAPHS);

  if (!fhe_put_raw(out, "{\"notary-fhe\":1,\"params\":\"tfhe-128-bin-v1\",\"graphs\":[", diag))
    return 0;
  for (i = 0u; i < prog->graph_count; i++) {
    if (i > 0u && !fhe_put_ch(out, ',', diag))
      return 0;
    if (!fhe_put_graph(out, &prog->graphs[i], diag))
      return 0;
  }
  if (!fhe_put_raw(out, "]}\n", diag))
    return 0;
  if (ferror(out))
    return fhe_io_fail(diag);
  return 1;
}

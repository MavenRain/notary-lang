/* notary-mpc v1 JSON printer (S7 U4).
 * Layout and field order follow u4-design.md section 4 and src/fhe.c.
 * C99 and TinyCC safe: no 128-bit integers, exhaustive enum switches. */
#include "mpc.h"

#include <string.h>

#include "base/field.h"

static int mpc_io_fail(Diag *diag) {
  return diag_fail(diag, "IO", NULL, "failed to write mpc json");
}

static int mpc_put_raw(FILE *out, const char *s, Diag *diag) {
  if (fputs(s, out) == EOF)
    return mpc_io_fail(diag);
  return 1;
}

static int mpc_put_ch(FILE *out, int ch, Diag *diag) {
  if (fputc(ch, out) == EOF)
    return mpc_io_fail(diag);
  return 1;
}

static int mpc_put_u32(FILE *out, uint32_t v, Diag *diag) {
  if (fprintf(out, "%u", (unsigned)v) < 0)
    return mpc_io_fail(diag);
  return 1;
}

static int mpc_val_canonical(MpcField field, const MpcVal *v) {
  Fe fe;
  switch (field) {
    case MPC_FIELD_BN254:
      return fr_from_u64x4(&fe, v->w);
    case MPC_FIELD_GOLDILOCKS:
      return v->w[0] < FG_MODULUS && v->w[1] == 0u && v->w[2] == 0u && v->w[3] == 0u ? 1 : 0;
  }
  return 0;
}

/* Writes a canonical 4 x u64 field element as decimal digits inside JSON quotes,
 * portable on TinyCC and clang with no 128-bit integers. */
static int mpc_put_fe(FILE *out, MpcField field, const MpcVal *v, const char *def, Diag *diag) {
  uint32_t d[8];
  char buf[84];
  size_t pos = sizeof buf;
  unsigned i;
  if (!mpc_val_canonical(field, v))
    return diag_fail(diag, "MPC_CHECK", def, "non-canonical field element in mpc json");
  for (i = 0u; i < 4u; i++) {
    d[2u * i] = (uint32_t)v->w[i];
    d[2u * i + 1u] = (uint32_t)(v->w[i] >> 32);
  }
  buf[--pos] = '\0';
  for (;;) {
    uint32_t nz = 0u;
    uint64_t rem = 0u;
    for (i = 0u; i < 8u; i++)
      nz |= d[i];
    if (nz == 0u)
      break;
    for (i = 8u; i > 0u; i--) {
      uint64_t cur = (rem << 32) | (uint64_t)d[i - 1u];
      d[i - 1u] = (uint32_t)(cur / 10u);
      rem = cur % 10u;
    }
    buf[--pos] = (char)('0' + (unsigned)rem);
  }
  if (buf[pos] == '\0')
    buf[--pos] = '0';
  return mpc_put_ch(out, '"', diag) && mpc_put_raw(out, buf + pos, diag) && mpc_put_ch(out, '"', diag);
}

static int mpc_put_name(FILE *out, const char *s, const char *def, Diag *diag) {
  size_t i;
  if (s == NULL || s[0] == '\0')
    return diag_fail(diag, "MPC_LOWER", def, "empty circuit name in mpc json");
  if (!mpc_put_ch(out, '"', diag))
    return 0;
  for (i = 0u; s[i] != '\0'; i++) {
    unsigned char ch = (unsigned char)s[i];
    if (i >= 255u)
      return diag_fail(diag, "MPC_LOWER", def, "circuit name exceeds 255 bytes");
    if (ch < 0x20u || ch == '\\' || ch == '"')
      return diag_fail(diag, "MPC_LOWER", def, "unsupported character in circuit name");
    if (fputc((int)ch, out) == EOF)
      return mpc_io_fail(diag);
  }
  return mpc_put_ch(out, '"', diag);
}

static int mpc_put_bits(FILE *out, const char *s, uint32_t len, const char *def, Diag *diag) {
  uint32_t i;
  if (s == NULL)
    return diag_fail(diag, "MPC_CHECK", def, "null bit string in mpc json");
  if (!mpc_put_ch(out, '"', diag))
    return 0;
  for (i = 0u; i < len; i++) {
    if (s[i] != '0' && s[i] != '1')
      return diag_fail(diag, "MPC_CHECK", def, "invalid bit character in witness");
    if (fputc((int)(unsigned char)s[i], out) == EOF)
      return mpc_io_fail(diag);
  }
  return mpc_put_ch(out, '"', diag);
}

static int mpc_put_fe_list(FILE *out, MpcField field, const MpcVal *vals, uint32_t count,
                           const char *def, Diag *diag) {
  uint32_t i;
  if (!mpc_put_ch(out, '[', diag))
    return 0;
  for (i = 0u; i < count; i++) {
    if (i > 0u && !mpc_put_ch(out, ',', diag))
      return 0;
    if (!mpc_put_fe(out, field, &vals[i], def, diag))
      return 0;
  }
  return mpc_put_ch(out, ']', diag);
}

static int mpc_put_share(FILE *out, MpcField field, const MpcShareParts *sh,
                         const char *def, Diag *diag) {
  return mpc_put_raw(out, "{\"x\":", diag) &&
         mpc_put_fe_list(out, field, sh->x, sh->x_len, def, diag) &&
         mpc_put_raw(out, ",\"m\":", diag) &&
         mpc_put_fe_list(out, field, sh->m, sh->m_len, def, diag) &&
         mpc_put_ch(out, '}', diag);
}

static int mpc_put_gate(FILE *out, MpcField field, const MpcGate *g,
                        const char *def, Diag *diag) {
  switch (g->op) {
    case MPC_GATE_INPUT:
      return mpc_put_raw(out, "{\"op\":\"input\",\"input\":", diag) &&
             mpc_put_u32(out, g->input, diag) &&
             mpc_put_ch(out, '}', diag);
    case MPC_GATE_ADD:
      return mpc_put_raw(out, "{\"op\":\"add\",\"args\":[", diag) &&
             mpc_put_u32(out, g->args[0], diag) &&
             mpc_put_ch(out, ',', diag) &&
             mpc_put_u32(out, g->args[1], diag) &&
             mpc_put_raw(out, "]}", diag);
    case MPC_GATE_SUB:
      return mpc_put_raw(out, "{\"op\":\"sub\",\"args\":[", diag) &&
             mpc_put_u32(out, g->args[0], diag) &&
             mpc_put_ch(out, ',', diag) &&
             mpc_put_u32(out, g->args[1], diag) &&
             mpc_put_raw(out, "]}", diag);
    case MPC_GATE_SCALE:
      return mpc_put_raw(out, "{\"op\":\"scale\",\"k\":", diag) &&
             mpc_put_fe(out, field, &g->k, def, diag) &&
             mpc_put_raw(out, ",\"args\":[", diag) &&
             mpc_put_u32(out, g->args[0], diag) &&
             mpc_put_raw(out, "]}", diag);
    case MPC_GATE_MUL:
      return mpc_put_raw(out, "{\"op\":\"mul\",\"triple\":", diag) &&
             mpc_put_u32(out, g->triple, diag) &&
             mpc_put_raw(out, ",\"args\":[", diag) &&
             mpc_put_u32(out, g->args[0], diag) &&
             mpc_put_ch(out, ',', diag) &&
             mpc_put_u32(out, g->args[1], diag) &&
             mpc_put_raw(out, "]}", diag);
    case MPC_GATE_CORRUPT:
      return mpc_put_raw(out, "{\"op\":\"corrupt\",\"args\":[", diag) &&
             mpc_put_u32(out, g->args[0], diag) &&
             mpc_put_raw(out, "]}", diag);
    case MPC_GATE_SELECT:
      return mpc_put_raw(out, "{\"op\":\"select\",\"wire\":", diag) &&
             mpc_put_u32(out, g->wire, diag) &&
             mpc_put_raw(out, ",\"args\":[", diag) &&
             mpc_put_u32(out, g->args[0], diag) &&
             mpc_put_ch(out, ',', diag) &&
             mpc_put_u32(out, g->args[1], diag) &&
             mpc_put_raw(out, "]}", diag);
  }
  return diag_fail(diag, "MPC_CHECK", def, "unknown MPC gate op");
}

static int mpc_put_bristol(FILE *out, const MpcBristol *b, const char *def, Diag *diag) {
  uint32_t i;
  if (!mpc_put_raw(out, ",\"bristol\":[\"", diag) ||
      !mpc_put_u32(out, b->gate_count, diag) ||
      !mpc_put_ch(out, ' ', diag) ||
      !mpc_put_u32(out, b->wire_count, diag) ||
      !mpc_put_raw(out, "\",\"", diag) ||
      !mpc_put_u32(out, b->bit_count, diag))
    return 0;
  for (i = 0u; i < b->bit_count; i++) {
    if (!mpc_put_raw(out, " 1", diag))
      return 0;
  }
  if (!mpc_put_raw(out, "\",\"", diag) ||
      !mpc_put_u32(out, b->out_count, diag))
    return 0;
  for (i = 0u; i < b->out_count; i++) {
    if (!mpc_put_raw(out, " 1", diag))
      return 0;
  }
  if (!mpc_put_ch(out, '"', diag))
    return 0;

  for (i = 0u; i < b->gate_count; i++) {
    const MpcBristolGate *g = &b->gates[i];
    if (!mpc_put_raw(out, ",\"", diag))
      return 0;
    switch (g->op) {
      case MPC_BR_XOR:
        if (fprintf(out, "2 1 %u %u %u XOR",
                    (unsigned)g->in_a, (unsigned)g->in_b, (unsigned)g->out_wire) < 0)
          return mpc_io_fail(diag);
        break;
      case MPC_BR_AND:
        if (fprintf(out, "2 1 %u %u %u AND",
                    (unsigned)g->in_a, (unsigned)g->in_b, (unsigned)g->out_wire) < 0)
          return mpc_io_fail(diag);
        break;
      case MPC_BR_INV:
        if (fprintf(out, "1 1 %u %u INV", (unsigned)g->in_a, (unsigned)g->out_wire) < 0)
          return mpc_io_fail(diag);
        break;
      case MPC_BR_EQW:
        if (fprintf(out, "1 1 %u %u EQW", (unsigned)g->in_a, (unsigned)g->out_wire) < 0)
          return mpc_io_fail(diag);
        break;
      case MPC_BR_EQ:
        if (fprintf(out, "1 1 %u %u EQ", (unsigned)g->in_a, (unsigned)g->out_wire) < 0)
          return mpc_io_fail(diag);
        break;
    }
    if (!mpc_put_ch(out, '"', diag))
      return 0;
  }
  (void)def;
  return mpc_put_ch(out, ']', diag);
}

static int mpc_put_row(FILE *out, MpcField field, const MpcWitnessRow *row,
                       const char *def, Diag *diag) {
  uint32_t i;
  if (!mpc_put_raw(out, "{\"key\":", diag) ||
      !mpc_put_fe_list(out, field, row->key, row->key_len, def, diag) ||
      !mpc_put_raw(out, ",\"shares\":[", diag))
    return 0;
  for (i = 0u; i < row->share_count; i++) {
    if (i > 0u && !mpc_put_ch(out, ',', diag))
      return 0;
    if (!mpc_put_share(out, field, &row->shares[i], def, diag))
      return 0;
  }
  if (!mpc_put_raw(out, "],\"triples\":[", diag))
    return 0;
  for (i = 0u; i < row->triple_count; i++) {
    unsigned k;
    if (i > 0u && !mpc_put_ch(out, ',', diag))
      return 0;
    if (!mpc_put_ch(out, '[', diag))
      return 0;
    for (k = 0u; k < 3u; k++) {
      if (k > 0u && !mpc_put_ch(out, ',', diag))
        return 0;
      if (!mpc_put_share(out, field, &row->triples[i].sh[k], def, diag))
        return 0;
    }
    if (!mpc_put_ch(out, ']', diag))
      return 0;
  }
  if (!mpc_put_raw(out, "],\"bits\":", diag) ||
      !mpc_put_bits(out, row->bits, row->bits_len, def, diag) ||
      !mpc_put_raw(out, ",\"mac\":", diag) ||
      !mpc_put_fe_list(out, field, row->mac, row->mac_count, def, diag) ||
      !mpc_put_raw(out, ",\"out\":", diag))
    return 0;
  if (row->out_ok) {
    if (!mpc_put_raw(out, "{\"status\":\"ok\",\"value\":", diag) ||
        !mpc_put_fe(out, field, &row->out_val, def, diag) ||
        !mpc_put_ch(out, '}', diag))
      return 0;
  } else {
    if (!mpc_put_raw(out, "{\"status\":\"abort\"}", diag))
      return 0;
  }
  return mpc_put_ch(out, '}', diag);
}

static int mpc_put_circuit(FILE *out, const MpcCircuit *c, Diag *diag) {
  const char *fname = NULL;
  uint32_t i;
  switch (c->field) {
    case MPC_FIELD_BN254:
      fname = "\"bn254-fr\"";
      break;
    case MPC_FIELD_GOLDILOCKS:
      fname = "\"goldilocks\"";
      break;
  }
  if (!mpc_put_raw(out, "{\"name\":", diag) ||
      !mpc_put_name(out, c->name, c->name, diag) ||
      !mpc_put_raw(out, ",\"field\":", diag) ||
      !mpc_put_raw(out, fname, diag) ||
      !mpc_put_raw(out, ",\"n\":", diag) ||
      !mpc_put_u32(out, c->n, diag) ||
      !mpc_put_raw(out, ",\"inputs\":{\"shares\":", diag) ||
      !mpc_put_u32(out, c->shares, diag) ||
      !mpc_put_raw(out, ",\"triples\":", diag) ||
      !mpc_put_u32(out, c->triples, diag) ||
      !mpc_put_raw(out, ",\"bits\":", diag) ||
      !mpc_put_u32(out, c->bits, diag) ||
      !mpc_put_raw(out, "},\"gates\":[", diag))
    return 0;

  for (i = 0u; i < c->gate_count; i++) {
    if (i > 0u && !mpc_put_ch(out, ',', diag))
      return 0;
    if (!mpc_put_gate(out, c->field, &c->gates[i], c->name, diag))
      return 0;
  }

  if (!mpc_put_raw(out, "],\"output\":", diag) ||
      !mpc_put_u32(out, c->output, diag))
    return 0;

  if (c->has_bristol) {
    if (!mpc_put_bristol(out, &c->bristol, c->name, diag))
      return 0;
  }

  if (!mpc_put_raw(out, ",\"witness\":[", diag))
    return 0;
  for (i = 0u; i < c->witness_count; i++) {
    if (i > 0u && !mpc_put_ch(out, ',', diag))
      return 0;
    if (!mpc_put_row(out, c->field, &c->witness[i], c->name, diag))
      return 0;
  }

  return mpc_put_raw(out, "]}", diag);
}

int mpc_write(const MpcProgram *prog, FILE *out, Diag *diag) {
  size_t i;
  if (prog == NULL || out == NULL)
    return diag_fail(diag, "IO", NULL, "invalid mpc writer argument");
  if (prog->circuit_count == 0u)
    return diag_fail(diag, "MPC_ENTRY", NULL, "program has no MPC circuits to print");
  if (prog->circuit_count > MPC_MAX_CIRCUITS)
    return diag_fail(diag, "MPC_LOWER", NULL, "MPC circuit count exceeds %u", MPC_MAX_CIRCUITS);

  if (!mpc_put_raw(out, "{\"notary-mpc\":1,\"circuits\":[", diag))
    return 0;
  for (i = 0u; i < prog->circuit_count; i++) {
    if (i > 0u && !mpc_put_ch(out, ',', diag))
      return 0;
    if (!mpc_put_circuit(out, &prog->circuits[i], diag))
      return 0;
  }
  if (!mpc_put_raw(out, "]}\n", diag))
    return 0;
  if (ferror(out))
    return mpc_io_fail(diag);
  return 1;
}

/* x402 v2 wire format and strict RFC 4648 base64 (notary-lang S11 U2).
 * C99 and TinyCC safe: no 128-bit ints, no default in enum switches. */
#include "x402.h"

#include <stdint.h>
#include <string.h>

#include "jsonin.h"

static const char B64_ENC[] =
  "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

static const char HEX_LO[] = "0123456789abcdef";

int x402_write_json_str(FILE *out, const char *s, size_t len) {
  size_t i;
  if (out == NULL || (len > 0u && s == NULL)) return 0;
  if (fputc('"', out) == EOF) return 0;
  for (i = 0u; i < len; i++) {
    unsigned char c = (unsigned char)s[i];
    if (c == '"') {
      if (fputs("\\\"", out) == EOF) return 0;
    } else if (c == '\\') {
      if (fputs("\\\\", out) == EOF) return 0;
    } else if (c == '\b') {
      if (fputs("\\b", out) == EOF) return 0;
    } else if (c == '\f') {
      if (fputs("\\f", out) == EOF) return 0;
    } else if (c == '\n') {
      if (fputs("\\n", out) == EOF) return 0;
    } else if (c == '\r') {
      if (fputs("\\r", out) == EOF) return 0;
    } else if (c == '\t') {
      if (fputs("\\t", out) == EOF) return 0;
    } else if (c < 0x20u) {
      char esc[6];
      esc[0] = '\\';
      esc[1] = 'u';
      esc[2] = '0';
      esc[3] = '0';
      esc[4] = HEX_LO[(c >> 4) & 0x0Fu];
      esc[5] = HEX_LO[c & 0x0Fu];
      if (fwrite(esc, 1u, 6u, out) != 6u) return 0;
    } else {
      if (fputc((int)c, out) == EOF) return 0;
    }
  }
  if (fputc('"', out) == EOF) return 0;
  return 1;
}

static int write_json_cstr(FILE *out, const char *s) {
  if (s == NULL) return 0;
  return x402_write_json_str(out, s, strlen(s));
}

int x402_b64_encode(const unsigned char *in, size_t n, char *out, size_t cap, size_t *out_len) {
  size_t groups;
  size_t need;
  size_t i;
  size_t j;
  if (out == NULL || (n > 0u && in == NULL)) return 0;
  if (n > (SIZE_MAX - 2u) / 3u) return 0;
  groups = (n + 2u) / 3u;
  if (groups > (SIZE_MAX - 1u) / 4u) return 0;
  need = groups * 4u;
  if (need + 1u > cap) return 0;
  i = 0u;
  j = 0u;
  while (i + 3u <= n) {
    unsigned int v = ((unsigned int)in[i] << 16)
                   | ((unsigned int)in[i + 1u] << 8)
                   | (unsigned int)in[i + 2u];
    out[j++] = B64_ENC[(v >> 18) & 0x3Fu];
    out[j++] = B64_ENC[(v >> 12) & 0x3Fu];
    out[j++] = B64_ENC[(v >> 6) & 0x3Fu];
    out[j++] = B64_ENC[v & 0x3Fu];
    i += 3u;
  }
  if (i < n) {
    size_t rem = n - i;
    unsigned int b0 = (unsigned int)in[i];
    unsigned int b1 = rem == 2u ? (unsigned int)in[i + 1u] : 0u;
    out[j++] = B64_ENC[(b0 >> 2) & 0x3Fu];
    out[j++] = B64_ENC[((b0 & 0x03u) << 4) | ((b1 >> 4) & 0x0Fu)];
    if (rem == 2u) {
      out[j++] = B64_ENC[(b1 & 0x0Fu) << 2];
    } else {
      out[j++] = '=';
    }
    out[j++] = '=';
  }
  out[j] = '\0';
  if (out_len != NULL) *out_len = j;
  return 1;
}

static int b64_val(unsigned char c) {
  if (c >= 'A' && c <= 'Z') return (int)(c - 'A');
  if (c >= 'a' && c <= 'z') return (int)(c - 'a') + 26;
  if (c >= '0' && c <= '9') return (int)(c - '0') + 52;
  if (c == '+') return 62;
  if (c == '/') return 63;
  return -1;
}

int x402_b64_decode(const char *in, size_t n, unsigned char *out, size_t cap, size_t *out_len) {
  size_t pad = 0u;
  size_t total;
  size_t i;
  size_t j;
  if (n == 0u) {
    if (out_len != NULL) *out_len = 0u;
    return 1;
  }
  if (in == NULL || (n % 4u) != 0u) return 0;
  if (in[n - 1u] == '=') {
    pad = 1u;
    if (in[n - 2u] == '=') pad = 2u;
  } else if (in[n - 2u] == '=') {
    return 0;
  }
  total = (n / 4u) * 3u - pad;
  if (total > cap || (total > 0u && out == NULL)) return 0;

  j = 0u;
  for (i = 0u; i < n; i += 4u) {
    int last = (i + 4u == n);
    int v0 = b64_val((unsigned char)in[i]);
    int v1 = b64_val((unsigned char)in[i + 1u]);
    if (v0 < 0 || v1 < 0) return 0;
    if (last && pad == 2u) {
      if ((v1 & 0x0F) != 0) return 0;
      out[j++] = (unsigned char)(((unsigned int)v0 << 2) | ((unsigned int)v1 >> 4));
    } else if (last && pad == 1u) {
      int v2 = b64_val((unsigned char)in[i + 2u]);
      if (v2 < 0 || (v2 & 0x03) != 0) return 0;
      out[j++] = (unsigned char)(((unsigned int)v0 << 2) | ((unsigned int)v1 >> 4));
      out[j++] = (unsigned char)((((unsigned int)v1 & 0x0Fu) << 4) | ((unsigned int)v2 >> 2));
    } else {
      int v2 = b64_val((unsigned char)in[i + 2u]);
      int v3 = b64_val((unsigned char)in[i + 3u]);
      if (v2 < 0 || v3 < 0) return 0;
      out[j++] = (unsigned char)(((unsigned int)v0 << 2) | ((unsigned int)v1 >> 4));
      out[j++] = (unsigned char)((((unsigned int)v1 & 0x0Fu) << 4) | ((unsigned int)v2 >> 2));
      out[j++] = (unsigned char)((((unsigned int)v2 & 0x03u) << 6) | (unsigned int)v3);
    }
  }
  if (out_len != NULL) *out_len = j;
  return 1;
}

int x402_write_required(FILE *out, const X402Offer *offer, const char *error) {
  if (out == NULL || offer == NULL || error == NULL) return 0;
  if (offer->network == NULL || offer->asset == NULL || offer->pay_to == NULL ||
      offer->amount == NULL || offer->url == NULL || offer->description == NULL) {
    return 0;
  }
  if (fputs("{\"x402Version\":2,\"error\":", out) == EOF) return 0;
  if (!write_json_cstr(out, error)) return 0;
  if (fputs(",\"resource\":{\"url\":", out) == EOF) return 0;
  if (!write_json_cstr(out, offer->url)) return 0;
  if (fputs(",\"description\":", out) == EOF) return 0;
  if (!write_json_cstr(out, offer->description)) return 0;
  if (fputs(",\"mimeType\":\"application/json\"},\"accepts\":[{\"scheme\":\"exact\",\"network\":", out) == EOF) {
    return 0;
  }
  if (!write_json_cstr(out, offer->network)) return 0;
  if (fputs(",\"amount\":", out) == EOF) return 0;
  if (!write_json_cstr(out, offer->amount)) return 0;
  if (fputs(",\"asset\":", out) == EOF) return 0;
  if (!write_json_cstr(out, offer->asset)) return 0;
  if (fputs(",\"payTo\":", out) == EOF) return 0;
  if (!write_json_cstr(out, offer->pay_to)) return 0;
  if (fputs(",\"maxTimeoutSeconds\":60,\"extra\":{\"placeholder\":true}}]}", out) == EOF) {
    return 0;
  }
  return 1;
}

static int json_str_eq(const JsonValue *v, const char *want) {
  size_t wlen;
  if (v == NULL || v->kind != JSON_STRING || want == NULL) return 0;
  if (jsonin_has_nul(v)) return 0;
  wlen = strlen(want);
  if (v->len != wlen) return 0;
  if (wlen == 0u) return 1;
  return memcmp(v->text, want, wlen) == 0;
}

static int json_num_eq(const JsonValue *v, const char *want) {
  size_t wlen;
  if (v == NULL || v->kind != JSON_NUMBER || want == NULL) return 0;
  wlen = strlen(want);
  if (v->len != wlen) return 0;
  return memcmp(v->text, want, wlen) == 0;
}

X402PayStatus x402_check_signature(Arena *a, const char *b64, size_t n, const X402Offer *offer) {
  unsigned char *raw;
  size_t raw_cap;
  size_t raw_len = 0u;
  const JsonValue *root = NULL;
  const JsonValue *ver;
  const JsonValue *acc;
  const JsonValue *pl;
  JsonStatus st;

  if (b64 == NULL) return X402_PAY_ABSENT;
  if (a == NULL || offer == NULL) return X402_PAY_BAD_JSON;
  if (n > 0u && (n % 4u) != 0u) return X402_PAY_BAD_BASE64;
  raw_cap = (n / 4u) * 3u + 1u;
  raw = arena_alloc(a, raw_cap);
  if (raw == NULL) return X402_PAY_BAD_JSON;
  if (!x402_b64_decode(b64, n, raw, raw_cap, &raw_len)) {
    return X402_PAY_BAD_BASE64;
  }
  st = jsonin_parse(a, (const char *)raw, raw_len, &root);
  if (st != JSONIN_OK || root == NULL || root->kind != JSON_OBJECT) {
    return X402_PAY_BAD_JSON;
  }
  ver = jsonin_get(root, "x402Version");
  if (!json_num_eq(ver, "2")) {
    return X402_PAY_BAD_VERSION;
  }
  acc = jsonin_get(root, "accepted");
  if (acc == NULL || acc->kind != JSON_OBJECT) {
    return X402_PAY_MISMATCH;
  }
  if (!json_str_eq(jsonin_get(acc, "scheme"), "exact") ||
      !json_str_eq(jsonin_get(acc, "network"), offer->network) ||
      !json_str_eq(jsonin_get(acc, "amount"), offer->amount) ||
      !json_str_eq(jsonin_get(acc, "asset"), offer->asset) ||
      !json_str_eq(jsonin_get(acc, "payTo"), offer->pay_to) ||
      !json_num_eq(jsonin_get(acc, "maxTimeoutSeconds"), "60")) {
    return X402_PAY_MISMATCH;
  }
  pl = jsonin_get(root, "payload");
  if (pl == NULL || pl->kind != JSON_OBJECT) {
    return X402_PAY_BAD_PAYLOAD;
  }
  return X402_PAY_WELL_FORMED;
}

const char *x402_pay_error(X402PayStatus status) {
  switch (status) {
    case X402_PAY_ABSENT:
      return "PAYMENT-SIGNATURE header is required";
    case X402_PAY_V1:
      return "x402 v1 X-PAYMENT is not supported; send PAYMENT-SIGNATURE with x402Version 2";
    case X402_PAY_BAD_BASE64:
      return "invalid_payload: base64";
    case X402_PAY_BAD_JSON:
      return "invalid_payload: json";
    case X402_PAY_BAD_VERSION:
      return "invalid_x402_version";
    case X402_PAY_MISMATCH:
      return "invalid_payment_requirements";
    case X402_PAY_BAD_PAYLOAD:
      return "invalid_payload";
    case X402_PAY_WELL_FORMED:
      return "no_facilitator_configured";
  }
  return "invalid_payload";
}

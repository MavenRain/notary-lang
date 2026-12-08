/* x402 v2 wire format and strict RFC 4648 base64 (notary-lang S11 U2).
 * C99 and TinyCC safe: no 128-bit ints, no default in enum switches. */
#ifndef NOTARY_X402_H
#define NOTARY_X402_H

#include <stddef.h>
#include <stdio.h>

#include "front/base.h"

#define X402_MAX_TIMEOUT_SECONDS 60u

typedef struct {
  const char *network;
  const char *asset;
  const char *pay_to;
  const char *amount;
  const char *url;
  const char *description;
} X402Offer;

typedef enum {
  X402_PAY_ABSENT,
  X402_PAY_V1,
  X402_PAY_BAD_BASE64,
  X402_PAY_BAD_JSON,
  X402_PAY_BAD_VERSION,
  X402_PAY_MISMATCH,
  X402_PAY_BAD_PAYLOAD,
  X402_PAY_WELL_FORMED
} X402PayStatus;

/* Writes a JSON-escaped string (with surrounding quotes) to OUT.
 * Returns 1 on success, 0 on write fault or NULL input. */
int x402_write_json_str(FILE *out, const char *s, size_t len);

/* RFC 4648 standard base64 with '=' padding. Writes a NUL terminator so CAP
 * must be at least ((N + 2) / 3) * 4 + 1 (1 when N == 0). Returns 1 on ok. */
int x402_b64_encode(const unsigned char *in, size_t n, char *out, size_t cap, size_t *out_len);

/* Strict RFC 4648 base64 decode: N % 4 == 0, standard alphabet only, '=' only
 * in the final 1 or 2 bytes, unused padding bits zero, no whitespace.
 * Returns 1 on ok, 0 on invalid input or insufficient CAP. */
int x402_b64_decode(const char *in, size_t n, unsigned char *out, size_t cap, size_t *out_len);

/* Writes the x402 v2 PaymentRequired JSON object for OFFER and ERROR to OUT.
 * Returns 1 on success, 0 on write fault or NULL input. */
int x402_write_required(FILE *out, const X402Offer *offer, const char *error);

/* Validates a PAYMENT-SIGNATURE header value against OFFER in Arena A. */
X402PayStatus x402_check_signature(Arena *a, const char *b64, size_t n, const X402Offer *offer);

/* Maps STATUS to the x402 v2 402 error text. */
const char *x402_pay_error(X402PayStatus status);

#endif

/* SHA-256 (FIPS 180-4) for the Record leaf and node hashes of slice S4 U3
 * (RFC 9162 sec 2.1.1). Ported from cairn-lang src/sha256.c without the
 * U256 helper. */
#ifndef NOTARY_BASE_SHA256_H
#define NOTARY_BASE_SHA256_H

#include <stddef.h>

#define SHA256_DIGEST 32u

/* DIGEST = SHA-256 of the SIZE bytes at DATA. */
void sha256(const unsigned char *data, size_t size, unsigned char digest[SHA256_DIGEST]);

#endif

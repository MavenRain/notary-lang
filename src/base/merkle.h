/* The Record log of slice S4 U3: an O(log n) Merkle mountain range (the leaf
 * count and at most 64 peak digests, no runtime binary tree) whose root is
 * the RFC 9162 Merkle tree head MTH, with the RFC 9162 sec 2.1.3 inclusion
 * and sec 2.1.4 consistency checks. Two hashes:
 * - HASH_SHA256 (RFC 9162 sec 2.1.1): empty SHA-256(""), leaf
 *   SHA-256(0x00 || d), node SHA-256(0x01 || l || r).
 * - HASH_POSEIDON2 (BN254 Fr sponge p2_hash): empty p2_hash(""), leaf
 *   p2_hash(0x00 || d), node p2_hash(0x01 || l || r). */
#ifndef NOTARY_BASE_MERKLE_H
#define NOTARY_BASE_MERKLE_H

#include <stddef.h>
#include <stdint.h>

#include "db/poseidon2.h"

#define MERKLE_DIGEST 32u
#define MERKLE_PEAKS 64u
#define MERKLE_LEAF_MAX 4096u

typedef enum {
  HASH_SHA256,
  HASH_POSEIDON2
} HashKind;

typedef struct {
  unsigned char b[MERKLE_DIGEST];
} MDigest;

/* The hash of a log. P2 holds the Poseidon2 round constants when KIND is
 * HASH_POSEIDON2; it is not read when KIND is HASH_SHA256. */
typedef struct {
  HashKind kind;
  const P2Params *p2;
} MHasher;

/* The log: SIZE leaves. PEAK[b] is the root of the perfect subtree of 2^b
 * leaves when bit b of SIZE is set, and all zero bytes when it is clear, so
 * two logs with the same leaves have the same bytes. */
typedef struct {
  uint64_t size;
  MDigest peak[MERKLE_PEAKS];
} Mmr;

void merkle_empty(const MHasher *h, MDigest *out);
/* 0 when LEN > MERKLE_LEAF_MAX (OUT is not written). */
int merkle_leaf(const MHasher *h, const unsigned char *data, size_t len, MDigest *out);
/* OUT can be L or R. */
void merkle_node(const MHasher *h, const MDigest *l, const MDigest *r, MDigest *out);
int mdigest_eq(const MDigest *a, const MDigest *b);

void mmr_empty(Mmr *m);
/* Appends the leaf hash LEAF. 0 when SIZE is UINT64_MAX (M is not changed). */
int mmr_append(const MHasher *h, Mmr *m, const MDigest *leaf);
/* OUT = MTH of the SIZE leaves: the peaks bagged right to left. */
void mmr_root(const MHasher *h, const Mmr *m, MDigest *out);
/* 1 when the N digests at PATH prove that leaf hash LEAF is leaf INDEX of
 * the tree of SIZE leaves with root ROOT (RFC 9162 sec 2.1.3.2). */
int mmr_verify_inclusion(const MHasher *h, uint64_t index, uint64_t size, const MDigest *leaf,
                         const MDigest *path, size_t n, const MDigest *root);
/* 1 when the K digests at PATH prove that the tree of OLD leaves with root
 * ROOT1 is a prefix of the tree of NEW leaves with root ROOT2 (RFC 9162 sec
 * 2.1.4.2). OLD == 0 needs K == 0, ROOT1 == empty, and (when NEW == 0)
 * ROOT2 == empty. OLD == NEW > 0 needs K == 0 and ROOT1 == ROOT2.
 * OLD > NEW fails. */
int mmr_verify_consistency(const MHasher *h, uint64_t old, uint64_t new_size, const MDigest *root1,
                           const MDigest *root2, const MDigest *path, size_t k);

#endif

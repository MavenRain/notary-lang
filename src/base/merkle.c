/* The Record log (S4 U3). See merkle.h. */
#include "base/merkle.h"

#include "base/sha256.h"

/* OUT = HASH(BYTES), LEN <= 1 + MERKLE_LEAF_MAX. */
static void merkle_hash(const MHasher *h, const unsigned char *bytes, size_t len, MDigest *out) {
  switch (h->kind) {
  case HASH_SHA256:
    sha256(bytes, len, out->b);
    break;
  case HASH_POSEIDON2:
    p2_hash(out->b, h->p2, bytes, len);
    break;
  }
}

void merkle_empty(const MHasher *h, MDigest *out) {
  unsigned char none[1] = {0};
  merkle_hash(h, none, 0u, out);
}

int merkle_leaf(const MHasher *h, const unsigned char *data, size_t len, MDigest *out) {
  unsigned char buf[1u + MERKLE_LEAF_MAX];
  if (len > MERKLE_LEAF_MAX)
    return 0;
  buf[0] = 0x00u;
  for (size_t i = 0; i < len; i++)
    buf[1u + i] = data[i];
  merkle_hash(h, buf, 1u + len, out);
  return 1;
}

void merkle_node(const MHasher *h, const MDigest *l, const MDigest *r, MDigest *out) {
  unsigned char buf[1u + 2u * MERKLE_DIGEST];
  buf[0] = 0x01u;
  for (unsigned i = 0; i < MERKLE_DIGEST; i++) {
    buf[1u + i] = l->b[i];
    buf[1u + MERKLE_DIGEST + i] = r->b[i];
  }
  merkle_hash(h, buf, sizeof buf, out);
}

int mdigest_eq(const MDigest *a, const MDigest *b) {
  unsigned char diff = 0;
  for (unsigned i = 0; i < MERKLE_DIGEST; i++)
    diff |= (unsigned char)(a->b[i] ^ b->b[i]);
  return diff == 0u;
}

static void mdigest_zero(MDigest *d) {
  for (unsigned i = 0; i < MERKLE_DIGEST; i++)
    d->b[i] = 0u;
}

void mmr_empty(Mmr *m) {
  m->size = 0u;
  for (unsigned b = 0; b < MERKLE_PEAKS; b++)
    mdigest_zero(&m->peak[b]);
}

int mmr_append(const MHasher *h, Mmr *m, const MDigest *leaf) {
  MDigest d = *leaf;
  unsigned b = 0;
  if (m->size == UINT64_MAX)
    return 0;
  /* The binary carry: each set low bit merges its peak to the left of D.
     SIZE < UINT64_MAX has a clear bit, so B stays below 64. */
  for (; ((m->size >> b) & 1u) != 0u; b++) {
    merkle_node(h, &m->peak[b], &d, &d);
    mdigest_zero(&m->peak[b]);
  }
  m->peak[b] = d;
  m->size += 1u;
  return 1;
}

void mmr_root(const MHasher *h, const Mmr *m, MDigest *out) {
  unsigned lo = 0;
  MDigest acc;
  if (m->size == 0u) {
    merkle_empty(h, out);
    return;
  }
  for (; ((m->size >> lo) & 1u) == 0u; lo++) {
  }
  acc = m->peak[lo];
  for (unsigned b = lo + 1u; b < MERKLE_PEAKS; b++)
    if (((m->size >> b) & 1u) != 0u)
      merkle_node(h, &m->peak[b], &acc, &acc);
  *out = acc;
}

/* Right-shift FN and SN equally until LSB(FN) is set or FN is 0. */
static void merkle_shift_to_odd(uint64_t *fn, uint64_t *sn) {
  for (; (*fn & 1u) == 0u && *fn != 0u; *fn >>= 1, *sn >>= 1) {
  }
}

int mmr_verify_inclusion(const MHasher *h, uint64_t index, uint64_t size, const MDigest *leaf,
                         const MDigest *path, size_t n, const MDigest *root) {
  uint64_t fn;
  uint64_t sn;
  MDigest r = *leaf;
  if (index >= size)
    return 0;
  fn = index;
  sn = size - 1u;
  for (size_t i = 0; i < n; i++) {
    if (sn == 0u)
      return 0;
    if ((fn & 1u) != 0u || fn == sn) {
      merkle_node(h, &path[i], &r, &r);
      merkle_shift_to_odd(&fn, &sn);
    } else {
      merkle_node(h, &r, &path[i], &r);
    }
    fn >>= 1;
    sn >>= 1;
  }
  return sn == 0u && mdigest_eq(&r, root);
}

/* Element I of the consistency path with ROOT1 in front when PRE is set. */
static const MDigest *merkle_consistency_at(int pre, const MDigest *root1, const MDigest *path, size_t i) {
  if (!pre)
    return &path[i];
  if (i == 0u)
    return root1;
  return &path[i - 1u];
}

int mmr_verify_consistency(const MHasher *h, uint64_t old, uint64_t new_size, const MDigest *root1,
                           const MDigest *root2, const MDigest *path, size_t k) {
  int pre;
  size_t total;
  uint64_t fn;
  uint64_t sn;
  MDigest fr;
  MDigest sr;
  if (old > new_size)
    return 0;
  if (old == 0u) {
    MDigest empty;
    if (k != 0u)
      return 0;
    merkle_empty(h, &empty);
    if (!mdigest_eq(root1, &empty))
      return 0;
    return new_size != 0u || mdigest_eq(root2, &empty);
  }
  if (old == new_size)
    return k == 0u && mdigest_eq(root1, root2);
  if (k == 0u)
    return 0;
  pre = (old & (old - 1u)) == 0u;
  total = pre ? k + 1u : k;
  fn = old - 1u;
  sn = new_size - 1u;
  for (; (fn & 1u) != 0u; fn >>= 1, sn >>= 1) {
  }
  fr = *merkle_consistency_at(pre, root1, path, 0u);
  sr = fr;
  for (size_t i = 1u; i < total; i++) {
    const MDigest *c = merkle_consistency_at(pre, root1, path, i);
    if (sn == 0u)
      return 0;
    if ((fn & 1u) != 0u || fn == sn) {
      merkle_node(h, c, &fr, &fr);
      merkle_node(h, c, &sr, &sr);
      merkle_shift_to_odd(&fn, &sn);
    } else {
      merkle_node(h, &sr, c, &sr);
    }
    fn >>= 1;
    sn >>= 1;
  }
  return mdigest_eq(&fr, root1) && mdigest_eq(&sr, root2) && sn == 0u;
}

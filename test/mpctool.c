/* Plain SPDZ evaluator, Bristol Fashion evaluator, and structural/MAC checker
 * for notary-mpc v1 JSON bundles (S7 U4). Standalone C99 (libc only), TinyCC
 * clean, no 128-bit integers, exhaustive enum switches.
 *
 * Usage:
 *   mpctool FILE
 *   mpctool FILE --eval NAME ROW
 *
 * Exit 0:
 *   FILE mode: stdout `ok: C circuits, E plain evals`
 *   --eval mode: full validation first, then stdout `inr 0x<hex>` or `inl abort`
 * Exit 1: stderr `mpctool: CODE: MSG` (codes: MPC_JSON, MPC_PARTIES, MPC_CHECK)
 * Exit 2: stderr `mpctool: USAGE: MSG`
 */
#include <limits.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MPC_FILE_MAX ((size_t)32u << 20)
#define MPC_MEM_LIMIT ((size_t)256u << 20)
#define MPC_DEPTH_LIMIT 64u
#define MPC_OBJECT_KEYS_MAX 16u

#define MPC_CIRCUITS_MAX 1024u
#define MPC_PARTIES_READER_MAX 255u
#define MPC_PARTIES_MIN 2u
#define MPC_PARTIES_MAX 8u
#define MPC_SHARES_MAX 16u
#define MPC_TRIPLES_MAX 64u
#define MPC_BITS_MAX 16u
#define MPC_GATES_MAX 4096u
#define MPC_BRISTOL_GATES_MAX 4096u
#define MPC_WITNESS_MAX 64u
#define MPC_NAME_MAX 255u
#define MPC_MAC_MAX (2u * MPC_GATES_MAX + 1u)
#define MPC_BRISTOL_WIRES_MAX (MPC_BITS_MAX + MPC_BRISTOL_GATES_MAX)

/* ---- Error sink (first failure wins) ---- */

typedef struct {
  int set;
  const char *code;
  char msg[512];
} MpcErr;

static int mpc_fail(MpcErr *err, const char *code, const char *fmt, ...) {
  va_list ap;
  if (err->set)
    return 0;
  err->set = 1;
  err->code = code;
  va_start(ap, fmt);
  vsnprintf(err->msg, sizeof err->msg, fmt, ap);
  va_end(ap);
  return 0;
}

static int mpc_circ_fail(MpcErr *err, const char *cname, const char *code, const char *fmt, ...) {
  va_list ap;
  char body[256];
  if (err->set)
    return 0;
  err->set = 1;
  err->code = code;
  va_start(ap, fmt);
  vsnprintf(body, sizeof body, fmt, ap);
  va_end(ap);
  if (cname != NULL && cname[0] != '\0')
    snprintf(err->msg, sizeof err->msg, "circuit %s: %s", cname, body);
  else
    snprintf(err->msg, sizeof err->msg, "%s", body);
  return 0;
}

static int mpc_bristol_fail(MpcErr *err, const char *cname, const char *fmt, ...) {
  va_list ap;
  char body[256];
  if (err->set)
    return 0;
  err->set = 1;
  err->code = "MPC_CHECK";
  va_start(ap, fmt);
  vsnprintf(body, sizeof body, fmt, ap);
  va_end(ap);
  if (cname != NULL && cname[0] != '\0')
    snprintf(err->msg, sizeof err->msg, "bristol: circuit %s: %s", cname, body);
  else
    snprintf(err->msg, sizeof err->msg, "bristol: %s", body);
  return 0;
}

/* ---- Standalone bump arena (libc only) ---- */

typedef struct Chunk Chunk;
struct Chunk {
  Chunk *next;
  unsigned char *buf;
  size_t used;
  size_t cap;
};

typedef struct {
  Chunk *head;
  size_t total;
  size_t limit;
} Arena;

static void arena_init(Arena *a, size_t limit) {
  a->head = NULL;
  a->total = 0u;
  a->limit = limit;
}

static void arena_release(Arena *a) {
  Chunk *c = a->head;
  while (c != NULL) {
    Chunk *next = c->next;
    free(c->buf);
    free(c);
    c = next;
  }
  a->head = NULL;
  a->total = 0u;
}

static void *arena_alloc(Arena *a, size_t size) {
  Chunk *c = a->head;
  size_t aligned;
  if (size == 0u)
    size = 1u;
  if (c != NULL) {
    aligned = (c->used + 7u) & ~(size_t)7u;
    if (aligned >= c->used && aligned <= c->cap && size <= c->cap - aligned) {
      void *p = c->buf + aligned;
      c->used = aligned + size;
      memset(p, 0, size);
      return p;
    }
  }
  {
    size_t cap = size > 65536u ? size : 65536u;
    Chunk *nc;
    unsigned char *buf;
    if (cap > a->limit || a->total > a->limit - cap)
      return NULL;
    nc = malloc(sizeof *nc);
    if (nc == NULL)
      return NULL;
    buf = malloc(cap);
    if (buf == NULL) {
      free(nc);
      return NULL;
    }
    nc->next = a->head;
    nc->buf = buf;
    nc->used = size;
    nc->cap = cap;
    a->head = nc;
    a->total += cap;
    memset(buf, 0, size);
    return buf;
  }
}

static char *arena_strndup(Arena *a, const char *s, size_t len) {
  char *out;
  if (len == SIZE_MAX)
    return NULL;
  out = arena_alloc(a, len + 1u);
  if (out == NULL)
    return NULL;
  if (len > 0u)
    memcpy(out, s, len);
  out[len] = '\0';
  return out;
}

/* ---- Exact 4 x u64 prime field arithmetic (no 128-bit ints) ---- */

typedef enum {
  MPC_FIELD_BN254,
  MPC_FIELD_GOLDILOCKS
} MpcField;

typedef struct {
  uint64_t w[4];
} U256;

typedef struct {
  U256 v;
  uint8_t over;
} RawFe;

static const U256 PRIME_BN254 = {
  {0x43e1f593f0000001ULL, 0x2833e84879b97091ULL, 0xb85045b68181585dULL, 0x30644e72e131a029ULL}
};

static const U256 PRIME_GOLDILOCKS = {
  {0xffffffff00000001ULL, 0ULL, 0ULL, 0ULL}
};

static const U256 *field_prime(MpcField field) {
  switch (field) {
    case MPC_FIELD_BN254:
      return &PRIME_BN254;
    case MPC_FIELD_GOLDILOCKS:
      return &PRIME_GOLDILOCKS;
  }
  return &PRIME_BN254;
}

static U256 u256_zero(void) {
  U256 r = {{0u, 0u, 0u, 0u}};
  return r;
}

static U256 u256_one(void) {
  U256 r = {{1u, 0u, 0u, 0u}};
  return r;
}

static int u256_is_zero(const U256 *a) {
  return (a->w[0] | a->w[1] | a->w[2] | a->w[3]) == 0u ? 1 : 0;
}

static int u256_eq(const U256 *a, const U256 *b) {
  return a->w[0] == b->w[0] && a->w[1] == b->w[1] &&
         a->w[2] == b->w[2] && a->w[3] == b->w[3] ? 1 : 0;
}

static int u256_cmp(const U256 *a, const U256 *b) {
  unsigned i;
  for (i = 4u; i > 0u; i--) {
    if (a->w[i - 1u] != b->w[i - 1u])
      return a->w[i - 1u] < b->w[i - 1u] ? -1 : 1;
  }
  return 0;
}

static int raw_fe_lt_p(MpcField field, const RawFe *r) {
  if (r->over)
    return 0;
  return u256_cmp(&r->v, field_prime(field)) < 0 ? 1 : 0;
}

static void u256_sub_raw(U256 *out, const U256 *a, const U256 *b) {
  U256 r;
  uint64_t borrow = 0u;
  unsigned i;
  for (i = 0u; i < 4u; i++) {
    uint64_t d1 = a->w[i] - b->w[i];
    uint64_t b1 = a->w[i] < b->w[i] ? 1u : 0u;
    uint64_t d2 = d1 - borrow;
    uint64_t b2 = d1 < borrow ? 1u : 0u;
    r.w[i] = d2;
    borrow = b1 + b2;
  }
  *out = r;
}

static void fe_add(MpcField field, U256 *out, const U256 *a, const U256 *b) {
  const U256 *p = field_prime(field);
  U256 s;
  uint64_t carry = 0u;
  unsigned i;
  for (i = 0u; i < 4u; i++) {
    uint64_t t1 = a->w[i] + b->w[i];
    uint64_t c1 = t1 < a->w[i] ? 1u : 0u;
    uint64_t t2 = t1 + carry;
    uint64_t c2 = t2 < t1 ? 1u : 0u;
    s.w[i] = t2;
    carry = c1 + c2;
  }
  if (carry != 0u || u256_cmp(&s, p) >= 0)
    u256_sub_raw(&s, &s, p);
  *out = s;
}

static void fe_sub(MpcField field, U256 *out, const U256 *a, const U256 *b) {
  const U256 *p = field_prime(field);
  if (u256_cmp(a, b) >= 0) {
    u256_sub_raw(out, a, b);
  } else {
    U256 diff;
    u256_sub_raw(&diff, b, a);
    u256_sub_raw(out, p, &diff);
  }
}

static void fe_mul(MpcField field, U256 *out, const U256 *a, const U256 *b) {
  U256 acc = u256_zero();
  U256 cur = *a;
  unsigned nlimbs = 4u;
  unsigned limb;
  unsigned bit;
  switch (field) {
    case MPC_FIELD_BN254:
      nlimbs = 4u;
      break;
    case MPC_FIELD_GOLDILOCKS:
      nlimbs = 1u;
      break;
  }
  for (limb = 0u; limb < nlimbs; limb++) {
    uint64_t w = b->w[limb];
    for (bit = 0u; bit < 64u; bit++) {
      if (((w >> bit) & 1u) != 0u)
        fe_add(field, &acc, &acc, &cur);
      fe_add(field, &cur, &cur, &cur);
    }
  }
  *out = acc;
}

static void u256_to_hex(char out[67], const U256 *x) {
  static const char HEX[] = "0123456789abcdef";
  unsigned k = 3u;
  unsigned pos = 0u;
  int started = 0;
  if (u256_is_zero(x)) {
    memcpy(out, "0x0", 4u);
    return;
  }
  out[pos++] = '0';
  out[pos++] = 'x';
  while (k > 0u && x->w[k] == 0u)
    k--;
  for (;;) {
    uint64_t w = x->w[k];
    unsigned shift;
    for (shift = 64u; shift > 0u; shift -= 4u) {
      unsigned nib = (unsigned)((w >> (shift - 4u)) & 0xfu);
      if (started || nib != 0u) {
        out[pos++] = HEX[nib];
        started = 1;
      }
    }
    if (k == 0u)
      break;
    k--;
  }
  out[pos] = '\0';
}

/* Parses canonical decimal digits ("0" or [1-9][0-9]*) into RawFe.
 * Sets over = 1 if value >= 2^256 (checked against p later in Check 2). */
static int parse_fe_dec(const char *s, size_t len, RawFe *out) {
  uint32_t d[8];
  uint8_t over = 0u;
  size_t i;
  unsigned k;
  if (len == 0u)
    return 0;
  if (len > 1u && s[0] == '0')
    return 0;
  memset(d, 0, sizeof d);
  for (i = 0u; i < len; i++) {
    uint64_t carry;
    if (s[i] < '0' || s[i] > '9')
      return 0;
    carry = (uint64_t)(s[i] - '0');
    if (!over) {
      for (k = 0u; k < 8u; k++) {
        uint64_t cur = (uint64_t)d[k] * 10u + carry;
        d[k] = (uint32_t)cur;
        carry = cur >> 32;
      }
      if (carry != 0u)
        over = 1u;
    }
  }
  out->over = over;
  for (k = 0u; k < 4u; k++)
    out->v.w[k] = (uint64_t)d[2u * k] | ((uint64_t)d[2u * k + 1u] << 32);
  return 1;
}

static int parse_u32_dec(const char *s, size_t len, uint32_t *out) {
  uint64_t v = 0u;
  size_t i;
  if (len == 0u || len > 10u)
    return 0;
  if (len > 1u && s[0] == '0')
    return 0;
  for (i = 0u; i < len; i++) {
    if (s[i] < '0' || s[i] > '9')
      return 0;
    v = v * 10u + (uint64_t)(s[i] - '0');
    if (v > (uint64_t)UINT32_MAX)
      return 0;
  }
  *out = (uint32_t)v;
  return 1;
}

/* ---- Strict JSON parser ---- */

typedef enum {
  J_OBJ,
  J_ARR,
  J_STR,
  J_INT
} JKind;

typedef struct JNode JNode;
struct JNode {
  JKind kind;
  const char *str;
  size_t str_len;
  int64_t num;
  const char **keys;
  JNode **items;
  size_t count;
};

typedef struct {
  const char *src;
  size_t len;
  size_t pos;
  uint32_t depth;
  Arena *arena;
  MpcErr *err;
} JReader;

static void *jfail(JReader *r, const char *msg) {
  mpc_fail(r->err, "MPC_JSON", "byte %lu: %s", (unsigned long)r->pos, msg);
  return NULL;
}

static void jspace(JReader *r) {
  while (r->pos < r->len) {
    char c = r->src[r->pos];
    if (c == ' ' || c == '\n' || c == '\r' || c == '\t')
      r->pos++;
    else
      break;
  }
}

static int jread_string(JReader *r, const char **out_str, size_t *out_len) {
  size_t start;
  size_t slen;
  char *copy;
  if (r->pos >= r->len || r->src[r->pos] != '"') {
    jfail(r, "expected a string");
    return 0;
  }
  r->pos++;
  start = r->pos;
  while (r->pos < r->len && r->src[r->pos] != '"') {
    unsigned char ch = (unsigned char)r->src[r->pos];
    if (ch == '\\' || ch < 0x20u) {
      jfail(r, "a string holds an escape or a control byte");
      return 0;
    }
    r->pos++;
  }
  if (r->pos >= r->len) {
    jfail(r, "a string has no end");
    return 0;
  }
  slen = r->pos - start;
  r->pos++;
  copy = arena_strndup(r->arena, r->src + start, slen);
  if (copy == NULL) {
    jfail(r, "memory limit reached");
    return 0;
  }
  *out_str = copy;
  *out_len = slen;
  return 1;
}

static JNode *jvalue(JReader *r);

static JNode *jobj(JReader *r) {
  const char **tkeys = NULL;
  JNode **tvals = NULL;
  size_t count = 0u;
  size_t cap = 0u;
  JNode *node;

  r->pos++; /* skip '{' */
  jspace(r);
  if (r->pos < r->len && r->src[r->pos] == '}') {
    r->pos++;
    node = arena_alloc(r->arena, sizeof *node);
    if (node == NULL)
      return jfail(r, "memory limit reached");
    node->kind = J_OBJ;
    return node;
  }

  r->depth++;
  for (;;) {
    const char *key = NULL;
    size_t klen = 0u;
    JNode *val;
    size_t i;

    jspace(r);
    if (r->pos >= r->len || r->src[r->pos] != '"') {
      jfail(r, "expected a key");
      goto fail;
    }
    if (!jread_string(r, &key, &klen))
      goto fail;
    (void)klen;
    if (count >= MPC_OBJECT_KEYS_MAX) {
      jfail(r, "an object has too many keys");
      goto fail;
    }
    for (i = 0u; i < count; i++) {
      if (strcmp(tkeys[i], key) == 0) {
        jfail(r, "a key occurs twice");
        goto fail;
      }
    }
    jspace(r);
    if (r->pos >= r->len || r->src[r->pos] != ':') {
      jfail(r, "expected ':'");
      goto fail;
    }
    r->pos++;
    val = jvalue(r);
    if (val == NULL)
      goto fail;

    if (count == cap) {
      size_t ncap = cap == 0u ? 8u : cap * 2u;
      const char **nk;
      JNode **nv;
      if (ncap < cap || ncap > SIZE_MAX / sizeof(JNode *)) {
        jfail(r, "memory limit reached");
        goto fail;
      }
      nk = realloc(tkeys, ncap * sizeof *nk);
      if (nk == NULL) {
        jfail(r, "memory limit reached");
        goto fail;
      }
      tkeys = nk;
      nv = realloc(tvals, ncap * sizeof *nv);
      if (nv == NULL) {
        jfail(r, "memory limit reached");
        goto fail;
      }
      tvals = nv;
      cap = ncap;
    }
    tkeys[count] = key;
    tvals[count] = val;
    count++;

    jspace(r);
    if (r->pos < r->len && r->src[r->pos] == ',') {
      r->pos++;
      continue;
    }
    if (r->pos < r->len && r->src[r->pos] == '}') {
      r->pos++;
      break;
    }
    jfail(r, "expected ',' or '}'");
    goto fail;
  }
  r->depth--;

  node = arena_alloc(r->arena, sizeof *node);
  if (node == NULL) {
    jfail(r, "memory limit reached");
    goto fail_nodepth;
  }
  node->kind = J_OBJ;
  node->count = count;
  node->keys = arena_alloc(r->arena, count * sizeof *node->keys);
  node->items = arena_alloc(r->arena, count * sizeof *node->items);
  if (node->keys == NULL || node->items == NULL) {
    jfail(r, "memory limit reached");
    goto fail_nodepth;
  }
  memcpy(node->keys, tkeys, count * sizeof *node->keys);
  memcpy(node->items, tvals, count * sizeof *node->items);
  free(tkeys);
  free(tvals);
  return node;

fail:
  r->depth--;
fail_nodepth:
  free(tkeys);
  free(tvals);
  return NULL;
}

static JNode *jarr(JReader *r) {
  JNode **tvals = NULL;
  size_t count = 0u;
  size_t cap = 0u;
  JNode *node;

  r->pos++; /* skip '[' */
  jspace(r);
  if (r->pos < r->len && r->src[r->pos] == ']') {
    r->pos++;
    node = arena_alloc(r->arena, sizeof *node);
    if (node == NULL)
      return jfail(r, "memory limit reached");
    node->kind = J_ARR;
    return node;
  }

  r->depth++;
  for (;;) {
    JNode *val = jvalue(r);
    if (val == NULL)
      goto fail;
    if (count == cap) {
      size_t ncap = cap == 0u ? 8u : cap * 2u;
      JNode **nv;
      if (ncap < cap || ncap > SIZE_MAX / sizeof(JNode *)) {
        jfail(r, "memory limit reached");
        goto fail;
      }
      nv = realloc(tvals, ncap * sizeof *nv);
      if (nv == NULL) {
        jfail(r, "memory limit reached");
        goto fail;
      }
      tvals = nv;
      cap = ncap;
    }
    tvals[count++] = val;

    jspace(r);
    if (r->pos < r->len && r->src[r->pos] == ',') {
      r->pos++;
      continue;
    }
    if (r->pos < r->len && r->src[r->pos] == ']') {
      r->pos++;
      break;
    }
    jfail(r, "expected ',' or ']'");
    goto fail;
  }
  r->depth--;

  node = arena_alloc(r->arena, sizeof *node);
  if (node == NULL) {
    jfail(r, "memory limit reached");
    goto fail_nodepth;
  }
  node->kind = J_ARR;
  node->count = count;
  node->items = arena_alloc(r->arena, count * sizeof *node->items);
  if (node->items == NULL) {
    jfail(r, "memory limit reached");
    goto fail_nodepth;
  }
  memcpy(node->items, tvals, count * sizeof *node->items);
  free(tvals);
  return node;

fail:
  r->depth--;
fail_nodepth:
  free(tvals);
  return NULL;
}

static JNode *jint(JReader *r) {
  int neg = 0;
  size_t start;
  unsigned digits = 0u;
  uint64_t mag = 0u;
  JNode *node;

  if (r->src[r->pos] == '-') {
    neg = 1;
    r->pos++;
  }
  start = r->pos;
  while (r->pos < r->len && digits < 18u && r->src[r->pos] >= '0' && r->src[r->pos] <= '9') {
    mag = mag * 10u + (uint64_t)(r->src[r->pos] - '0');
    digits++;
    r->pos++;
  }
  if (digits == 0u || (digits > 1u && r->src[start] == '0'))
    return jfail(r, "a number is not a small integer");
  if (r->pos < r->len) {
    char c = r->src[r->pos];
    if (c == '.' || c == 'e' || c == 'E' || (c >= '0' && c <= '9'))
      return jfail(r, "a number is not a small integer");
  }
  node = arena_alloc(r->arena, sizeof *node);
  if (node == NULL)
    return jfail(r, "memory limit reached");
  node->kind = J_INT;
  node->num = neg ? -(int64_t)mag : (int64_t)mag;
  return node;
}

static JNode *jvalue(JReader *r) {
  char c;
  jspace(r);
  if (r->depth >= MPC_DEPTH_LIMIT)
    return jfail(r, "the document is too deep");
  if (r->pos >= r->len)
    return jfail(r, "unexpected end of input");
  c = r->src[r->pos];
  if (c == '{')
    return jobj(r);
  if (c == '[')
    return jarr(r);
  if (c == '"') {
    const char *s = NULL;
    size_t slen = 0u;
    JNode *node;
    if (!jread_string(r, &s, &slen))
      return NULL;
    node = arena_alloc(r->arena, sizeof *node);
    if (node == NULL)
      return jfail(r, "memory limit reached");
    node->kind = J_STR;
    node->str = s;
    node->str_len = slen;
    return node;
  }
  if (c == '-' || (c >= '0' && c <= '9'))
    return jint(r);
  return jfail(r, "expected a value");
}

static JNode *json_parse(Arena *arena, const char *src, size_t len, MpcErr *err) {
  JReader r;
  JNode *root;
  r.src = src;
  r.len = len;
  r.pos = 0u;
  r.depth = 0u;
  r.arena = arena;
  r.err = err;
  root = jvalue(&r);
  if (root == NULL)
    return NULL;
  jspace(&r);
  if (r.pos != r.len)
    return jfail(&r, "text follows the document");
  return root;
}

static const JNode *jget(const JNode *obj, const char *key) {
  size_t i;
  if (obj == NULL || obj->kind != J_OBJ)
    return NULL;
  for (i = 0u; i < obj->count; i++) {
    if (strcmp(obj->keys[i], key) == 0)
      return obj->items[i];
  }
  return NULL;
}

/* ---- Decoded MPC bundle types ---- */

typedef enum {
  MPC_OP_INPUT,
  MPC_OP_ADD,
  MPC_OP_SUB,
  MPC_OP_SCALE,
  MPC_OP_MUL,
  MPC_OP_CORRUPT,
  MPC_OP_SELECT
} MpcOp;

typedef enum {
  BR_OP_XOR,
  BR_OP_AND,
  BR_OP_INV,
  BR_OP_EQW,
  BR_OP_EQ
} BristolOp;

typedef struct {
  BristolOp op;
  uint32_t in_a;
  uint32_t in_b;
  uint32_t out_wire;
} BristolGate;

typedef struct {
  uint32_t hdr_G;
  uint32_t hdr_W;
  uint32_t hdr_B;
  uint32_t hdr_O;
  uint8_t hdr_in_widths_ok;
  uint8_t hdr_out_widths_ok;
  BristolGate *gates;
  uint32_t gate_count;
} BristolData;

typedef struct {
  MpcOp op;
  int64_t input_raw;
  uint32_t input_idx;
  RawFe k;
  int64_t triple_raw;
  uint32_t triple_idx;
  int64_t wire_raw;
  uint32_t wire_idx;
  int64_t args_raw[2];
  uint32_t args[2];
} MpcGate;

typedef struct {
  RawFe x[MPC_PARTIES_MAX];
  uint32_t x_len;
  RawFe m[MPC_PARTIES_MAX];
  uint32_t m_len;
} MpcShare;

typedef struct {
  MpcShare sh[3];
} MpcTriple;

typedef struct {
  RawFe key[MPC_PARTIES_MAX];
  uint32_t key_len;
  MpcShare *shares;
  uint32_t share_count;
  MpcTriple *triples;
  uint32_t triple_count;
  const char *bits;
  size_t bits_len;
  RawFe *mac;
  uint32_t mac_count;
  uint8_t out_ok;
  RawFe out_val;
} MpcRow;

typedef struct {
  const char *name;
  MpcField field;
  uint32_t n;
  uint32_t shares;
  uint32_t triples;
  uint32_t bits;
  MpcGate *gates;
  uint32_t gate_count;
  uint32_t mul_count;
  int64_t output_raw;
  uint32_t output_idx;
  uint8_t has_bristol;
  BristolData bristol;
  MpcRow *witness;
  uint32_t witness_count;
} MpcCircuit;

typedef struct {
  MpcCircuit *circuits;
  uint32_t circuit_count;
} MpcBundle;

/* ---- Schema decoder (section 4 -> MPC_JSON) ---- */

static const char *const ROOT_KEYS[] = {"notary-mpc", "circuits"};
static const char *const CIRCUIT_REQ_KEYS[] = {
  "name", "field", "n", "inputs", "gates", "output", "witness"
};
static const char *const INPUTS_KEYS[] = {"shares", "triples", "bits"};
static const char *const GATE_INPUT_KEYS[] = {"op", "input"};
static const char *const GATE_BIN_KEYS[] = {"op", "args"};
static const char *const GATE_SCALE_KEYS[] = {"op", "k", "args"};
static const char *const GATE_MUL_KEYS[] = {"op", "triple", "args"};
static const char *const GATE_SELECT_KEYS[] = {"op", "wire", "args"};
static const char *const ROW_KEYS[] = {"key", "shares", "triples", "bits", "mac", "out"};
static const char *const SHARE_KEYS[] = {"x", "m"};
static const char *const OUT_OK_KEYS[] = {"status", "value"};
static const char *const OUT_ABORT_KEYS[] = {"status"};

static int want_keys(MpcErr *err, const char *cname, const char *where,
                     const JNode *obj, const char *const *allowed, size_t nkeys) {
  size_t i;
  size_t j;
  if (obj == NULL || obj->kind != J_OBJ)
    return mpc_circ_fail(err, cname, "MPC_JSON", "%s: expected an object", where);
  for (i = 0u; i < obj->count; i++) {
    int found = 0;
    for (j = 0u; j < nkeys; j++) {
      if (strcmp(obj->keys[i], allowed[j]) == 0) {
        found = 1;
        break;
      }
    }
    if (!found)
      return mpc_circ_fail(err, cname, "MPC_JSON", "%s: unknown key '%s'", where, obj->keys[i]);
  }
  if (obj->count != nkeys)
    return mpc_circ_fail(err, cname, "MPC_JSON", "%s: missing required key", where);
  return 1;
}

static int want_circuit_keys(MpcErr *err, const JNode *obj, uint8_t *has_bristol) {
  size_t i;
  size_t j;
  size_t req_seen = 0u;
  uint8_t br = 0u;
  if (obj == NULL || obj->kind != J_OBJ)
    return mpc_fail(err, "MPC_JSON", "circuit: expected an object");
  for (i = 0u; i < obj->count; i++) {
    int found = 0;
    if (strcmp(obj->keys[i], "bristol") == 0) {
      br = 1u;
      continue;
    }
    for (j = 0u; j < 7u; j++) {
      if (strcmp(obj->keys[i], CIRCUIT_REQ_KEYS[j]) == 0) {
        found = 1;
        req_seen++;
        break;
      }
    }
    if (!found)
      return mpc_fail(err, "MPC_JSON", "circuit: unknown key '%s'", obj->keys[i]);
  }
  if (req_seen != 7u)
    return mpc_fail(err, "MPC_JSON", "circuit: missing required key");
  *has_bristol = br;
  return 1;
}

/* Splits a Bristol line strictly on single spaces. Rejects empty, leading/trailing
 * space, double space, or non-space whitespace. */
static int bristol_next_tok(const char *s, size_t len, size_t *pos,
                            const char **tok, size_t *tok_len) {
  size_t start;
  if (*pos >= len)
    return 0;
  if (*pos > 0u) {
    if (s[*pos] != ' ')
      return -1;
    (*pos)++;
    if (*pos >= len || s[*pos] == ' ')
      return -1;
  } else if (s[0] == ' ') {
    return -1;
  }
  start = *pos;
  while (*pos < len && s[*pos] != ' ') {
    unsigned char ch = (unsigned char)s[*pos];
    if (ch <= 0x20u || ch >= 0x7fu)
      return -1;
    (*pos)++;
  }
  *tok = s + start;
  *tok_len = *pos - start;
  return 1;
}

static int parse_bristol_widths_line(const char *s, size_t len, uint32_t *out_count,
                                     uint8_t *out_widths_ok) {
  size_t pos = 0u;
  const char *tok = NULL;
  size_t tlen = 0u;
  uint32_t cnt = 0u;
  uint32_t i;
  uint8_t all_one = 1u;
  if (bristol_next_tok(s, len, &pos, &tok, &tlen) != 1 || !parse_u32_dec(tok, tlen, &cnt))
    return 0;
  if (cnt > MPC_BRISTOL_GATES_MAX)
    return 0;
  for (i = 0u; i < cnt; i++) {
    uint32_t w = 0u;
    if (bristol_next_tok(s, len, &pos, &tok, &tlen) != 1 || !parse_u32_dec(tok, tlen, &w))
      return 0;
    if (w != 1u)
      all_one = 0u;
  }
  if (pos != len)
    return 0;
  *out_count = cnt;
  *out_widths_ok = all_one;
  return 1;
}

static int parse_bristol_gate_line(const char *s, size_t len, BristolGate *out) {
  size_t pos = 0u;
  const char *toks[6];
  size_t tlens[6];
  unsigned ntoks = 0u;
  uint32_t nin = 0u;
  uint32_t nout = 0u;
  int rc;
  while ((rc = bristol_next_tok(s, len, &pos, &toks[ntoks], &tlens[ntoks])) == 1) {
    ntoks++;
    if (ntoks == 6u) {
      if (pos != len)
        return 0;
      break;
    }
  }
  if (rc < 0 || pos != len)
    return 0;
  if (ntoks != 5u && ntoks != 6u)
    return 0;
  if (!parse_u32_dec(toks[0], tlens[0], &nin) || !parse_u32_dec(toks[1], tlens[1], &nout))
    return 0;
  if (nout != 1u)
    return 0;
  if (ntoks == 6u) {
    if (nin != 2u)
      return 0;
    if (!parse_u32_dec(toks[2], tlens[2], &out->in_a) ||
        !parse_u32_dec(toks[3], tlens[3], &out->in_b) ||
        !parse_u32_dec(toks[4], tlens[4], &out->out_wire))
      return 0;
    if (tlens[5] == 3u && memcmp(toks[5], "XOR", 3u) == 0) {
      out->op = BR_OP_XOR;
      return 1;
    }
    if (tlens[5] == 3u && memcmp(toks[5], "AND", 3u) == 0) {
      out->op = BR_OP_AND;
      return 1;
    }
    return 0;
  }
  /* ntoks == 5u */
  if (nin != 1u)
    return 0;
  if (!parse_u32_dec(toks[2], tlens[2], &out->in_a) ||
      !parse_u32_dec(toks[3], tlens[3], &out->out_wire))
    return 0;
  out->in_b = 0u;
  if (tlens[4] == 3u && memcmp(toks[4], "INV", 3u) == 0) {
    out->op = BR_OP_INV;
    return 1;
  }
  if (tlens[4] == 3u && memcmp(toks[4], "EQW", 3u) == 0) {
    out->op = BR_OP_EQW;
    return 1;
  }
  if (tlens[4] == 2u && memcmp(toks[4], "EQ", 2u) == 0) {
    out->op = BR_OP_EQ;
    return 1;
  }
  return 0;
}

static int decode_bristol(Arena *arena, MpcErr *err, const char *cname,
                          const JNode *arr, BristolData *bd) {
  size_t i;
  size_t pos = 0u;
  const char *tok = NULL;
  size_t tlen = 0u;
  uint32_t gcount;
  if (arr == NULL || arr->kind != J_ARR)
    return mpc_circ_fail(err, cname, "MPC_JSON", "bristol: expected a list of lines");
  if (arr->count < 3u || arr->count > 3u + MPC_BRISTOL_GATES_MAX)
    return mpc_circ_fail(err, cname, "MPC_JSON", "bristol: line count out of range");
  for (i = 0u; i < arr->count; i++) {
    if (arr->items[i]->kind != J_STR)
      return mpc_circ_fail(err, cname, "MPC_JSON", "bristol[%lu]: expected a string",
                           (unsigned long)i);
  }
  /* Line 0: "G W" */
  if (bristol_next_tok(arr->items[0]->str, arr->items[0]->str_len, &pos, &tok, &tlen) != 1 ||
      !parse_u32_dec(tok, tlen, &bd->hdr_G) ||
      bristol_next_tok(arr->items[0]->str, arr->items[0]->str_len, &pos, &tok, &tlen) != 1 ||
      !parse_u32_dec(tok, tlen, &bd->hdr_W) ||
      pos != arr->items[0]->str_len)
    return mpc_circ_fail(err, cname, "MPC_JSON", "bristol[0]: invalid header line");
  /* Line 1: "B 1 ... 1" */
  if (!parse_bristol_widths_line(arr->items[1]->str, arr->items[1]->str_len,
                                 &bd->hdr_B, &bd->hdr_in_widths_ok))
    return mpc_circ_fail(err, cname, "MPC_JSON", "bristol[1]: invalid input header line");
  /* Line 2: "O 1 ... 1" */
  if (!parse_bristol_widths_line(arr->items[2]->str, arr->items[2]->str_len,
                                 &bd->hdr_O, &bd->hdr_out_widths_ok))
    return mpc_circ_fail(err, cname, "MPC_JSON", "bristol[2]: invalid output header line");

  gcount = (uint32_t)(arr->count - 3u);
  bd->gate_count = gcount;
  if (gcount > 0u) {
    bd->gates = arena_alloc(arena, (size_t)gcount * sizeof *bd->gates);
    if (bd->gates == NULL)
      return mpc_fail(err, "MPC_JSON", "memory limit reached");
  }
  for (i = 0u; i < (size_t)gcount; i++) {
    if (!parse_bristol_gate_line(arr->items[3u + i]->str, arr->items[3u + i]->str_len,
                                 &bd->gates[i]))
      return mpc_circ_fail(err, cname, "MPC_JSON", "bristol[%lu]: invalid gate line",
                           (unsigned long)(3u + i));
  }
  return 1;
}

static int decode_args(MpcErr *err, const char *cname, uint32_t idx,
                       const JNode *obj, uint32_t want_n, int64_t out[2]) {
  const JNode *a = jget(obj, "args");
  uint32_t i;
  if (a == NULL || a->kind != J_ARR || a->count != (size_t)want_n)
    return mpc_circ_fail(err, cname, "MPC_JSON", "gate %u: args must be a list of %u integer(s)",
                         (unsigned)idx, (unsigned)want_n);
  for (i = 0u; i < want_n; i++) {
    if (a->items[i]->kind != J_INT)
      return mpc_circ_fail(err, cname, "MPC_JSON", "gate %u: args[%u] must be an integer",
                           (unsigned)idx, (unsigned)i);
    out[i] = a->items[i]->num;
  }
  return 1;
}

static int decode_gate(MpcErr *err, const char *cname, uint32_t idx,
                       const JNode *obj, MpcGate *out) {
  const JNode *op_n;
  const char *op;
  if (obj == NULL || obj->kind != J_OBJ)
    return mpc_circ_fail(err, cname, "MPC_JSON", "gate %u: expected an object", (unsigned)idx);
  op_n = jget(obj, "op");
  if (op_n == NULL || op_n->kind != J_STR)
    return mpc_circ_fail(err, cname, "MPC_JSON", "gate %u: missing or non-string op", (unsigned)idx);
  op = op_n->str;

  if (strcmp(op, "input") == 0) {
    const JNode *in_n;
    if (!want_keys(err, cname, "input gate", obj, GATE_INPUT_KEYS, 2u))
      return 0;
    in_n = jget(obj, "input");
    if (in_n == NULL || in_n->kind != J_INT)
      return mpc_circ_fail(err, cname, "MPC_JSON", "gate %u: input must be an integer", (unsigned)idx);
    out->op = MPC_OP_INPUT;
    out->input_raw = in_n->num;
    return 1;
  }
  if (strcmp(op, "add") == 0 || strcmp(op, "sub") == 0) {
    if (!want_keys(err, cname, "add/sub gate", obj, GATE_BIN_KEYS, 2u))
      return 0;
    out->op = strcmp(op, "add") == 0 ? MPC_OP_ADD : MPC_OP_SUB;
    return decode_args(err, cname, idx, obj, 2u, out->args_raw);
  }
  if (strcmp(op, "scale") == 0) {
    const JNode *k_n;
    if (!want_keys(err, cname, "scale gate", obj, GATE_SCALE_KEYS, 3u))
      return 0;
    k_n = jget(obj, "k");
    if (k_n == NULL || k_n->kind != J_STR || !parse_fe_dec(k_n->str, k_n->str_len, &out->k))
      return mpc_circ_fail(err, cname, "MPC_JSON", "gate %u: invalid canonical decimal FE k",
                           (unsigned)idx);
    out->op = MPC_OP_SCALE;
    return decode_args(err, cname, idx, obj, 1u, out->args_raw);
  }
  if (strcmp(op, "mul") == 0) {
    const JNode *t_n;
    if (!want_keys(err, cname, "mul gate", obj, GATE_MUL_KEYS, 3u))
      return 0;
    t_n = jget(obj, "triple");
    if (t_n == NULL || t_n->kind != J_INT)
      return mpc_circ_fail(err, cname, "MPC_JSON", "gate %u: triple must be an integer", (unsigned)idx);
    out->op = MPC_OP_MUL;
    out->triple_raw = t_n->num;
    return decode_args(err, cname, idx, obj, 2u, out->args_raw);
  }
  if (strcmp(op, "corrupt") == 0) {
    if (!want_keys(err, cname, "corrupt gate", obj, GATE_BIN_KEYS, 2u))
      return 0;
    out->op = MPC_OP_CORRUPT;
    return decode_args(err, cname, idx, obj, 1u, out->args_raw);
  }
  if (strcmp(op, "select") == 0) {
    const JNode *w_n;
    if (!want_keys(err, cname, "select gate", obj, GATE_SELECT_KEYS, 3u))
      return 0;
    w_n = jget(obj, "wire");
    if (w_n == NULL || w_n->kind != J_INT)
      return mpc_circ_fail(err, cname, "MPC_JSON", "gate %u: wire must be an integer", (unsigned)idx);
    out->op = MPC_OP_SELECT;
    out->wire_raw = w_n->num;
    return decode_args(err, cname, idx, obj, 2u, out->args_raw);
  }
  return mpc_circ_fail(err, cname, "MPC_JSON", "gate %u: unknown op '%s'", (unsigned)idx, op);
}

static int decode_party_list(MpcErr *err, const char *cname, const char *where,
                             const JNode *arr, RawFe out[MPC_PARTIES_MAX], uint32_t *out_len) {
  size_t i;
  if (arr == NULL || arr->kind != J_ARR)
    return mpc_circ_fail(err, cname, "MPC_JSON", "%s: expected a list of FE strings", where);
  if (arr->count > MPC_PARTIES_MAX)
    return mpc_circ_fail(err, cname, "MPC_JSON", "%s: party list exceeds %u entries",
                         where, (unsigned)MPC_PARTIES_MAX);
  for (i = 0u; i < arr->count; i++) {
    const JNode *it = arr->items[i];
    if (it->kind != J_STR || !parse_fe_dec(it->str, it->str_len, &out[i]))
      return mpc_circ_fail(err, cname, "MPC_JSON", "%s[%lu]: invalid canonical decimal FE",
                           where, (unsigned long)i);
  }
  *out_len = (uint32_t)arr->count;
  return 1;
}

static int decode_share(MpcErr *err, const char *cname, const char *where,
                        const JNode *obj, MpcShare *out) {
  if (!want_keys(err, cname, where, obj, SHARE_KEYS, 2u))
    return 0;
  if (!decode_party_list(err, cname, "share.x", jget(obj, "x"), out->x, &out->x_len))
    return 0;
  if (!decode_party_list(err, cname, "share.m", jget(obj, "m"), out->m, &out->m_len))
    return 0;
  return 1;
}

static int decode_row(Arena *arena, MpcErr *err, const char *cname, uint32_t ridx,
                      const JNode *obj, MpcRow *row) {
  const JNode *key_n;
  const JNode *sh_n;
  const JNode *tr_n;
  const JNode *bits_n;
  const JNode *mac_n;
  const JNode *out_n;
  const JNode *st_n;
  size_t i;

  if (!want_keys(err, cname, "witness row", obj, ROW_KEYS, 6u))
    return 0;

  key_n = jget(obj, "key");
  if (!decode_party_list(err, cname, "witness.key", key_n, row->key, &row->key_len))
    return 0;

  sh_n = jget(obj, "shares");
  if (sh_n == NULL || sh_n->kind != J_ARR || sh_n->count > MPC_SHARES_MAX)
    return mpc_circ_fail(err, cname, "MPC_JSON", "witness[%u]: shares must be a list of 0..%u entries",
                         (unsigned)ridx, (unsigned)MPC_SHARES_MAX);
  row->share_count = (uint32_t)sh_n->count;
  if (row->share_count > 0u) {
    row->shares = arena_alloc(arena, (size_t)row->share_count * sizeof *row->shares);
    if (row->shares == NULL)
      return mpc_fail(err, "MPC_JSON", "memory limit reached");
    for (i = 0u; i < sh_n->count; i++) {
      if (!decode_share(err, cname, "witness share", sh_n->items[i], &row->shares[i]))
        return 0;
    }
  }

  tr_n = jget(obj, "triples");
  if (tr_n == NULL || tr_n->kind != J_ARR || tr_n->count > MPC_TRIPLES_MAX)
    return mpc_circ_fail(err, cname, "MPC_JSON", "witness[%u]: triples must be a list of 0..%u entries",
                         (unsigned)ridx, (unsigned)MPC_TRIPLES_MAX);
  row->triple_count = (uint32_t)tr_n->count;
  if (row->triple_count > 0u) {
    row->triples = arena_alloc(arena, (size_t)row->triple_count * sizeof *row->triples);
    if (row->triples == NULL)
      return mpc_fail(err, "MPC_JSON", "memory limit reached");
    for (i = 0u; i < tr_n->count; i++) {
      const JNode *t = tr_n->items[i];
      unsigned k;
      if (t->kind != J_ARR || t->count != 3u)
        return mpc_circ_fail(err, cname, "MPC_JSON",
                             "witness[%u]: triples[%lu] must be a list of 3 shares",
                             (unsigned)ridx, (unsigned long)i);
      for (k = 0u; k < 3u; k++) {
        if (!decode_share(err, cname, "triple share", t->items[k], &row->triples[i].sh[k]))
          return 0;
      }
    }
  }

  bits_n = jget(obj, "bits");
  if (bits_n == NULL || bits_n->kind != J_STR)
    return mpc_circ_fail(err, cname, "MPC_JSON", "witness[%u]: bits must be a string", (unsigned)ridx);
  row->bits = bits_n->str;
  row->bits_len = bits_n->str_len;

  mac_n = jget(obj, "mac");
  if (mac_n == NULL || mac_n->kind != J_ARR || mac_n->count > MPC_MAC_MAX)
    return mpc_circ_fail(err, cname, "MPC_JSON", "witness[%u]: mac list out of range", (unsigned)ridx);
  row->mac_count = (uint32_t)mac_n->count;
  if (row->mac_count > 0u) {
    row->mac = arena_alloc(arena, (size_t)row->mac_count * sizeof *row->mac);
    if (row->mac == NULL)
      return mpc_fail(err, "MPC_JSON", "memory limit reached");
    for (i = 0u; i < mac_n->count; i++) {
      const JNode *it = mac_n->items[i];
      if (it->kind != J_STR || !parse_fe_dec(it->str, it->str_len, &row->mac[i]))
        return mpc_circ_fail(err, cname, "MPC_JSON",
                             "witness[%u]: mac[%lu]: invalid canonical decimal FE",
                             (unsigned)ridx, (unsigned long)i);
    }
  }

  out_n = jget(obj, "out");
  if (out_n == NULL || out_n->kind != J_OBJ)
    return mpc_circ_fail(err, cname, "MPC_JSON", "witness[%u]: out must be an object", (unsigned)ridx);
  st_n = jget(out_n, "status");
  if (st_n == NULL || st_n->kind != J_STR)
    return mpc_circ_fail(err, cname, "MPC_JSON", "witness[%u]: out.status must be a string",
                         (unsigned)ridx);
  if (strcmp(st_n->str, "ok") == 0) {
    const JNode *val_n;
    if (!want_keys(err, cname, "out", out_n, OUT_OK_KEYS, 2u))
      return 0;
    val_n = jget(out_n, "value");
    if (val_n == NULL || val_n->kind != J_STR || !parse_fe_dec(val_n->str, val_n->str_len, &row->out_val))
      return mpc_circ_fail(err, cname, "MPC_JSON",
                           "witness[%u]: out.value: invalid canonical decimal FE", (unsigned)ridx);
    row->out_ok = 1u;
  } else if (strcmp(st_n->str, "abort") == 0) {
    if (!want_keys(err, cname, "out", out_n, OUT_ABORT_KEYS, 1u))
      return 0;
    row->out_ok = 0u;
  } else {
    return mpc_circ_fail(err, cname, "MPC_JSON", "witness[%u]: unknown out.status '%s'",
                         (unsigned)ridx, st_n->str);
  }
  return 1;
}

static int decode_circuit(Arena *arena, const JNode *obj, MpcCircuit *c, MpcErr *err) {
  const JNode *name_n;
  const JNode *field_n;
  const JNode *n_n;
  const JNode *in_n;
  const JNode *sh_n;
  const JNode *tr_n;
  const JNode *bits_n;
  const JNode *gates_n;
  const JNode *out_n;
  const JNode *wit_n;
  uint32_t i;

  if (!want_circuit_keys(err, obj, &c->has_bristol))
    return 0;

  name_n = jget(obj, "name");
  if (name_n == NULL || name_n->kind != J_STR ||
      name_n->str_len < 1u || name_n->str_len > MPC_NAME_MAX)
    return mpc_fail(err, "MPC_JSON", "circuit name must be 1..%u bytes", (unsigned)MPC_NAME_MAX);
  c->name = name_n->str;

  field_n = jget(obj, "field");
  if (field_n == NULL || field_n->kind != J_STR)
    return mpc_circ_fail(err, c->name, "MPC_JSON", "field must be 'bn254-fr' or 'goldilocks'");
  if (strcmp(field_n->str, "bn254-fr") == 0)
    c->field = MPC_FIELD_BN254;
  else if (strcmp(field_n->str, "goldilocks") == 0)
    c->field = MPC_FIELD_GOLDILOCKS;
  else
    return mpc_circ_fail(err, c->name, "MPC_JSON", "unknown field '%s'", field_n->str);

  n_n = jget(obj, "n");
  if (n_n == NULL || n_n->kind != J_INT || n_n->num < 0 || n_n->num > (int64_t)MPC_PARTIES_READER_MAX)
    return mpc_circ_fail(err, c->name, "MPC_JSON", "n must be an integer in 0..%u",
                         (unsigned)MPC_PARTIES_READER_MAX);
  c->n = (uint32_t)n_n->num;

  in_n = jget(obj, "inputs");
  if (!want_keys(err, c->name, "inputs", in_n, INPUTS_KEYS, 3u))
    return 0;
  sh_n = jget(in_n, "shares");
  tr_n = jget(in_n, "triples");
  bits_n = jget(in_n, "bits");
  if (sh_n == NULL || sh_n->kind != J_INT || sh_n->num < 0 || sh_n->num > (int64_t)MPC_SHARES_MAX)
    return mpc_circ_fail(err, c->name, "MPC_JSON", "inputs.shares must be 0..%u", (unsigned)MPC_SHARES_MAX);
  if (tr_n == NULL || tr_n->kind != J_INT || tr_n->num < 0 || tr_n->num > (int64_t)MPC_TRIPLES_MAX)
    return mpc_circ_fail(err, c->name, "MPC_JSON", "inputs.triples must be 0..%u", (unsigned)MPC_TRIPLES_MAX);
  if (bits_n == NULL || bits_n->kind != J_INT || bits_n->num < 0 || bits_n->num > (int64_t)MPC_BITS_MAX)
    return mpc_circ_fail(err, c->name, "MPC_JSON", "inputs.bits must be 0..%u", (unsigned)MPC_BITS_MAX);
  c->shares = (uint32_t)sh_n->num;
  c->triples = (uint32_t)tr_n->num;
  c->bits = (uint32_t)bits_n->num;

  gates_n = jget(obj, "gates");
  if (gates_n == NULL || gates_n->kind != J_ARR || gates_n->count > MPC_GATES_MAX)
    return mpc_circ_fail(err, c->name, "MPC_JSON", "gates must be a list of 0..%u entries",
                         (unsigned)MPC_GATES_MAX);
  c->gate_count = (uint32_t)gates_n->count;
  if (c->gate_count > 0u) {
    c->gates = arena_alloc(arena, (size_t)c->gate_count * sizeof *c->gates);
    if (c->gates == NULL)
      return mpc_fail(err, "MPC_JSON", "memory limit reached");
    for (i = 0u; i < c->gate_count; i++) {
      if (!decode_gate(err, c->name, i, gates_n->items[i], &c->gates[i]))
        return 0;
    }
  }

  out_n = jget(obj, "output");
  if (out_n == NULL || out_n->kind != J_INT)
    return mpc_circ_fail(err, c->name, "MPC_JSON", "output must be an integer");
  c->output_raw = out_n->num;

  if (c->has_bristol) {
    if (!decode_bristol(arena, err, c->name, jget(obj, "bristol"), &c->bristol))
      return 0;
  }

  wit_n = jget(obj, "witness");
  if (wit_n == NULL || wit_n->kind != J_ARR || wit_n->count > MPC_WITNESS_MAX)
    return mpc_circ_fail(err, c->name, "MPC_JSON", "witness must be a list of 0..%u entries",
                         (unsigned)MPC_WITNESS_MAX);
  c->witness_count = (uint32_t)wit_n->count;
  if (c->witness_count > 0u) {
    c->witness = arena_alloc(arena, (size_t)c->witness_count * sizeof *c->witness);
    if (c->witness == NULL)
      return mpc_fail(err, "MPC_JSON", "memory limit reached");
    for (i = 0u; i < c->witness_count; i++) {
      if (!decode_row(arena, err, c->name, i, wit_n->items[i], &c->witness[i]))
        return 0;
    }
  }
  return 1;
}

static int decode_bundle(Arena *arena, const JNode *root, MpcBundle *b, MpcErr *err) {
  const JNode *ver_n;
  const JNode *circs_n;
  uint32_t i;

  if (!want_keys(err, NULL, "bundle", root, ROOT_KEYS, 2u))
    return 0;
  ver_n = jget(root, "notary-mpc");
  if (ver_n == NULL || ver_n->kind != J_INT || ver_n->num != 1)
    return mpc_fail(err, "MPC_JSON", "notary-mpc: expected version 1");
  circs_n = jget(root, "circuits");
  if (circs_n == NULL || circs_n->kind != J_ARR ||
      circs_n->count < 1u || circs_n->count > MPC_CIRCUITS_MAX)
    return mpc_fail(err, "MPC_JSON", "circuits: expected a list of 1..%u entries",
                    (unsigned)MPC_CIRCUITS_MAX);

  b->circuit_count = (uint32_t)circs_n->count;
  b->circuits = arena_alloc(arena, (size_t)b->circuit_count * sizeof *b->circuits);
  if (b->circuits == NULL)
    return mpc_fail(err, "MPC_JSON", "memory limit reached");
  for (i = 0u; i < b->circuit_count; i++) {
    if (!decode_circuit(arena, circs_n->items[i], &b->circuits[i], err))
      return 0;
  }
  return 1;
}

/* ---- Plain SPDZ and Bristol Fashion evaluator (section 2) ---- */

typedef struct {
  U256 x[MPC_PARTIES_MAX];
  U256 m[MPC_PARTIES_MAX];
  uint8_t bad;
} GateVal;

typedef struct {
  GateVal *vals;
  U256 *mac_buf;
  uint8_t *br_wires;
} EvalScratch;

static void eval_bristol(const BristolData *bd, const char *bits, uint8_t *wires) {
  uint32_t i;
  for (i = 0u; i < bd->hdr_B; i++)
    wires[i] = (uint8_t)(bits[i] - '0');
  for (i = 0u; i < bd->gate_count; i++) {
    const BristolGate *g = &bd->gates[i];
    uint8_t out_b = 0u;
    switch (g->op) {
      case BR_OP_XOR:
        out_b = (uint8_t)(wires[g->in_a] ^ wires[g->in_b]);
        break;
      case BR_OP_AND:
        out_b = (uint8_t)(wires[g->in_a] & wires[g->in_b]);
        break;
      case BR_OP_INV:
        out_b = (uint8_t)(1u - wires[g->in_a]);
        break;
      case BR_OP_EQW:
        out_b = wires[g->in_a];
        break;
      case BR_OP_EQ:
        out_b = (uint8_t)g->in_a;
        break;
    }
    wires[bd->hdr_B + i] = out_b;
  }
}

static void eval_row(const MpcCircuit *c, const MpcRow *row, EvalScratch *sc,
                     uint8_t *out_abort, U256 *out_val) {
  MpcField f = c->field;
  uint32_t n = c->n;
  U256 alpha = u256_zero();
  U256 one = u256_one();
  uint32_t mac_pos = 0u;
  uint32_t i;
  uint32_t p;

  for (p = 0u; p < n; p++)
    fe_add(f, &alpha, &alpha, &row->key[p].v);

  if (c->has_bristol)
    eval_bristol(&c->bristol, row->bits, sc->br_wires);

  for (i = 0u; i < c->gate_count; i++) {
    const MpcGate *g = &c->gates[i];
    GateVal *dst = &sc->vals[i];
    switch (g->op) {
      case MPC_OP_INPUT: {
        const MpcShare *sh = &row->shares[g->input_idx];
        for (p = 0u; p < n; p++) {
          dst->x[p] = sh->x[p].v;
          dst->m[p] = sh->m[p].v;
        }
        dst->bad = 0u;
        break;
      }
      case MPC_OP_ADD: {
        const GateVal *a = &sc->vals[g->args[0]];
        const GateVal *b = &sc->vals[g->args[1]];
        for (p = 0u; p < n; p++) {
          fe_add(f, &dst->x[p], &a->x[p], &b->x[p]);
          fe_add(f, &dst->m[p], &a->m[p], &b->m[p]);
        }
        dst->bad = (uint8_t)(a->bad | b->bad);
        break;
      }
      case MPC_OP_SUB: {
        const GateVal *a = &sc->vals[g->args[0]];
        const GateVal *b = &sc->vals[g->args[1]];
        for (p = 0u; p < n; p++) {
          fe_sub(f, &dst->x[p], &a->x[p], &b->x[p]);
          fe_sub(f, &dst->m[p], &a->m[p], &b->m[p]);
        }
        dst->bad = (uint8_t)(a->bad | b->bad);
        break;
      }
      case MPC_OP_SCALE: {
        const GateVal *a = &sc->vals[g->args[0]];
        for (p = 0u; p < n; p++) {
          fe_mul(f, &dst->x[p], &g->k.v, &a->x[p]);
          fe_mul(f, &dst->m[p], &g->k.v, &a->m[p]);
        }
        dst->bad = a->bad;
        break;
      }
      case MPC_OP_MUL: {
        const GateVal *sx = &sc->vals[g->args[0]];
        const GateVal *sy = &sc->vals[g->args[1]];
        const MpcShare *ta = &row->triples[g->triple_idx].sh[0];
        const MpcShare *tb = &row->triples[g->triple_idx].sh[1];
        const MpcShare *tc = &row->triples[g->triple_idx].sh[2];
        U256 d = u256_zero();
        U256 e = u256_zero();
        U256 md = u256_zero();
        U256 me = u256_zero();
        U256 de;
        U256 ad;
        U256 ae;
        U256 rd;
        U256 re;
        for (p = 0u; p < n; p++) {
          U256 t;
          fe_sub(f, &t, &sx->x[p], &ta->x[p].v);
          fe_add(f, &d, &d, &t);
          fe_sub(f, &t, &sy->x[p], &tb->x[p].v);
          fe_add(f, &e, &e, &t);
          fe_sub(f, &t, &sx->m[p], &ta->m[p].v);
          fe_add(f, &md, &md, &t);
          fe_sub(f, &t, &sy->m[p], &tb->m[p].v);
          fe_add(f, &me, &me, &t);
        }
        fe_mul(f, &de, &d, &e);
        for (p = 0u; p < n; p++) {
          U256 db;
          U256 ea;
          U256 dmb;
          U256 ema;
          U256 ade;
          U256 tmp;
          fe_mul(f, &db, &d, &tb->x[p].v);
          fe_mul(f, &ea, &e, &ta->x[p].v);
          fe_add(f, &tmp, &db, &ea);
          fe_add(f, &dst->x[p], &tc->x[p].v, &tmp);
          if (p == 0u)
            fe_add(f, &dst->x[p], &dst->x[p], &de);

          fe_mul(f, &dmb, &d, &tb->m[p].v);
          fe_mul(f, &ema, &e, &ta->m[p].v);
          fe_mul(f, &ade, &row->key[p].v, &de);
          fe_add(f, &tmp, &dmb, &ema);
          fe_add(f, &tmp, &tc->m[p].v, &tmp);
          fe_add(f, &dst->m[p], &tmp, &ade);
        }
        fe_mul(f, &ad, &alpha, &d);
        fe_sub(f, &rd, &md, &ad);
        fe_mul(f, &ae, &alpha, &e);
        fe_sub(f, &re, &me, &ae);
        sc->mac_buf[mac_pos++] = rd;
        sc->mac_buf[mac_pos++] = re;
        dst->bad = (uint8_t)(sx->bad | sy->bad |
                             (!u256_is_zero(&rd) ? 1u : 0u) |
                             (!u256_is_zero(&re) ? 1u : 0u));
        break;
      }
      case MPC_OP_CORRUPT: {
        const GateVal *a = &sc->vals[g->args[0]];
        *dst = *a;
        fe_add(f, &dst->m[0], &dst->m[0], &one);
        break;
      }
      case MPC_OP_SELECT: {
        uint32_t widx = c->bristol.hdr_W - c->bristol.hdr_O + g->wire_idx;
        uint8_t bit = sc->br_wires[widx];
        *dst = bit ? sc->vals[g->args[0]] : sc->vals[g->args[1]];
        break;
      }
    }
  }

  {
    const GateVal *ov = &sc->vals[c->output_idx];
    U256 v = u256_zero();
    U256 ms = u256_zero();
    U256 av;
    U256 r;
    for (p = 0u; p < n; p++) {
      fe_add(f, &v, &v, &ov->x[p]);
      fe_add(f, &ms, &ms, &ov->m[p]);
    }
    fe_mul(f, &av, &alpha, &v);
    fe_sub(f, &r, &ms, &av);
    sc->mac_buf[mac_pos++] = r;
    if (ov->bad != 0u || !u256_is_zero(&r)) {
      *out_abort = 1u;
      *out_val = u256_zero();
    } else {
      *out_abort = 0u;
      *out_val = v;
    }
  }
}

/* ---- Checks in order (section 3) ---- */

static int check_arg_ref(MpcErr *err, const char *cname, uint32_t gate_i,
                         int64_t raw, uint32_t *out) {
  if (raw < 0 || (uint64_t)raw >= (uint64_t)gate_i)
    return mpc_circ_fail(err, cname, "MPC_CHECK", "gate %u: arg ref %ld out of range",
                         (unsigned)gate_i, (long)raw);
  *out = (uint32_t)raw;
  return 1;
}

static int check_share_fes(MpcErr *err, const char *cname, MpcField f,
                           uint32_t n, uint32_t ridx, const char *what, const MpcShare *sh) {
  uint32_t p;
  for (p = 0u; p < n; p++) {
    if (!raw_fe_lt_p(f, &sh->x[p]))
      return mpc_circ_fail(err, cname, "MPC_CHECK", "witness[%u]: %s.x[%u] >= p",
                           (unsigned)ridx, what, (unsigned)p);
    if (!raw_fe_lt_p(f, &sh->m[p]))
      return mpc_circ_fail(err, cname, "MPC_CHECK", "witness[%u]: %s.m[%u] >= p",
                           (unsigned)ridx, what, (unsigned)p);
  }
  return 1;
}

static int is_bit_string(const char *s, size_t len, uint32_t want_len) {
  size_t i;
  if (len != (size_t)want_len)
    return 0;
  for (i = 0u; i < len; i++) {
    if (s[i] != '0' && s[i] != '1')
      return 0;
  }
  return 1;
}

static int check_circuit(MpcCircuit *c, EvalScratch *sc, MpcErr *err) {
  uint8_t used_share[MPC_SHARES_MAX];
  uint8_t used_triple[MPC_TRIPLES_MAX];
  uint32_t mul_count = 0u;
  uint32_t select_count = 0u;
  uint32_t i;
  uint32_t r;

  /* 1. Parties (MPC_PARTIES) */
  if (c->n < MPC_PARTIES_MIN || c->n > MPC_PARTIES_MAX)
    return mpc_circ_fail(err, c->name, "MPC_PARTIES", "party count %u not in %u..%u",
                         (unsigned)c->n, (unsigned)MPC_PARTIES_MIN, (unsigned)MPC_PARTIES_MAX);
  for (r = 0u; r < c->witness_count; r++) {
    const MpcRow *row = &c->witness[r];
    uint32_t j;
    if (row->key_len != c->n)
      return mpc_circ_fail(err, c->name, "MPC_PARTIES", "witness[%u]: key length %u != n (%u)",
                           (unsigned)r, (unsigned)row->key_len, (unsigned)c->n);
    for (j = 0u; j < row->share_count; j++) {
      if (row->shares[j].x_len != c->n || row->shares[j].m_len != c->n)
        return mpc_circ_fail(err, c->name, "MPC_PARTIES",
                             "witness[%u]: shares[%u] party length != n (%u)",
                             (unsigned)r, (unsigned)j, (unsigned)c->n);
    }
    for (j = 0u; j < row->triple_count; j++) {
      unsigned k;
      for (k = 0u; k < 3u; k++) {
        if (row->triples[j].sh[k].x_len != c->n || row->triples[j].sh[k].m_len != c->n)
          return mpc_circ_fail(err, c->name, "MPC_PARTIES",
                               "witness[%u]: triples[%u][%u] party length != n (%u)",
                               (unsigned)r, (unsigned)j, k, (unsigned)c->n);
      }
    }
  }

  /* 2. Structure (MPC_CHECK) */
  if (c->gate_count == 0u)
    return mpc_circ_fail(err, c->name, "MPC_CHECK", "circuit must have at least 1 gate");
  if (c->witness_count == 0u)
    return mpc_circ_fail(err, c->name, "MPC_CHECK", "circuit must have at least 1 witness row");

  memset(used_share, 0, sizeof used_share);
  memset(used_triple, 0, sizeof used_triple);
  for (i = 0u; i < c->gate_count; i++) {
    MpcGate *g = &c->gates[i];
    switch (g->op) {
      case MPC_OP_INPUT: {
        uint32_t idx;
        if (g->input_raw < 0 || (uint64_t)g->input_raw >= (uint64_t)c->shares)
          return mpc_circ_fail(err, c->name, "MPC_CHECK", "gate %u: input index out of range",
                               (unsigned)i);
        idx = (uint32_t)g->input_raw;
        if (used_share[idx])
          return mpc_circ_fail(err, c->name, "MPC_CHECK", "gate %u: duplicate input index %u",
                               (unsigned)i, (unsigned)idx);
        used_share[idx] = 1u;
        g->input_idx = idx;
        break;
      }
      case MPC_OP_ADD:
      case MPC_OP_SUB:
        if (!check_arg_ref(err, c->name, i, g->args_raw[0], &g->args[0]) ||
            !check_arg_ref(err, c->name, i, g->args_raw[1], &g->args[1]))
          return 0;
        break;
      case MPC_OP_SCALE:
        if (!raw_fe_lt_p(c->field, &g->k))
          return mpc_circ_fail(err, c->name, "MPC_CHECK", "gate %u: scale k >= p", (unsigned)i);
        if (!check_arg_ref(err, c->name, i, g->args_raw[0], &g->args[0]))
          return 0;
        break;
      case MPC_OP_MUL: {
        uint32_t tidx;
        if (g->triple_raw < 0 || (uint64_t)g->triple_raw >= (uint64_t)c->triples)
          return mpc_circ_fail(err, c->name, "MPC_CHECK", "gate %u: triple index out of range",
                               (unsigned)i);
        tidx = (uint32_t)g->triple_raw;
        if (used_triple[tidx])
          return mpc_circ_fail(err, c->name, "MPC_CHECK", "gate %u: triple %u already used",
                               (unsigned)i, (unsigned)tidx);
        used_triple[tidx] = 1u;
        g->triple_idx = tidx;
        if (!check_arg_ref(err, c->name, i, g->args_raw[0], &g->args[0]) ||
            !check_arg_ref(err, c->name, i, g->args_raw[1], &g->args[1]))
          return 0;
        mul_count++;
        break;
      }
      case MPC_OP_CORRUPT:
        if (!check_arg_ref(err, c->name, i, g->args_raw[0], &g->args[0]))
          return 0;
        break;
      case MPC_OP_SELECT:
        if (!check_arg_ref(err, c->name, i, g->args_raw[0], &g->args[0]) ||
            !check_arg_ref(err, c->name, i, g->args_raw[1], &g->args[1]))
          return 0;
        select_count++;
        break;
    }
  }
  c->mul_count = mul_count;

  if (c->output_raw < 0 || (uint64_t)c->output_raw >= (uint64_t)c->gate_count)
    return mpc_circ_fail(err, c->name, "MPC_CHECK", "output index %ld out of range",
                         (long)c->output_raw);
  c->output_idx = (uint32_t)c->output_raw;

  for (r = 0u; r < c->witness_count; r++) {
    const MpcRow *row = &c->witness[r];
    uint32_t j;
    uint32_t p;
    if (row->share_count != c->shares)
      return mpc_circ_fail(err, c->name, "MPC_CHECK", "witness[%u]: share count %u != %u",
                           (unsigned)r, (unsigned)row->share_count, (unsigned)c->shares);
    if (row->triple_count != c->triples)
      return mpc_circ_fail(err, c->name, "MPC_CHECK", "witness[%u]: triple count %u != %u",
                           (unsigned)r, (unsigned)row->triple_count, (unsigned)c->triples);
    if (!is_bit_string(row->bits, row->bits_len, c->bits))
      return mpc_circ_fail(err, c->name, "MPC_CHECK", "witness[%u]: bad bits string", (unsigned)r);
    if (row->mac_count != 2u * mul_count + 1u)
      return mpc_circ_fail(err, c->name, "MPC_CHECK", "witness[%u]: mac length %u != %u",
                           (unsigned)r, (unsigned)row->mac_count, (unsigned)(2u * mul_count + 1u));
    for (p = 0u; p < c->n; p++) {
      if (!raw_fe_lt_p(c->field, &row->key[p]))
        return mpc_circ_fail(err, c->name, "MPC_CHECK", "witness[%u]: key[%u] >= p",
                             (unsigned)r, (unsigned)p);
    }
    for (j = 0u; j < row->share_count; j++) {
      if (!check_share_fes(err, c->name, c->field, c->n, r, "share", &row->shares[j]))
        return 0;
    }
    for (j = 0u; j < row->triple_count; j++) {
      unsigned k;
      for (k = 0u; k < 3u; k++) {
        if (!check_share_fes(err, c->name, c->field, c->n, r, "triple", &row->triples[j].sh[k]))
          return 0;
      }
    }
    for (j = 0u; j < row->mac_count; j++) {
      if (!raw_fe_lt_p(c->field, &row->mac[j]))
        return mpc_circ_fail(err, c->name, "MPC_CHECK", "witness[%u]: mac[%u] >= p",
                             (unsigned)r, (unsigned)j);
    }
    if (row->out_ok && !raw_fe_lt_p(c->field, &row->out_val))
      return mpc_circ_fail(err, c->name, "MPC_CHECK", "witness[%u]: out.value >= p", (unsigned)r);
  }

  /* 3. Bristol (MPC_CHECK, message starts with "bristol") */
  if (c->bits == 0u) {
    if (c->has_bristol)
      return mpc_bristol_fail(err, c->name, "section not allowed when bits is 0");
    if (select_count > 0u)
      return mpc_bristol_fail(err, c->name, "select gate present without bristol section");
  } else {
    const BristolData *bd = &c->bristol;
    if (!c->has_bristol)
      return mpc_bristol_fail(err, c->name, "missing section when bits > 0");
    if (select_count == 0u)
      return mpc_bristol_fail(err, c->name, "section requires at least 1 select gate");
    if (bd->gate_count == 0u || bd->hdr_G != bd->gate_count)
      return mpc_bristol_fail(err, c->name, "header G (%u) != gate lines (%u)",
                              (unsigned)bd->hdr_G, (unsigned)bd->gate_count);
    if (bd->hdr_B != c->bits || !bd->hdr_in_widths_ok)
      return mpc_bristol_fail(err, c->name, "invalid input header (expected B = %u of width 1)",
                              (unsigned)c->bits);
    if (bd->hdr_O < 1u || bd->hdr_O > bd->hdr_G || !bd->hdr_out_widths_ok)
      return mpc_bristol_fail(err, c->name, "invalid output header (O = %u, G = %u)",
                              (unsigned)bd->hdr_O, (unsigned)bd->hdr_G);
    if (bd->hdr_W != bd->hdr_B + bd->hdr_G)
      return mpc_bristol_fail(err, c->name, "header W (%u) != B + G (%u)",
                              (unsigned)bd->hdr_W, (unsigned)(bd->hdr_B + bd->hdr_G));
    for (i = 0u; i < bd->gate_count; i++) {
      const BristolGate *bg = &bd->gates[i];
      uint32_t want_out = bd->hdr_B + i;
      if (bg->out_wire != want_out)
        return mpc_bristol_fail(err, c->name, "gate %u writes wire %u, expected %u",
                                (unsigned)i, (unsigned)bg->out_wire, (unsigned)want_out);
      switch (bg->op) {
        case BR_OP_XOR:
        case BR_OP_AND:
          if (bg->in_a >= want_out || bg->in_b >= want_out)
            return mpc_bristol_fail(err, c->name, "gate %u reads unwritten wire", (unsigned)i);
          break;
        case BR_OP_INV:
        case BR_OP_EQW:
          if (bg->in_a >= want_out)
            return mpc_bristol_fail(err, c->name, "gate %u reads unwritten wire %u",
                                    (unsigned)i, (unsigned)bg->in_a);
          break;
        case BR_OP_EQ:
          if (bg->in_a > 1u)
            return mpc_bristol_fail(err, c->name, "gate %u: EQ constant %u must be 0 or 1",
                                    (unsigned)i, (unsigned)bg->in_a);
          break;
      }
    }
    for (i = 0u; i < c->gate_count; i++) {
      MpcGate *g = &c->gates[i];
      if (g->op == MPC_OP_SELECT) {
        if (g->wire_raw < 0 || (uint64_t)g->wire_raw >= (uint64_t)bd->hdr_O)
          return mpc_bristol_fail(err, c->name, "gate %u: select wire %ld out of range 0..%u",
                                  (unsigned)i, (long)g->wire_raw, (unsigned)(bd->hdr_O - 1u));
        g->wire_idx = (uint32_t)g->wire_raw;
      }
    }
  }

  /* 4. Plain agreement (MPC_CHECK): mac first, then out */
  for (r = 0u; r < c->witness_count; r++) {
    const MpcRow *row = &c->witness[r];
    uint8_t got_abort = 0u;
    U256 got_val = u256_zero();
    uint32_t k;
    eval_row(c, row, sc, &got_abort, &got_val);
    for (k = 0u; k < row->mac_count; k++) {
      if (!u256_eq(&sc->mac_buf[k], &row->mac[k].v))
        return mpc_circ_fail(err, c->name, "MPC_CHECK",
                             "witness[%u]: mac[%u] disagrees with plain SPDZ eval",
                             (unsigned)r, (unsigned)k);
    }
    if (got_abort) {
      if (row->out_ok)
        return mpc_circ_fail(err, c->name, "MPC_CHECK",
                             "witness[%u]: expected abort, witness says ok", (unsigned)r);
    } else {
      if (!row->out_ok)
        return mpc_circ_fail(err, c->name, "MPC_CHECK",
                             "witness[%u]: expected ok, witness says abort", (unsigned)r);
      if (!u256_eq(&got_val, &row->out_val.v))
        return mpc_circ_fail(err, c->name, "MPC_CHECK",
                             "witness[%u]: out value disagrees with plain SPDZ eval", (unsigned)r);
    }
  }
  return 1;
}

/* ---- File loader & main ---- */

static char *read_file_all(const char *path, size_t *out_len, MpcErr *err) {
  FILE *f = fopen(path, "rb");
  char *buf = NULL;
  size_t len = 0u;
  size_t cap = 4096u;
  if (f == NULL) {
    mpc_fail(err, "MPC_JSON", "cannot open %s", path);
    return NULL;
  }
  buf = malloc(cap);
  if (buf == NULL) {
    fclose(f);
    mpc_fail(err, "MPC_JSON", "memory limit reached");
    return NULL;
  }
  for (;;) {
    size_t got;
    if (len == cap) {
      size_t ncap = cap * 2u;
      char *nb;
      if (ncap > MPC_FILE_MAX + 1u)
        ncap = MPC_FILE_MAX + 1u;
      if (ncap <= cap) {
        free(buf);
        fclose(f);
        mpc_fail(err, "MPC_JSON", "%s exceeds %lu bytes", path, (unsigned long)MPC_FILE_MAX);
        return NULL;
      }
      nb = realloc(buf, ncap);
      if (nb == NULL) {
        free(buf);
        fclose(f);
        mpc_fail(err, "MPC_JSON", "memory limit reached");
        return NULL;
      }
      buf = nb;
      cap = ncap;
    }
    got = fread(buf + len, 1u, cap - len, f);
    len += got;
    if (len > MPC_FILE_MAX) {
      free(buf);
      fclose(f);
      mpc_fail(err, "MPC_JSON", "%s exceeds %lu bytes", path, (unsigned long)MPC_FILE_MAX);
      return NULL;
    }
    if (got == 0u) {
      if (ferror(f)) {
        free(buf);
        fclose(f);
        mpc_fail(err, "MPC_JSON", "cannot read %s", path);
        return NULL;
      }
      break;
    }
  }
  fclose(f);
  *out_len = len;
  return buf;
}

static void scratch_free(EvalScratch *sc) {
  free(sc->vals);
  free(sc->mac_buf);
  free(sc->br_wires);
  sc->vals = NULL;
  sc->mac_buf = NULL;
  sc->br_wires = NULL;
}

int main(int argc, char **argv) {
  int eval_mode = 0;
  const char *path;
  const char *eval_name = NULL;
  const char *eval_row_str = NULL;
  MpcErr err;
  Arena arena;
  char *src;
  size_t len = 0u;
  JNode *root;
  MpcBundle bundle;
  EvalScratch sc;
  uint32_t i;
  uint64_t total_evals = 0u;

  if (argc == 2) {
    path = argv[1];
  } else if (argc == 5 && strcmp(argv[2], "--eval") == 0) {
    eval_mode = 1;
    path = argv[1];
    eval_name = argv[3];
    eval_row_str = argv[4];
  } else {
    fprintf(stderr, "mpctool: USAGE: mpctool FILE [--eval NAME ROW]\n");
    return 2;
  }

  memset(&err, 0, sizeof err);
  src = read_file_all(path, &len, &err);
  if (src == NULL) {
    fprintf(stderr, "mpctool: %s: %s\n", err.code, err.msg);
    return 1;
  }

  arena_init(&arena, MPC_MEM_LIMIT);
  root = json_parse(&arena, src, len, &err);
  free(src);
  if (root == NULL) {
    arena_release(&arena);
    fprintf(stderr, "mpctool: %s: %s\n", err.code, err.msg);
    return 1;
  }

  memset(&bundle, 0, sizeof bundle);
  if (!decode_bundle(&arena, root, &bundle, &err)) {
    arena_release(&arena);
    fprintf(stderr, "mpctool: %s: %s\n", err.code, err.msg);
    return 1;
  }

  memset(&sc, 0, sizeof sc);
  sc.vals = malloc((size_t)MPC_GATES_MAX * sizeof *sc.vals);
  sc.mac_buf = malloc((size_t)MPC_MAC_MAX * sizeof *sc.mac_buf);
  sc.br_wires = malloc((size_t)MPC_BRISTOL_WIRES_MAX * sizeof *sc.br_wires);
  if (sc.vals == NULL || sc.mac_buf == NULL || sc.br_wires == NULL) {
    scratch_free(&sc);
    arena_release(&arena);
    fprintf(stderr, "mpctool: MPC_JSON: memory limit reached\n");
    return 1;
  }

  for (i = 0u; i < bundle.circuit_count; i++) {
    if (!check_circuit(&bundle.circuits[i], &sc, &err)) {
      scratch_free(&sc);
      arena_release(&arena);
      fprintf(stderr, "mpctool: %s: %s\n", err.code, err.msg);
      return 1;
    }
    total_evals += (uint64_t)bundle.circuits[i].witness_count;
  }

  if (eval_mode) {
    const MpcCircuit *found = NULL;
    uint32_t row_idx = 0u;
    uint8_t got_abort = 0u;
    U256 got_val = u256_zero();
    for (i = 0u; i < bundle.circuit_count; i++) {
      if (strcmp(bundle.circuits[i].name, eval_name) == 0) {
        found = &bundle.circuits[i];
        break;
      }
    }
    if (found == NULL) {
      scratch_free(&sc);
      arena_release(&arena);
      fprintf(stderr, "mpctool: USAGE: unknown circuit '%s'\n", eval_name);
      return 2;
    }
    if (!parse_u32_dec(eval_row_str, strlen(eval_row_str), &row_idx) ||
        row_idx >= found->witness_count) {
      fprintf(stderr, "mpctool: USAGE: row index must be 0..%u\n",
              (unsigned)(found->witness_count - 1u));
      scratch_free(&sc);
      arena_release(&arena);
      return 2;
    }
    eval_row(found, &found->witness[row_idx], &sc, &got_abort, &got_val);
    if (got_abort) {
      printf("inl abort\n");
    } else {
      char hex[67];
      u256_to_hex(hex, &got_val);
      printf("inr %s\n", hex);
    }
    scratch_free(&sc);
    arena_release(&arena);
    return 0;
  }

  printf("ok: %lu circuits, %lu plain evals\n",
         (unsigned long)bundle.circuit_count, (unsigned long)total_evals);
  scratch_free(&sc);
  arena_release(&arena);
  return 0;
}

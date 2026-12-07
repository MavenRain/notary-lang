/* Plain evaluator and structural/noise checker for notary-fhe v1 JSON bundles
 * (S7 U3). Standalone C99 (libc only), TinyCC clean.
 *
 * Usage:
 *   fhetool FILE
 *   fhetool FILE --eval NAME BITS
 *
 * Exit 0:
 *   FILE mode: stdout `ok: G graphs, E plain evals`
 *   --eval mode: full validation first, then stdout `<out bits>` for NAME on BITS
 * Exit 1: stderr `fhetool: CODE: MSG` (codes: FHE_JSON, FHE_CHECK, FHE_NOISE)
 * Exit 2: stderr `fhetool: USAGE: MSG`
 */
#include <limits.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define FHE_FILE_MAX ((size_t)16u << 20)
#define FHE_MEM_LIMIT ((size_t)128u << 20)
#define FHE_DEPTH_LIMIT 64u
#define FHE_OBJECT_KEYS_MAX 16u

#define FHE_GRAPHS_MAX 1024u
#define FHE_INPUTS_MAX 16u
#define FHE_NODES_MAX 4096u
#define FHE_OUTPUTS_MAX 16u
#define FHE_WITNESS_MAX 64u
#define FHE_NAME_MAX 255u

/* ---- Error sink (first failure wins) ---- */

typedef struct {
  int set;
  const char *code;
  char msg[512];
} FheErr;

static int fhe_fail(FheErr *err, const char *code, const char *fmt, ...) {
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

static int fhe_graph_fail(FheErr *err, const char *gname, const char *code, const char *fmt, ...) {
  va_list ap;
  char body[220];
  if (err->set)
    return 0;
  err->set = 1;
  err->code = code;
  va_start(ap, fmt);
  vsnprintf(body, sizeof body, fmt, ap);
  va_end(ap);
  if (gname != NULL && gname[0] != '\0')
    snprintf(err->msg, sizeof err->msg, "graph %s: %s", gname, body);
  else
    snprintf(err->msg, sizeof err->msg, "%s", body);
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
  FheErr *err;
} JReader;

static void *jfail(JReader *r, const char *msg) {
  fhe_fail(r->err, "FHE_JSON", "byte %lu: %s", (unsigned long)r->pos, msg);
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
    if (count >= FHE_OBJECT_KEYS_MAX) {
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
  if (r->depth >= FHE_DEPTH_LIMIT)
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

static JNode *json_parse(Arena *arena, const char *src, size_t len, FheErr *err) {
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

/* ---- Decoded FHE bundle types ---- */

typedef enum {
  FHE_IN_BK,
  FHE_IN_CT
} FheInKind;

typedef enum {
  FHE_OP_INPUT,
  FHE_OP_CONST,
  FHE_OP_BK,
  FHE_OP_NOT,
  FHE_OP_AND,
  FHE_OP_OR,
  FHE_OP_XOR,
  FHE_OP_MUX,
  FHE_OP_BOOT
} FheOp;

typedef struct {
  FheOp op;
  int64_t input_raw;
  uint32_t input_idx;
  uint64_t key;
  uint8_t bit;
  int64_t bk_raw;
  uint32_t bk;
  int64_t args_raw[3];
  uint32_t args[3];
} FheNode;

typedef struct {
  const char *in;
  size_t in_len;
  const char *out;
  size_t out_len;
} FheRow;

typedef struct {
  const char *name;
  uint64_t key;
  FheInKind inputs[FHE_INPUTS_MAX];
  uint8_t ct_rank[FHE_INPUTS_MAX];
  uint32_t input_count;
  uint32_t ct_count;
  FheNode *nodes;
  uint32_t node_count;
  int64_t outputs_raw[FHE_OUTPUTS_MAX];
  uint32_t outputs[FHE_OUTPUTS_MAX];
  uint32_t output_count;
  FheRow *witness;
  uint32_t witness_count;
} FheGraph;

typedef struct {
  FheGraph *graphs;
  uint32_t graph_count;
} FheBundle;

static uint32_t fhe_op_argc(FheOp op) {
  switch (op) {
    case FHE_OP_INPUT:
    case FHE_OP_CONST:
    case FHE_OP_BK:
      return 0u;
    case FHE_OP_NOT:
    case FHE_OP_BOOT:
      return 1u;
    case FHE_OP_AND:
    case FHE_OP_OR:
    case FHE_OP_XOR:
      return 2u;
    case FHE_OP_MUX:
      return 3u;
  }
  return 0u;
}

static int fhe_op_is_gate(FheOp op) {
  switch (op) {
    case FHE_OP_AND:
    case FHE_OP_OR:
    case FHE_OP_XOR:
    case FHE_OP_MUX:
      return 1;
    case FHE_OP_INPUT:
    case FHE_OP_CONST:
    case FHE_OP_BK:
    case FHE_OP_NOT:
    case FHE_OP_BOOT:
      return 0;
  }
  return 0;
}

/* ---- Schema decoder (section 4 -> FHE_JSON) ---- */

static const char *const ROOT_KEYS[] = {"notary-fhe", "params", "graphs"};
static const char *const GRAPH_KEYS[] = {"name", "key", "inputs", "nodes", "outputs", "witness"};
static const char *const NODE_INPUT_KEYS[] = {"op", "input"};
static const char *const NODE_CONST_KEYS[] = {"op", "key", "bit"};
static const char *const NODE_BK_KEYS[] = {"op", "key"};
static const char *const NODE_NOT_KEYS[] = {"op", "args"};
static const char *const NODE_GATE_KEYS[] = {"op", "bk", "args"};
static const char *const ROW_KEYS[] = {"in", "out"};

static int want_keys(FheErr *err, const char *gname, const char *where,
                     const JNode *obj, const char *const *allowed, size_t nkeys) {
  size_t i;
  size_t j;
  if (obj == NULL || obj->kind != J_OBJ)
    return fhe_graph_fail(err, gname, "FHE_JSON", "%s: expected an object", where);
  for (i = 0u; i < obj->count; i++) {
    int found = 0;
    for (j = 0u; j < nkeys; j++) {
      if (strcmp(obj->keys[i], allowed[j]) == 0) {
        found = 1;
        break;
      }
    }
    if (!found)
      return fhe_graph_fail(err, gname, "FHE_JSON", "%s: unknown key '%s'", where, obj->keys[i]);
  }
  if (obj->count != nkeys)
    return fhe_graph_fail(err, gname, "FHE_JSON", "%s: missing required key", where);
  return 1;
}

static int parse_u64_key(const char *s, size_t len, uint64_t *out) {
  size_t i;
  uint64_t v = 0u;
  if (len == 0u || len > 20u)
    return 0;
  if (len > 1u && s[0] == '0')
    return 0;
  for (i = 0u; i < len; i++) {
    uint64_t d;
    if (s[i] < '0' || s[i] > '9')
      return 0;
    d = (uint64_t)(s[i] - '0');
    if (v > (UINT64_MAX - d) / 10u)
      return 0;
    v = v * 10u + d;
  }
  *out = v;
  return 1;
}

static int decode_args(FheErr *err, const char *gname, uint32_t idx,
                       const JNode *obj, uint32_t want_n, int64_t out[3]) {
  const JNode *a = jget(obj, "args");
  uint32_t i;
  if (a == NULL || a->kind != J_ARR || a->count != (size_t)want_n)
    return fhe_graph_fail(err, gname, "FHE_JSON", "node %u: args must be a list of %u integer(s)",
                          (unsigned)idx, (unsigned)want_n);
  for (i = 0u; i < want_n; i++) {
    if (a->items[i]->kind != J_INT)
      return fhe_graph_fail(err, gname, "FHE_JSON", "node %u: args[%u] must be an integer",
                            (unsigned)idx, (unsigned)i);
    out[i] = a->items[i]->num;
  }
  return 1;
}

static int decode_node(FheErr *err, const char *gname, uint32_t idx,
                       const JNode *obj, FheNode *out) {
  const JNode *op_n;
  const char *op;
  if (obj == NULL || obj->kind != J_OBJ)
    return fhe_graph_fail(err, gname, "FHE_JSON", "node %u: expected an object", (unsigned)idx);
  op_n = jget(obj, "op");
  if (op_n == NULL || op_n->kind != J_STR)
    return fhe_graph_fail(err, gname, "FHE_JSON", "node %u: missing or non-string op", (unsigned)idx);
  op = op_n->str;

  if (strcmp(op, "input") == 0) {
    const JNode *in_n;
    if (!want_keys(err, gname, "input node", obj, NODE_INPUT_KEYS, 2u))
      return 0;
    in_n = jget(obj, "input");
    if (in_n == NULL || in_n->kind != J_INT)
      return fhe_graph_fail(err, gname, "FHE_JSON", "node %u: input must be an integer", (unsigned)idx);
    out->op = FHE_OP_INPUT;
    out->input_raw = in_n->num;
    return 1;
  }
  if (strcmp(op, "const") == 0) {
    const JNode *k_n;
    const JNode *b_n;
    if (!want_keys(err, gname, "const node", obj, NODE_CONST_KEYS, 3u))
      return 0;
    k_n = jget(obj, "key");
    if (k_n == NULL || k_n->kind != J_STR || !parse_u64_key(k_n->str, k_n->str_len, &out->key))
      return fhe_graph_fail(err, gname, "FHE_JSON", "node %u: invalid u64 key string", (unsigned)idx);
    b_n = jget(obj, "bit");
    if (b_n == NULL || b_n->kind != J_INT || (b_n->num != 0 && b_n->num != 1))
      return fhe_graph_fail(err, gname, "FHE_JSON", "node %u: bit must be 0 or 1", (unsigned)idx);
    out->op = FHE_OP_CONST;
    out->bit = (uint8_t)b_n->num;
    return 1;
  }
  if (strcmp(op, "bk") == 0) {
    const JNode *k_n;
    if (!want_keys(err, gname, "bk node", obj, NODE_BK_KEYS, 2u))
      return 0;
    k_n = jget(obj, "key");
    if (k_n == NULL || k_n->kind != J_STR || !parse_u64_key(k_n->str, k_n->str_len, &out->key))
      return fhe_graph_fail(err, gname, "FHE_JSON", "node %u: invalid u64 key string", (unsigned)idx);
    out->op = FHE_OP_BK;
    return 1;
  }
  if (strcmp(op, "not") == 0) {
    if (!want_keys(err, gname, "not node", obj, NODE_NOT_KEYS, 2u))
      return 0;
    out->op = FHE_OP_NOT;
    return decode_args(err, gname, idx, obj, 1u, out->args_raw);
  }
  if (strcmp(op, "and") == 0 || strcmp(op, "or") == 0 || strcmp(op, "xor") == 0 ||
      strcmp(op, "mux") == 0 || strcmp(op, "boot") == 0) {
    const JNode *bk_n;
    uint32_t argc;
    if (!want_keys(err, gname, "gate/boot node", obj, NODE_GATE_KEYS, 3u))
      return 0;
    bk_n = jget(obj, "bk");
    if (bk_n == NULL || bk_n->kind != J_INT)
      return fhe_graph_fail(err, gname, "FHE_JSON", "node %u: bk must be an integer", (unsigned)idx);
    out->bk_raw = bk_n->num;
    if (strcmp(op, "and") == 0)
      out->op = FHE_OP_AND;
    else if (strcmp(op, "or") == 0)
      out->op = FHE_OP_OR;
    else if (strcmp(op, "xor") == 0)
      out->op = FHE_OP_XOR;
    else if (strcmp(op, "mux") == 0)
      out->op = FHE_OP_MUX;
    else
      out->op = FHE_OP_BOOT;
    argc = fhe_op_argc(out->op);
    return decode_args(err, gname, idx, obj, argc, out->args_raw);
  }
  return fhe_graph_fail(err, gname, "FHE_JSON", "node %u: unknown op '%s'", (unsigned)idx, op);
}

static int decode_graph(Arena *arena, const JNode *obj, FheGraph *g, FheErr *err) {
  const JNode *name_n;
  const JNode *key_n;
  const JNode *inputs_n;
  const JNode *nodes_n;
  const JNode *outputs_n;
  const JNode *witness_n;
  uint32_t i;

  if (!want_keys(err, NULL, "graph", obj, GRAPH_KEYS, 6u))
    return 0;
  name_n = jget(obj, "name");
  if (name_n == NULL || name_n->kind != J_STR ||
      name_n->str_len < 1u || name_n->str_len > FHE_NAME_MAX)
    return fhe_fail(err, "FHE_JSON", "graph name must be 1..%u bytes", (unsigned)FHE_NAME_MAX);
  g->name = name_n->str;

  key_n = jget(obj, "key");
  if (key_n == NULL || key_n->kind != J_STR || !parse_u64_key(key_n->str, key_n->str_len, &g->key))
    return fhe_graph_fail(err, g->name, "FHE_JSON", "invalid u64 key string");

  inputs_n = jget(obj, "inputs");
  if (inputs_n == NULL || inputs_n->kind != J_ARR || inputs_n->count > FHE_INPUTS_MAX)
    return fhe_graph_fail(err, g->name, "FHE_JSON", "inputs must be a list of 0..%u entries",
                          (unsigned)FHE_INPUTS_MAX);
  g->input_count = (uint32_t)inputs_n->count;
  g->ct_count = 0u;
  for (i = 0u; i < g->input_count; i++) {
    const JNode *it = inputs_n->items[i];
    if (it->kind != J_STR)
      return fhe_graph_fail(err, g->name, "FHE_JSON", "inputs[%u]: expected 'bk' or 'ct'", (unsigned)i);
    if (strcmp(it->str, "bk") == 0) {
      g->inputs[i] = FHE_IN_BK;
      g->ct_rank[i] = 0u;
    } else if (strcmp(it->str, "ct") == 0) {
      g->inputs[i] = FHE_IN_CT;
      g->ct_rank[i] = (uint8_t)g->ct_count;
      g->ct_count++;
    } else {
      return fhe_graph_fail(err, g->name, "FHE_JSON", "inputs[%u]: expected 'bk' or 'ct'", (unsigned)i);
    }
  }

  nodes_n = jget(obj, "nodes");
  if (nodes_n == NULL || nodes_n->kind != J_ARR ||
      nodes_n->count < 1u || nodes_n->count > FHE_NODES_MAX)
    return fhe_graph_fail(err, g->name, "FHE_JSON", "nodes must be a list of 1..%u entries",
                          (unsigned)FHE_NODES_MAX);
  g->node_count = (uint32_t)nodes_n->count;
  g->nodes = arena_alloc(arena, (size_t)g->node_count * sizeof *g->nodes);
  if (g->nodes == NULL)
    return fhe_fail(err, "FHE_JSON", "memory limit reached");
  for (i = 0u; i < g->node_count; i++) {
    if (!decode_node(err, g->name, i, nodes_n->items[i], &g->nodes[i]))
      return 0;
  }

  outputs_n = jget(obj, "outputs");
  if (outputs_n == NULL || outputs_n->kind != J_ARR ||
      outputs_n->count < 1u || outputs_n->count > FHE_OUTPUTS_MAX)
    return fhe_graph_fail(err, g->name, "FHE_JSON", "outputs must be a list of 1..%u entries",
                          (unsigned)FHE_OUTPUTS_MAX);
  g->output_count = (uint32_t)outputs_n->count;
  for (i = 0u; i < g->output_count; i++) {
    if (outputs_n->items[i]->kind != J_INT)
      return fhe_graph_fail(err, g->name, "FHE_JSON", "outputs[%u]: expected an integer", (unsigned)i);
    g->outputs_raw[i] = outputs_n->items[i]->num;
  }

  witness_n = jget(obj, "witness");
  if (witness_n == NULL || witness_n->kind != J_ARR ||
      witness_n->count < 1u || witness_n->count > FHE_WITNESS_MAX)
    return fhe_graph_fail(err, g->name, "FHE_JSON", "witness must be a list of 1..%u entries",
                          (unsigned)FHE_WITNESS_MAX);
  g->witness_count = (uint32_t)witness_n->count;
  g->witness = arena_alloc(arena, (size_t)g->witness_count * sizeof *g->witness);
  if (g->witness == NULL)
    return fhe_fail(err, "FHE_JSON", "memory limit reached");
  for (i = 0u; i < g->witness_count; i++) {
    const JNode *row = witness_n->items[i];
    const JNode *in_n;
    const JNode *out_n;
    if (!want_keys(err, g->name, "witness row", row, ROW_KEYS, 2u))
      return 0;
    in_n = jget(row, "in");
    out_n = jget(row, "out");
    if (in_n == NULL || in_n->kind != J_STR || out_n == NULL || out_n->kind != J_STR)
      return fhe_graph_fail(err, g->name, "FHE_JSON", "witness[%u]: in and out must be strings",
                            (unsigned)i);
    g->witness[i].in = in_n->str;
    g->witness[i].in_len = in_n->str_len;
    g->witness[i].out = out_n->str;
    g->witness[i].out_len = out_n->str_len;
  }
  return 1;
}

static int decode_bundle(Arena *arena, const JNode *root, FheBundle *b, FheErr *err) {
  const JNode *ver_n;
  const JNode *params_n;
  const JNode *graphs_n;
  uint32_t i;

  if (!want_keys(err, NULL, "bundle", root, ROOT_KEYS, 3u))
    return 0;
  ver_n = jget(root, "notary-fhe");
  if (ver_n == NULL || ver_n->kind != J_INT || ver_n->num != 1)
    return fhe_fail(err, "FHE_JSON", "notary-fhe: expected version 1");
  params_n = jget(root, "params");
  if (params_n == NULL || params_n->kind != J_STR || strcmp(params_n->str, "tfhe-128-bin-v1") != 0)
    return fhe_fail(err, "FHE_JSON", "params: expected 'tfhe-128-bin-v1'");
  graphs_n = jget(root, "graphs");
  if (graphs_n == NULL || graphs_n->kind != J_ARR ||
      graphs_n->count < 1u || graphs_n->count > FHE_GRAPHS_MAX)
    return fhe_fail(err, "FHE_JSON", "graphs: expected a list of 1..%u entries",
                    (unsigned)FHE_GRAPHS_MAX);

  b->graph_count = (uint32_t)graphs_n->count;
  b->graphs = arena_alloc(arena, (size_t)b->graph_count * sizeof *b->graphs);
  if (b->graphs == NULL)
    return fhe_fail(err, "FHE_JSON", "memory limit reached");
  for (i = 0u; i < b->graph_count; i++) {
    if (!decode_graph(arena, graphs_n->items[i], &b->graphs[i], err))
      return 0;
  }
  return 1;
}

/* ---- Plain semantics (section 2) ---- */

typedef struct {
  uint64_t key;
  uint8_t bit;
} FheVal;

static uint8_t fhe_view(uint64_t k, FheVal v) {
  return v.key == k ? v.bit : (uint8_t)((k ^ v.key) & 1u);
}

static void eval_graph(const FheGraph *g, FheVal *vals, const char *in_bits,
                       char out_bits[FHE_OUTPUTS_MAX + 1u]) {
  uint32_t i;
  uint32_t j;
  for (i = 0u; i < g->node_count; i++) {
    const FheNode *n = &g->nodes[i];
    switch (n->op) {
      case FHE_OP_INPUT:
        vals[i].key = g->key;
        switch (g->inputs[n->input_idx]) {
          case FHE_IN_CT:
            vals[i].bit = (uint8_t)(in_bits[g->ct_rank[n->input_idx]] - '0');
            break;
          case FHE_IN_BK:
            vals[i].bit = 0u;
            break;
        }
        break;
      case FHE_OP_CONST:
        vals[i].key = n->key;
        vals[i].bit = n->bit;
        break;
      case FHE_OP_BK:
        vals[i].key = n->key;
        vals[i].bit = 0u;
        break;
      case FHE_OP_NOT:
        vals[i].key = vals[n->args[0]].key;
        vals[i].bit = (uint8_t)(1u - vals[n->args[0]].bit);
        break;
      case FHE_OP_AND: {
        uint64_t k = vals[n->bk].key;
        vals[i].key = k;
        vals[i].bit = (uint8_t)(fhe_view(k, vals[n->args[0]]) & fhe_view(k, vals[n->args[1]]));
        break;
      }
      case FHE_OP_OR: {
        uint64_t k = vals[n->bk].key;
        vals[i].key = k;
        vals[i].bit = (uint8_t)(fhe_view(k, vals[n->args[0]]) | fhe_view(k, vals[n->args[1]]));
        break;
      }
      case FHE_OP_XOR: {
        uint64_t k = vals[n->bk].key;
        vals[i].key = k;
        vals[i].bit = (uint8_t)(fhe_view(k, vals[n->args[0]]) ^ fhe_view(k, vals[n->args[1]]));
        break;
      }
      case FHE_OP_MUX: {
        uint64_t k = vals[n->bk].key;
        vals[i].key = k;
        vals[i].bit = fhe_view(k, vals[n->args[0]])
                          ? fhe_view(k, vals[n->args[1]])
                          : fhe_view(k, vals[n->args[2]]);
        break;
      }
      case FHE_OP_BOOT: {
        uint64_t k = vals[n->bk].key;
        vals[i].key = k;
        vals[i].bit = fhe_view(k, vals[n->args[0]]);
        break;
      }
    }
  }
  for (j = 0u; j < g->output_count; j++)
    out_bits[j] = (char)('0' + fhe_view(g->key, vals[g->outputs[j]]));
  out_bits[g->output_count] = '\0';
}

/* ---- Checks in order (section 3) ---- */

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

static int check_ct_ref(FheErr *err, const char *gname, uint32_t node_i,
                        int64_t raw, const uint8_t *is_ct, uint32_t *out) {
  if (raw < 0 || (uint64_t)raw >= (uint64_t)node_i)
    return fhe_graph_fail(err, gname, "FHE_CHECK", "node %u: ct ref %ld out of range",
                          (unsigned)node_i, (long)raw);
  if (!is_ct[(uint32_t)raw])
    return fhe_graph_fail(err, gname, "FHE_CHECK", "node %u: arg ref %u is not a ct node",
                          (unsigned)node_i, (unsigned)raw);
  *out = (uint32_t)raw;
  return 1;
}

static int check_bk_ref(FheErr *err, const char *gname, uint32_t node_i,
                        int64_t raw, const uint8_t *is_ct, uint32_t *out) {
  if (raw < 0 || (uint64_t)raw >= (uint64_t)node_i)
    return fhe_graph_fail(err, gname, "FHE_CHECK", "node %u: bk ref %ld out of range",
                          (unsigned)node_i, (long)raw);
  if (is_ct[(uint32_t)raw])
    return fhe_graph_fail(err, gname, "FHE_CHECK", "node %u: bk ref %u is not a bk node",
                          (unsigned)node_i, (unsigned)raw);
  *out = (uint32_t)raw;
  return 1;
}

static int check_graph(FheGraph *g, FheVal *vals, FheErr *err) {
  uint8_t used_in[FHE_INPUTS_MAX];
  uint8_t is_ct[FHE_NODES_MAX];
  uint8_t depth[FHE_NODES_MAX];
  uint32_t i;
  uint32_t j;
  uint32_t r;

  /* 1. Structure (FHE_CHECK) */
  memset(used_in, 0, sizeof used_in);
  for (i = 0u; i < g->node_count; i++) {
    FheNode *n = &g->nodes[i];
    switch (n->op) {
      case FHE_OP_INPUT: {
        uint32_t idx;
        if (n->input_raw < 0 || (uint64_t)n->input_raw >= (uint64_t)g->input_count)
          return fhe_graph_fail(err, g->name, "FHE_CHECK", "node %u: input index out of range",
                                (unsigned)i);
        idx = (uint32_t)n->input_raw;
        if (used_in[idx])
          return fhe_graph_fail(err, g->name, "FHE_CHECK", "node %u: duplicate input index %u",
                                (unsigned)i, (unsigned)idx);
        used_in[idx] = 1u;
        n->input_idx = idx;
        switch (g->inputs[idx]) {
          case FHE_IN_CT:
            is_ct[i] = 1u;
            break;
          case FHE_IN_BK:
            is_ct[i] = 0u;
            break;
        }
        break;
      }
      case FHE_OP_CONST:
        is_ct[i] = 1u;
        break;
      case FHE_OP_BK:
        is_ct[i] = 0u;
        break;
      case FHE_OP_NOT:
        if (!check_ct_ref(err, g->name, i, n->args_raw[0], is_ct, &n->args[0]))
          return 0;
        is_ct[i] = 1u;
        break;
      case FHE_OP_AND:
      case FHE_OP_OR:
      case FHE_OP_XOR:
        if (!check_bk_ref(err, g->name, i, n->bk_raw, is_ct, &n->bk))
          return 0;
        if (!check_ct_ref(err, g->name, i, n->args_raw[0], is_ct, &n->args[0]) ||
            !check_ct_ref(err, g->name, i, n->args_raw[1], is_ct, &n->args[1]))
          return 0;
        is_ct[i] = 1u;
        break;
      case FHE_OP_MUX:
        if (!check_bk_ref(err, g->name, i, n->bk_raw, is_ct, &n->bk))
          return 0;
        if (!check_ct_ref(err, g->name, i, n->args_raw[0], is_ct, &n->args[0]) ||
            !check_ct_ref(err, g->name, i, n->args_raw[1], is_ct, &n->args[1]) ||
            !check_ct_ref(err, g->name, i, n->args_raw[2], is_ct, &n->args[2]))
          return 0;
        is_ct[i] = 1u;
        break;
      case FHE_OP_BOOT:
        if (!check_bk_ref(err, g->name, i, n->bk_raw, is_ct, &n->bk))
          return 0;
        if (!check_ct_ref(err, g->name, i, n->args_raw[0], is_ct, &n->args[0]))
          return 0;
        is_ct[i] = 1u;
        break;
    }
  }

  for (j = 0u; j < g->output_count; j++) {
    int64_t raw = g->outputs_raw[j];
    if (raw < 0 || (uint64_t)raw >= (uint64_t)g->node_count)
      return fhe_graph_fail(err, g->name, "FHE_CHECK", "output %u: node index out of range",
                            (unsigned)j);
    if (!is_ct[(uint32_t)raw])
      return fhe_graph_fail(err, g->name, "FHE_CHECK", "output %u: node %u is not a ct node",
                            (unsigned)j, (unsigned)raw);
    g->outputs[j] = (uint32_t)raw;
  }

  for (r = 0u; r < g->witness_count; r++) {
    if (!is_bit_string(g->witness[r].in, g->witness[r].in_len, g->ct_count))
      return fhe_graph_fail(err, g->name, "FHE_CHECK", "witness[%u]: bad in bit string", (unsigned)r);
    if (!is_bit_string(g->witness[r].out, g->witness[r].out_len, g->output_count))
      return fhe_graph_fail(err, g->name, "FHE_CHECK", "witness[%u]: bad out bit string", (unsigned)r);
  }

  /* 2. Noise, E-5 (FHE_NOISE): pass (a) then pass (b) */
  for (i = 0u; i < g->node_count; i++) {
    const FheNode *n = &g->nodes[i];
    switch (n->op) {
      case FHE_OP_INPUT:
      case FHE_OP_CONST:
      case FHE_OP_BK:
      case FHE_OP_BOOT:
        depth[i] = 0u;
        break;
      case FHE_OP_NOT:
        depth[i] = depth[n->args[0]];
        break;
      case FHE_OP_AND:
      case FHE_OP_OR:
      case FHE_OP_XOR: {
        uint8_t md = depth[n->args[0]];
        if (depth[n->args[1]] > md)
          md = depth[n->args[1]];
        if (md >= 1u)
          return fhe_graph_fail(err, g->name, "FHE_NOISE", "noise depth 2 at node %u", (unsigned)i);
        depth[i] = 1u;
        break;
      }
      case FHE_OP_MUX: {
        uint8_t md = depth[n->args[0]];
        if (depth[n->args[1]] > md)
          md = depth[n->args[1]];
        if (depth[n->args[2]] > md)
          md = depth[n->args[2]];
        if (md >= 1u)
          return fhe_graph_fail(err, g->name, "FHE_NOISE", "noise depth 2 at node %u", (unsigned)i);
        depth[i] = 1u;
        break;
      }
    }
  }

  for (i = 0u; i < g->node_count; i++) {
    const FheNode *n = &g->nodes[i];
    uint32_t a;
    uint32_t argc;
    if (n->op == FHE_OP_BOOT)
      continue;
    argc = fhe_op_argc(n->op);
    for (a = 0u; a < argc; a++) {
      if (fhe_op_is_gate(g->nodes[n->args[a]].op))
        return fhe_graph_fail(err, g->name, "FHE_NOISE", "gate node %u has no boot",
                              (unsigned)n->args[a]);
    }
  }
  for (j = 0u; j < g->output_count; j++) {
    if (fhe_op_is_gate(g->nodes[g->outputs[j]].op))
      return fhe_graph_fail(err, g->name, "FHE_NOISE", "gate node %u has no boot",
                            (unsigned)g->outputs[j]);
  }

  /* 3. Plain agreement (FHE_CHECK) */
  for (r = 0u; r < g->witness_count; r++) {
    char got[FHE_OUTPUTS_MAX + 1u];
    eval_graph(g, vals, g->witness[r].in, got);
    if (memcmp(got, g->witness[r].out, (size_t)g->output_count) != 0)
      return fhe_graph_fail(err, g->name, "FHE_CHECK", "witness[%u]: expected '%s', got '%s'",
                            (unsigned)r, g->witness[r].out, got);
  }
  return 1;
}

/* ---- File loader & main ---- */

static char *read_file_all(const char *path, size_t *out_len, FheErr *err) {
  FILE *f = fopen(path, "rb");
  char *buf = NULL;
  size_t len = 0u;
  size_t cap = 4096u;
  if (f == NULL) {
    fhe_fail(err, "FHE_JSON", "cannot open %s", path);
    return NULL;
  }
  buf = malloc(cap);
  if (buf == NULL) {
    fclose(f);
    fhe_fail(err, "FHE_JSON", "memory limit reached");
    return NULL;
  }
  for (;;) {
    size_t got;
    if (len == cap) {
      size_t ncap = cap * 2u;
      char *nb;
      if (ncap > FHE_FILE_MAX + 1u)
        ncap = FHE_FILE_MAX + 1u;
      if (ncap <= cap) {
        free(buf);
        fclose(f);
        fhe_fail(err, "FHE_JSON", "%s exceeds %lu bytes", path, (unsigned long)FHE_FILE_MAX);
        return NULL;
      }
      nb = realloc(buf, ncap);
      if (nb == NULL) {
        free(buf);
        fclose(f);
        fhe_fail(err, "FHE_JSON", "memory limit reached");
        return NULL;
      }
      buf = nb;
      cap = ncap;
    }
    got = fread(buf + len, 1u, cap - len, f);
    len += got;
    if (len > FHE_FILE_MAX) {
      free(buf);
      fclose(f);
      fhe_fail(err, "FHE_JSON", "%s exceeds %lu bytes", path, (unsigned long)FHE_FILE_MAX);
      return NULL;
    }
    if (got == 0u) {
      if (ferror(f)) {
        free(buf);
        fclose(f);
        fhe_fail(err, "FHE_JSON", "cannot read %s", path);
        return NULL;
      }
      break;
    }
  }
  fclose(f);
  *out_len = len;
  return buf;
}

int main(int argc, char **argv) {
  int eval_mode = 0;
  const char *path;
  const char *eval_name = NULL;
  const char *eval_bits = NULL;
  FheErr err;
  Arena arena;
  char *src;
  size_t len = 0u;
  JNode *root;
  FheBundle bundle;
  FheVal *vals;
  uint32_t i;
  uint64_t total_evals = 0u;

  if (argc == 2) {
    path = argv[1];
  } else if (argc == 5 && strcmp(argv[2], "--eval") == 0) {
    eval_mode = 1;
    path = argv[1];
    eval_name = argv[3];
    eval_bits = argv[4];
  } else {
    fprintf(stderr, "fhetool: USAGE: fhetool FILE [--eval NAME BITS]\n");
    return 2;
  }

  memset(&err, 0, sizeof err);
  src = read_file_all(path, &len, &err);
  if (src == NULL) {
    fprintf(stderr, "fhetool: %s: %s\n", err.code, err.msg);
    return 1;
  }

  arena_init(&arena, FHE_MEM_LIMIT);
  root = json_parse(&arena, src, len, &err);
  free(src);
  if (root == NULL) {
    arena_release(&arena);
    fprintf(stderr, "fhetool: %s: %s\n", err.code, err.msg);
    return 1;
  }

  memset(&bundle, 0, sizeof bundle);
  if (!decode_bundle(&arena, root, &bundle, &err)) {
    arena_release(&arena);
    fprintf(stderr, "fhetool: %s: %s\n", err.code, err.msg);
    return 1;
  }

  vals = malloc((size_t)FHE_NODES_MAX * sizeof *vals);
  if (vals == NULL) {
    arena_release(&arena);
    fprintf(stderr, "fhetool: FHE_JSON: memory limit reached\n");
    return 1;
  }

  for (i = 0u; i < bundle.graph_count; i++) {
    if (!check_graph(&bundle.graphs[i], vals, &err)) {
      free(vals);
      arena_release(&arena);
      fprintf(stderr, "fhetool: %s: %s\n", err.code, err.msg);
      return 1;
    }
    total_evals += (uint64_t)bundle.graphs[i].witness_count;
  }

  if (eval_mode) {
    const FheGraph *found = NULL;
    char out_bits[FHE_OUTPUTS_MAX + 1u];
    for (i = 0u; i < bundle.graph_count; i++) {
      if (strcmp(bundle.graphs[i].name, eval_name) == 0) {
        found = &bundle.graphs[i];
        break;
      }
    }
    if (found == NULL) {
      free(vals);
      arena_release(&arena);
      fprintf(stderr, "fhetool: USAGE: unknown graph '%s'\n", eval_name);
      return 2;
    }
    if (!is_bit_string(eval_bits, strlen(eval_bits), found->ct_count)) {
      free(vals);
      arena_release(&arena);
      fprintf(stderr, "fhetool: USAGE: expected %u bit(s) of '0' or '1'\n",
              (unsigned)found->ct_count);
      return 2;
    }
    eval_graph(found, vals, eval_bits, out_bits);
    printf("%s\n", out_bits);
    free(vals);
    arena_release(&arena);
    return 0;
  }

  printf("ok: %lu graphs, %lu plain evals\n",
         (unsigned long)bundle.graph_count, (unsigned long)total_evals);
  free(vals);
  arena_release(&arena);
  return 0;
}

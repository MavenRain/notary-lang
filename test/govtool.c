/* Independent verifier for notary-gov v1 bundles emitted by
 * `langc build --gov` (S9 U4). Links only libc, src/base/sha256.c,
 * src/db/fr.c, src/base/field.c, and src/front/base.c (independent of langc,
 * src/gov/{model,ga,proof}.c, src/front/gov.c, src/cir.c, and src/plonkish.c).
 *
 * Usage:
 *   govtool [--check-layout] --model PATH --scorer PATH BUNDLE
 *
 * Exit 0: stdout `ok: N bundles, N proofs`
 * Exit 1: stderr `govtool: CODE: MSG`
 *   (codes: GOV_MODEL_SIZE, GOV_MODEL_FMT, GOV_LIMIT, GOV_MEM,
 *           GOV_SCORER, GOV_AMEND, GOV_PROOF)
 * Exit 2: stderr `govtool: USAGE: MSG`
 *
 * C99 and TinyCC safe: pure integer arithmetic, no float/libm, no 128-bit
 * integers, exhaustive enum switches, total ops. */
#include <limits.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "base/field.h"
#include "base/sha256.h"
#include "front/base.h"

/* ---- Static governance limits (E-8 / E-9 / NMOD v1 / SCORER v1 / PLONKish) ---- */

#define GT_MODEL_BYTES_MAX 3000000000ULL
#define GT_MODEL_LOAD_MAX ((size_t)256u << 20)
#define GT_BUNDLE_FILE_MAX ((size_t)64u << 20)
#define GT_ARENA_LIMIT ((size_t)256u << 20)
#define GT_LOOKUP_MEM_MAX ((size_t)256u << 20)

#define GT_NMOD_HEADER_BYTES 44u
#define GT_NMOD_VERSION 1u
#define GT_NMOD_DIM_MAX 4096u
#define GT_NMOD_HIDDEN_MAX 16384u
#define GT_NMOD_LAYERS_MAX 64u
#define GT_NMOD_HEADS_MAX 64u
#define GT_NMOD_VOCAB_SIZE 256u
#define GT_NMOD_SEQ_MIN 2u
#define GT_NMOD_SEQ_MAX 4353u
#define GT_NMOD_SHIFT_MAX 31u
#define GT_NMOD_LAYER_DIM_CAP 57344u
#define GT_NMOD_SCALE_MIN 1
#define GT_NMOD_SCALE_MAX 65536

#define GT_SCORER_HEADER_BYTES 16u
#define GT_SCORER_VERSION 1u
#define GT_DIN_MAX 64u
#define GT_H_MAX 64u
#define GT_SCORER_MAX_BYTES (16u + 64u * 64u + 3u * 64u + 2u)

#define GT_MAX_TOKENS 256u
#define GT_POP_MAX 32u
#define GT_GENS_MAX 64u
#define GT_NAME_MAX 255u
#define GT_SRC_MAX 4096u

#define GT_PEAK_MEM_MAX 4000000000ULL
#define GT_INFER_FIXED_BYTES 1048576ULL
#define GT_SCORER_SCRATCH_BYTES 1048576ULL
#define GT_CTX_BASE 4097ULL
#define GT_GENOME_SLOT_BYTES 16384ULL
#define GT_INFER_TOKEN_BYTES (4ULL * 57344ULL)

#define GT_FLOOR_MAX 17179869184LL
#define GT_PROOF_ADVICE 3u
#define GT_PROOF_FIXED 13u
#define GT_PROOF_INSTANCE 1u
#define GT_PROOF_K_MIN 13u
#define GT_PROOF_K_MAX 16u
#define GT_PROOF_TABLE_ROWS 4096u
#define GT_PROOF_BLINDING 6u
#define GT_PROOF_ROWS_MAX ((1u << GT_PROOF_K_MAX) - GT_PROOF_BLINDING)
#define GT_COL_Q_W 10u
#define GT_COL_Q_C 11u

#define GT_JSON_DEPTH_MAX 200u
#define GT_JSON_KEYS_MAX 64u
#define GT_EXPR_DEPTH_MAX 200u
#define GT_COLS_MAX 64u

/* ---- Error sink ---- */

typedef struct {
  int set;
  int exit_code;
  const char *code;
  char msg[512];
} GtErr;

static int gt_fail(GtErr *err, const char *code, const char *fmt, ...) {
  va_list ap;
  if (err->set)
    return 0;
  err->set = 1;
  err->exit_code = 1;
  err->code = code;
  va_start(ap, fmt);
  vsnprintf(err->msg, sizeof err->msg, fmt, ap);
  va_end(ap);
  return 0;
}

static int gt_usage(GtErr *err, const char *fmt, ...) {
  va_list ap;
  if (err->set)
    return 0;
  err->set = 1;
  err->exit_code = 2;
  err->code = "USAGE";
  va_start(ap, fmt);
  vsnprintf(err->msg, sizeof err->msg, fmt, ap);
  va_end(ap);
  return 0;
}

/* ---- Little-endian & hex helpers ---- */

static uint32_t gt_rd16(const unsigned char *p) {
  return (uint32_t)p[0] | ((uint32_t)p[1] << 8);
}

static uint32_t gt_rd32(const unsigned char *p) {
  return gt_rd16(p) | (gt_rd16(p + 2u) << 16);
}

static uint64_t gt_rd64(const unsigned char *p) {
  return (uint64_t)gt_rd32(p) | ((uint64_t)gt_rd32(p + 4u) << 32);
}

static int32_t gt_rdi32(const unsigned char *p) {
  uint32_t u = gt_rd32(p);
  int64_t s = u < 0x80000000u ? (int64_t)u : (int64_t)u - 4294967296LL;
  return (int32_t)s;
}

static int16_t gt_rdi16(const unsigned char *p) {
  uint32_t u = gt_rd16(p);
  int32_t s = u < 0x8000u ? (int32_t)u : (int32_t)u - 65536;
  return (int16_t)s;
}

static int8_t gt_rdi8(unsigned char u) {
  return u < 128u ? (int8_t)u : (int8_t)((int)u - 256);
}

static void gt_to_hex(const unsigned char *bytes, size_t len, char *out) {
  static const char HEX[] = "0123456789abcdef";
  size_t i;
  for (i = 0u; i < len; i++) {
    out[2u * i] = HEX[(bytes[i] >> 4) & 0xfu];
    out[2u * i + 1u] = HEX[bytes[i] & 0xfu];
  }
  out[2u * len] = '\0';
}

static int gt_hex_nib_lower(char c) {
  if (c >= '0' && c <= '9')
    return (int)(c - '0');
  if (c >= 'a' && c <= 'f')
    return (int)(c - 'a') + 10;
  return -1;
}

static int gt_is_hex64(const char *s, size_t len) {
  size_t i;
  if (len != 64u)
    return 0;
  for (i = 0u; i < 64u; i++) {
    if (gt_hex_nib_lower(s[i]) < 0)
      return 0;
  }
  return 1;
}

static int gt_decode_hex(const char *s, size_t len, unsigned char *out,
                         size_t max_bytes, size_t *out_len) {
  size_t i;
  size_t n;
  if ((len & 1u) != 0u)
    return 0;
  n = len / 2u;
  if (n > max_bytes)
    return 0;
  for (i = 0u; i < n; i++) {
    int hi = gt_hex_nib_lower(s[2u * i]);
    int lo = gt_hex_nib_lower(s[2u * i + 1u]);
    if (hi < 0 || lo < 0)
      return 0;
    out[i] = (unsigned char)((hi << 4) | lo);
  }
  *out_len = n;
  return 1;
}

/* ---- File reading ---- */

static int gt_file_size(const char *path, uint64_t *size_out, GtErr *err) {
  FILE *f = fopen(path, "rb");
  long pos;
  if (f == NULL)
    return gt_usage(err, "cannot open %s", path);
  if (fseek(f, 0, SEEK_END) != 0) {
    fclose(f);
    return gt_usage(err, "cannot seek %s", path);
  }
  pos = ftell(f);
  fclose(f);
  if (pos < 0)
    return gt_usage(err, "cannot measure %s", path);
  *size_out = (uint64_t)pos;
  return 1;
}

static int gt_read_exact(const char *path, size_t len, unsigned char **buf_out, GtErr *err) {
  FILE *f = fopen(path, "rb");
  unsigned char *buf;
  if (f == NULL)
    return gt_usage(err, "cannot open %s", path);
  buf = (unsigned char *)malloc(len > 0u ? len : 1u);
  if (buf == NULL) {
    fclose(f);
    return gt_fail(err, "GOV_MEM", "out of memory reading %s", path);
  }
  if (len > 0u && fread(buf, 1u, len, f) != len) {
    free(buf);
    fclose(f);
    return gt_usage(err, "short read on %s", path);
  }
  fclose(f);
  *buf_out = buf;
  return 1;
}

/* ---- Independent NMOD v1 asset validation ---- */

typedef struct {
  uint64_t bytes;
  char sha256_hex[65];
} GtModelAsset;

static int gt_load_model(const char *path, GtModelAsset *out, GtErr *err) {
  uint64_t fsize = 0u;
  unsigned char *data = NULL;
  unsigned char digest[SHA256_DIGEST];
  uint32_t ver, dim, hid, n_layers, n_heads, vocab, seq, shift, l, k;
  uint64_t expected, a_bytes, layer_b, b_count, want, b_off;

  memset(out, 0, sizeof *out);
  if (!gt_file_size(path, &fsize, err))
    return 0;
  if (fsize == 0u || fsize > GT_MODEL_BYTES_MAX)
    return gt_fail(err, "GOV_MODEL_SIZE", "model file size %llu out of range 1..%llu",
                   (unsigned long long)fsize, (unsigned long long)GT_MODEL_BYTES_MAX);
  if (fsize > (uint64_t)GT_MODEL_LOAD_MAX)
    return gt_fail(err, "GOV_MEM", "model file size %llu exceeds verifier load cap",
                   (unsigned long long)fsize);
  if (!gt_read_exact(path, (size_t)fsize, &data, err))
    return 0;

  sha256(data, (size_t)fsize, digest);
  gt_to_hex(digest, SHA256_DIGEST, out->sha256_hex);
  out->bytes = fsize;

  if (fsize < GT_NMOD_HEADER_BYTES) {
    free(data);
    return gt_fail(err, "GOV_MODEL_FMT", "model shorter than 44-byte NMOD header");
  }
  if (memcmp(data, "NMOD", 4u) != 0) {
    free(data);
    return gt_fail(err, "GOV_MODEL_FMT", "model magic must be NMOD");
  }
  ver = gt_rd32(data + 4u);
  if (ver != GT_NMOD_VERSION) {
    free(data);
    return gt_fail(err, "GOV_MODEL_FMT", "model version %u must be 1", (unsigned)ver);
  }
  dim = gt_rd32(data + 8u);
  hid = gt_rd32(data + 12u);
  n_layers = gt_rd32(data + 16u);
  n_heads = gt_rd32(data + 20u);
  vocab = gt_rd32(data + 24u);
  seq = gt_rd32(data + 28u);
  shift = gt_rd32(data + 32u);
  expected = gt_rd64(data + 36u);

  if (expected > GT_MODEL_BYTES_MAX) {
    free(data);
    return gt_fail(err, "GOV_MODEL_SIZE", "NMOD expected_bytes %llu exceeds limit",
                   (unsigned long long)expected);
  }
  if (dim < 1u || dim > GT_NMOD_DIM_MAX ||
      hid < 1u || hid > GT_NMOD_HIDDEN_MAX ||
      n_layers < 1u || n_layers > GT_NMOD_LAYERS_MAX ||
      n_heads < 1u || n_heads > GT_NMOD_HEADS_MAX ||
      (dim % n_heads) != 0u ||
      vocab != GT_NMOD_VOCAB_SIZE ||
      seq < GT_NMOD_SEQ_MIN || seq > GT_NMOD_SEQ_MAX ||
      shift > GT_NMOD_SHIFT_MAX ||
      (uint64_t)n_layers * (uint64_t)dim > (uint64_t)GT_NMOD_LAYER_DIM_CAP) {
    free(data);
    return gt_fail(err, "GOV_MODEL_FMT", "NMOD header dimensions out of range");
  }

  a_bytes = 512ULL * (uint64_t)dim +
            (uint64_t)seq * (uint64_t)dim +
            (uint64_t)n_layers * (4ULL * (uint64_t)dim * (uint64_t)dim +
                                  2ULL * (uint64_t)dim * (uint64_t)hid);
  layer_b = 5ULL * (uint64_t)dim + (uint64_t)hid + 4ULL;
  b_count = (uint64_t)n_layers * layer_b + 256ULL;
  want = (uint64_t)GT_NMOD_HEADER_BYTES + a_bytes + 4ULL * b_count;
  if (expected != want || fsize != want) {
    free(data);
    return gt_fail(err, "GOV_MODEL_FMT", "NMOD file size %llu does not match header layout %llu",
                   (unsigned long long)fsize, (unsigned long long)want);
  }

  b_off = (uint64_t)GT_NMOD_HEADER_BYTES + a_bytes;
  for (l = 0u; l < n_layers; l++) {
    uint64_t scale_base = b_off + 4ULL * ((uint64_t)l * layer_b + 5ULL * (uint64_t)dim + (uint64_t)hid);
    for (k = 0u; k < 4u; k++) {
      int32_t sc = gt_rdi32(data + (size_t)(scale_base + 4ULL * (uint64_t)k));
      if (sc < GT_NMOD_SCALE_MIN || sc > GT_NMOD_SCALE_MAX) {
        free(data);
        return gt_fail(err, "GOV_MODEL_FMT", "NMOD layer %u scale %d out of range 1..65536",
                       (unsigned)l, (int)sc);
      }
    }
  }

  free(data);
  return 1;
}

/* ---- Independent SCORER v1 asset validation & integer MLP evaluation ---- */

typedef struct {
  uint32_t d_in;
  uint32_t h;
  int8_t w1[GT_H_MAX][GT_DIN_MAX];
  int16_t b1[GT_H_MAX];
  int8_t w2[GT_H_MAX];
  int16_t b2;
  char sha256_hex[65];
} GtScorerAsset;

static int gt_load_scorer(const char *path, GtScorerAsset *out, GtErr *err) {
  uint64_t fsize = 0u;
  unsigned char *data = NULL;
  unsigned char digest[SHA256_DIGEST];
  uint32_t ver, d_in, h, j, k;
  size_t want, pos;

  memset(out, 0, sizeof *out);
  if (!gt_file_size(path, &fsize, err))
    return 0;
  if (fsize < GT_SCORER_HEADER_BYTES || fsize > GT_SCORER_MAX_BYTES)
    return gt_fail(err, "GOV_SCORER", "scorer file size %llu out of range",
                   (unsigned long long)fsize);
  if (!gt_read_exact(path, (size_t)fsize, &data, err))
    return 0;

  if (memcmp(data, "NSCR", 4u) != 0) {
    free(data);
    return gt_fail(err, "GOV_SCORER", "scorer magic must be NSCR");
  }
  ver = gt_rd32(data + 4u);
  d_in = gt_rd32(data + 8u);
  h = gt_rd32(data + 12u);
  if (ver != GT_SCORER_VERSION || d_in < 1u || d_in > GT_DIN_MAX || h < 1u || h > GT_H_MAX) {
    free(data);
    return gt_fail(err, "GOV_SCORER", "scorer header version or dimensions invalid");
  }
  want = (size_t)GT_SCORER_HEADER_BYTES + (size_t)h * (size_t)d_in + 3u * (size_t)h + 2u;
  if ((size_t)fsize != want) {
    free(data);
    return gt_fail(err, "GOV_SCORER", "scorer file size %llu does not match expected %llu",
                   (unsigned long long)fsize, (unsigned long long)want);
  }

  sha256(data, (size_t)fsize, digest);
  gt_to_hex(digest, SHA256_DIGEST, out->sha256_hex);
  out->d_in = d_in;
  out->h = h;

  pos = GT_SCORER_HEADER_BYTES;
  for (j = 0u; j < h; j++) {
    for (k = 0u; k < d_in; k++)
      out->w1[j][k] = gt_rdi8(data[pos++]);
  }
  for (j = 0u; j < h; j++) {
    out->b1[j] = gt_rdi16(data + pos);
    pos += 2u;
  }
  for (j = 0u; j < h; j++)
    out->w2[j] = gt_rdi8(data[pos++]);
  out->b2 = gt_rdi16(data + pos);
  pos += 2u;

  free(data);
  if (pos != want)
    return gt_fail(err, "GOV_SCORER", "scorer decode length mismatch");
  return 1;
}

static void gt_features(const unsigned char *name, size_t name_len,
                        const unsigned char *src, size_t src_len,
                        uint32_t d_in, int8_t *x_out) {
  uint32_t counts[GT_DIN_MAX];
  uint32_t i;
  size_t k;

  memset(counts, 0, sizeof counts);
  for (k = 0u; k < name_len; k++)
    counts[(uint32_t)name[k] % d_in]++;
  counts[0u]++; /* 0x00 separator byte */
  for (k = 0u; k < src_len; k++)
    counts[(uint32_t)src[k] % d_in]++;
  for (i = 0u; i < d_in; i++)
    x_out[i] = (int8_t)(counts[i] > 127u ? 127u : counts[i]);
}

static int64_t gt_eval_scorer(const GtScorerAsset *sc, const int8_t *x) {
  int64_t total = (int64_t)sc->b2;
  uint32_t j, k;
  for (j = 0u; j < sc->h; j++) {
    int64_t z = (int64_t)sc->b1[j];
    for (k = 0u; k < sc->d_in; k++)
      z += (int64_t)sc->w1[j][k] * (int64_t)x[k];
    if (z > 0LL)
      total += (int64_t)sc->w2[j] * z;
  }
  return total;
}

/* ---- Strict RFC 8259 JSON parser (integers only, no duplicate keys) ---- */

typedef enum {
  GT_J_OBJ,
  GT_J_ARR,
  GT_J_STR,
  GT_J_INT
} GtJKind;

typedef struct GtJNode GtJNode;

struct GtJNode {
  GtJKind kind;
  const char *str;
  size_t str_len;
  int64_t i64;
  uint64_t u64;
  int is_neg;
  const char **keys;
  GtJNode **items;
  size_t count;
};

typedef struct {
  const char *src;
  size_t len;
  size_t pos;
  Arena *arena;
  GtErr *err;
} GtJParser;

static void gt_skip_ws(GtJParser *p) {
  while (p->pos < p->len) {
    char c = p->src[p->pos];
    if (c == ' ' || c == '\t' || c == '\r' || c == '\n')
      p->pos++;
    else
      break;
  }
}

static GtJNode *gt_jalloc(GtJParser *p, GtJKind kind) {
  GtJNode *n = (GtJNode *)arena_alloc(p->arena, sizeof *n);
  if (n == NULL) {
    gt_fail(p->err, "GOV_MEM", "verifier arena limit reached");
    return NULL;
  }
  n->kind = kind;
  return n;
}

static int gt_parse_str_raw(GtJParser *p, const char **out_s, size_t *out_len) {
  size_t start;
  size_t cap;
  char *buf;
  size_t n = 0u;

  if (p->pos >= p->len || p->src[p->pos] != '"')
    return gt_fail(p->err, "GOV_PROOF", "json: expected string");
  p->pos++;
  start = p->pos;
  while (p->pos < p->len && p->src[p->pos] != '"') {
    unsigned char ch = (unsigned char)p->src[p->pos];
    if (ch < 0x20u)
      return gt_fail(p->err, "GOV_PROOF", "json: unescaped control character in string");
    if (ch == '\\') {
      p->pos++;
      if (p->pos >= p->len)
        return gt_fail(p->err, "GOV_PROOF", "json: unterminated string escape");
    }
    p->pos++;
  }
  if (p->pos >= p->len || p->src[p->pos] != '"')
    return gt_fail(p->err, "GOV_PROOF", "json: unterminated string");

  cap = p->pos - start;
  buf = (char *)arena_alloc(p->arena, cap + 1u);
  if (buf == NULL)
    return gt_fail(p->err, "GOV_MEM", "verifier arena limit reached");

  {
    size_t i = start;
    size_t end = p->pos;
    while (i < end) {
      char c = p->src[i++];
      if (c != '\\') {
        buf[n++] = c;
      } else {
        char esc = p->src[i++];
        if (esc == '"' || esc == '\\' || esc == '/')
          buf[n++] = esc;
        else if (esc == 'b')
          buf[n++] = '\b';
        else if (esc == 'f')
          buf[n++] = '\f';
        else if (esc == 'n')
          buf[n++] = '\n';
        else if (esc == 'r')
          buf[n++] = '\r';
        else if (esc == 't')
          buf[n++] = '\t';
        else if (esc == 'u') {
          unsigned cp = 0u;
          unsigned d;
          if (i + 4u > end)
            return gt_fail(p->err, "GOV_PROOF", "json: truncated unicode escape");
          for (d = 0u; d < 4u; d++) {
            char hc = p->src[i++];
            int nib = -1;
            if (hc >= '0' && hc <= '9') nib = (int)(hc - '0');
            else if (hc >= 'a' && hc <= 'f') nib = (int)(hc - 'a') + 10;
            else if (hc >= 'A' && hc <= 'F') nib = (int)(hc - 'A') + 10;
            if (nib < 0)
              return gt_fail(p->err, "GOV_PROOF", "json: bad hex in unicode escape");
            cp = (cp << 4) | (unsigned)nib;
          }
          if (cp > 0x7fu || cp == 0u)
            return gt_fail(p->err, "GOV_PROOF", "json: unsupported unicode escape");
          buf[n++] = (char)cp;
        } else {
          return gt_fail(p->err, "GOV_PROOF", "json: bad escape sequence");
        }
      }
    }
  }
  buf[n] = '\0';
  p->pos++; /* closing '"' */
  *out_s = buf;
  *out_len = n;
  return 1;
}

static GtJNode *gt_parse_val(GtJParser *p, unsigned depth);

static GtJNode *gt_parse_obj(GtJParser *p, unsigned depth) {
  const char *keys[GT_JSON_KEYS_MAX];
  GtJNode *vals[GT_JSON_KEYS_MAX];
  size_t count = 0u;
  GtJNode *obj;

  p->pos++; /* '{' */
  gt_skip_ws(p);
  if (p->pos < p->len && p->src[p->pos] == '}') {
    p->pos++;
    return gt_jalloc(p, GT_J_OBJ);
  }
  for (;;) {
    const char *k = NULL;
    size_t klen = 0u;
    size_t j;
    GtJNode *v;
    gt_skip_ws(p);
    if (!gt_parse_str_raw(p, &k, &klen))
      return NULL;
    if (count >= GT_JSON_KEYS_MAX) {
      gt_fail(p->err, "GOV_PROOF", "json: object exceeds %u keys", (unsigned)GT_JSON_KEYS_MAX);
      return NULL;
    }
    for (j = 0u; j < count; j++) {
      if (strcmp(keys[j], k) == 0) {
        gt_fail(p->err, "GOV_PROOF", "json: duplicate key '%s'", k);
        return NULL;
      }
    }
    gt_skip_ws(p);
    if (p->pos >= p->len || p->src[p->pos] != ':') {
      gt_fail(p->err, "GOV_PROOF", "json: expected ':' after key");
      return NULL;
    }
    p->pos++;
    v = gt_parse_val(p, depth + 1u);
    if (v == NULL)
      return NULL;
    keys[count] = k;
    vals[count] = v;
    count++;
    gt_skip_ws(p);
    if (p->pos < p->len && p->src[p->pos] == ',') {
      p->pos++;
      continue;
    }
    if (p->pos < p->len && p->src[p->pos] == '}') {
      p->pos++;
      break;
    }
    gt_fail(p->err, "GOV_PROOF", "json: expected ',' or '}' in object");
    return NULL;
  }

  obj = gt_jalloc(p, GT_J_OBJ);
  if (obj == NULL)
    return NULL;
  obj->keys = (const char **)arena_alloc(p->arena, count * sizeof *obj->keys);
  obj->items = (GtJNode **)arena_alloc(p->arena, count * sizeof *obj->items);
  if (obj->keys == NULL || obj->items == NULL) {
    gt_fail(p->err, "GOV_MEM", "verifier arena limit reached");
    return NULL;
  }
  memcpy(obj->keys, keys, count * sizeof *keys);
  memcpy(obj->items, vals, count * sizeof *vals);
  obj->count = count;
  return obj;
}

static GtJNode *gt_parse_arr(GtJParser *p, unsigned depth) {
  GtJNode **buf = NULL;
  size_t cap = 0u;
  size_t count = 0u;
  GtJNode *arr;

  p->pos++; /* '[' */
  gt_skip_ws(p);
  if (p->pos < p->len && p->src[p->pos] == ']') {
    p->pos++;
    return gt_jalloc(p, GT_J_ARR);
  }
  for (;;) {
    GtJNode *v = gt_parse_val(p, depth + 1u);
    if (v == NULL) {
      free(buf);
      return NULL;
    }
    if (count == cap) {
      size_t ncap = cap == 0u ? 16u : cap * 2u;
      GtJNode **nbuf = (GtJNode **)realloc(buf, ncap * sizeof *nbuf);
      if (nbuf == NULL) {
        free(buf);
        gt_fail(p->err, "GOV_MEM", "out of memory parsing json array");
        return NULL;
      }
      buf = nbuf;
      cap = ncap;
    }
    buf[count++] = v;
    gt_skip_ws(p);
    if (p->pos < p->len && p->src[p->pos] == ',') {
      p->pos++;
      continue;
    }
    if (p->pos < p->len && p->src[p->pos] == ']') {
      p->pos++;
      break;
    }
    free(buf);
    gt_fail(p->err, "GOV_PROOF", "json: expected ',' or ']' in array");
    return NULL;
  }

  arr = gt_jalloc(p, GT_J_ARR);
  if (arr == NULL) {
    free(buf);
    return NULL;
  }
  arr->items = (GtJNode **)arena_alloc(p->arena, count * sizeof *arr->items);
  if (arr->items == NULL) {
    free(buf);
    gt_fail(p->err, "GOV_MEM", "verifier arena limit reached");
    return NULL;
  }
  memcpy(arr->items, buf, count * sizeof *buf);
  free(buf);
  arr->count = count;
  return arr;
}

static GtJNode *gt_parse_int(GtJParser *p) {
  int neg = 0;
  uint64_t val = 0u;
  size_t digits = 0u;
  GtJNode *n;

  if (p->pos < p->len && p->src[p->pos] == '-') {
    neg = 1;
    p->pos++;
  }
  if (p->pos >= p->len || p->src[p->pos] < '0' || p->src[p->pos] > '9') {
    gt_fail(p->err, "GOV_PROOF", "json: invalid integer");
    return NULL;
  }
  if (p->src[p->pos] == '0' && p->pos + 1u < p->len &&
      p->src[p->pos + 1u] >= '0' && p->src[p->pos + 1u] <= '9') {
    gt_fail(p->err, "GOV_PROOF", "json: leading zero in integer");
    return NULL;
  }
  while (p->pos < p->len && p->src[p->pos] >= '0' && p->src[p->pos] <= '9') {
    uint64_t d = (uint64_t)(p->src[p->pos] - '0');
    if (val > (UINT64_MAX - d) / 10ULL) {
      gt_fail(p->err, "GOV_PROOF", "json: integer overflow");
      return NULL;
    }
    val = val * 10ULL + d;
    digits++;
    p->pos++;
  }
  if (digits == 0u) {
    gt_fail(p->err, "GOV_PROOF", "json: missing integer digits");
    return NULL;
  }
  if (p->pos < p->len &&
      (p->src[p->pos] == '.' || p->src[p->pos] == 'e' || p->src[p->pos] == 'E')) {
    gt_fail(p->err, "GOV_PROOF", "json: floating-point number not permitted");
    return NULL;
  }
  n = gt_jalloc(p, GT_J_INT);
  if (n == NULL)
    return NULL;
  n->is_neg = neg;
  n->u64 = val;
  if (!neg) {
    if (val <= (uint64_t)INT64_MAX)
      n->i64 = (int64_t)val;
    else
      n->i64 = INT64_MAX;
  } else {
    if (val > 9223372036854775808ULL) {
      gt_fail(p->err, "GOV_PROOF", "json: signed integer underflow");
      return NULL;
    }
    if (val == 9223372036854775808ULL)
      n->i64 = INT64_MIN;
    else
      n->i64 = -(int64_t)val;
  }
  return n;
}

static GtJNode *gt_parse_val(GtJParser *p, unsigned depth) {
  char c;
  if (depth > GT_JSON_DEPTH_MAX) {
    gt_fail(p->err, "GOV_PROOF", "json: nesting depth exceeds %u", (unsigned)GT_JSON_DEPTH_MAX);
    return NULL;
  }
  gt_skip_ws(p);
  if (p->pos >= p->len) {
    gt_fail(p->err, "GOV_PROOF", "json: unexpected end of input");
    return NULL;
  }
  c = p->src[p->pos];
  if (c == '{')
    return gt_parse_obj(p, depth);
  if (c == '[')
    return gt_parse_arr(p, depth);
  if (c == '"') {
    const char *s = NULL;
    size_t slen = 0u;
    GtJNode *n;
    if (!gt_parse_str_raw(p, &s, &slen))
      return NULL;
    n = gt_jalloc(p, GT_J_STR);
    if (n == NULL)
      return NULL;
    n->str = s;
    n->str_len = slen;
    return n;
  }
  if (c == '-' || (c >= '0' && c <= '9'))
    return gt_parse_int(p);
  gt_fail(p->err, "GOV_PROOF", "json: unexpected token");
  return NULL;
}

static const GtJNode *gt_jget(const GtJNode *obj, const char *key) {
  size_t i;
  if (obj == NULL || obj->kind != GT_J_OBJ)
    return NULL;
  for (i = 0u; i < obj->count; i++) {
    if (strcmp(obj->keys[i], key) == 0)
      return obj->items[i];
  }
  return NULL;
}

static int gt_json_equal(const GtJNode *got, const GtJNode *want) {
  size_t i;
  if (got == NULL || want == NULL || got->kind != want->kind)
    return 0;
  switch (want->kind) {
    case GT_J_STR:
      return got->str_len == want->str_len &&
             memcmp(got->str, want->str, want->str_len) == 0;
    case GT_J_INT:
      return got->is_neg == want->is_neg && got->u64 == want->u64;
    case GT_J_OBJ:
    case GT_J_ARR:
      if (got->count != want->count)
        return 0;
      for (i = 0u; i < want->count; i++) {
        const GtJNode *item = want->kind == GT_J_OBJ
                               ? gt_jget(got, want->keys[i]) : got->items[i];
        if (!gt_json_equal(item, want->items[i]))
          return 0;
      }
      return 1;
  }
  return 0;
}

/* The v1 equations are independent of scorer dimensions and witness values. */
#define GT_A(i, r) "{\"a\":[" #i "," #r "]}"
#define GT_F(i) "{\"f\":[" #i ",0]}"
#define GT_CONST(hex) "{\"c\":\"" hex "\"}"
#define GT_ADD(a, b) "{\"+\":[" a "," b "]}"
#define GT_NEG(a) "{\"-\":" a "}"
#define GT_SUB(a, b) GT_ADD(a, GT_NEG(b))
#define GT_MUL(a, b) "{\"*\":[" a "," b "]}"
#define GT_GATE(name, polys) "{\"name\":\"gov." name "\",\"polys\":[" polys "]}"
#define GT_LIMB(name, input) "{\"name\":\"gov.limb_" name "\",\"inputs\":[" input "],\"tables\":[" GT_F(12) "]}"

static int gt_check_equations(Arena *arena, GtErr *err, const GtJNode *gates,
                              const GtJNode *lookups) {
  static const char equations[] =
    "{\"gates\":["
    GT_GATE("init", GT_MUL(GT_F(0), GT_SUB(GT_A(0, 0), GT_F(11)))) ","
    GT_GATE("acc", GT_MUL(GT_F(1), GT_SUB(GT_A(0, 1), GT_ADD(GT_A(0, 0), GT_MUL(GT_F(10), GT_A(1, 0)))))) ","
    GT_GATE("relu", GT_MUL(GT_F(2), GT_ADD(GT_SUB(GT_A(0, 0), GT_A(1, 0)), GT_A(2, 0))) ","
                    GT_MUL(GT_F(2), GT_MUL(GT_A(1, 0), GT_A(2, 0)))) ","
    GT_GATE("dec2", GT_MUL(GT_F(3), GT_SUB(GT_A(2, 0), GT_ADD(GT_A(0, 0), GT_MUL(GT_CONST("0x1000"), GT_A(1, 0)))))) ","
    GT_GATE("mul", GT_MUL(GT_F(4), GT_SUB(GT_A(2, 0), GT_MUL(GT_A(0, 0), GT_A(1, 0)))) ","
                   GT_MUL(GT_F(4), GT_MUL(GT_A(0, 0), GT_SUB(GT_A(0, 0), GT_CONST("0x1"))))) ","
    GT_GATE("lin", GT_MUL(GT_F(5), GT_SUB(GT_A(2, 0), GT_ADD(GT_A(0, 0), GT_MUL(GT_F(10), GT_A(1, 0)))))) ","
    GT_GATE("one", GT_MUL(GT_F(9), GT_SUB(GT_A(0, 0), GT_CONST("0x1")))) ","
    GT_GATE("diff", GT_MUL(GT_F(6), GT_SUB(GT_ADD(GT_A(0, 1), GT_ADD(GT_A(1, 0), GT_F(11))), GT_ADD(GT_A(0, 0), GT_A(2, 0))))) ","
    GT_GATE("gate", GT_MUL(GT_F(7), GT_SUB(GT_A(2, 0), GT_MUL(GT_A(0, 0), GT_A(1, 0)))) ","
                    GT_MUL(GT_F(7), GT_SUB(GT_A(2, 0), GT_ADD(GT_A(0, 1), GT_ADD(
                      GT_MUL(GT_CONST("0x1000"), GT_A(1, 1)), GT_MUL(GT_CONST("0x1000000"), GT_A(2, 1)))))))
    "],\"lookups\":["
    GT_LIMB("a", GT_MUL(GT_ADD(GT_F(3), GT_F(8)), GT_A(0, 0))) ","
    GT_LIMB("b", GT_MUL(GT_ADD(GT_F(3), GT_F(8)), GT_A(1, 0))) ","
    GT_LIMB("c", GT_MUL(GT_F(8), GT_A(2, 0))) "]}";
  GtJParser parser = {equations, sizeof equations - 1u, 0u, arena, err};
  const GtJNode *expected = gt_parse_val(&parser, 0u);
  if (!gt_json_equal(gates, gt_jget(expected, "gates")) ||
      !gt_json_equal(lookups, gt_jget(expected, "lookups")))
    return gt_fail(err, "GOV_PROOF", "plonkish: noncanonical governance equations");
  return 1;
}

#undef GT_A
#undef GT_F
#undef GT_CONST
#undef GT_ADD
#undef GT_NEG
#undef GT_SUB
#undef GT_MUL
#undef GT_GATE
#undef GT_LIMB

static int gt_want_keys(GtErr *err, const char *code, const char *where,
                        const GtJNode *obj, const char *const *keys, size_t n) {
  size_t i;
  if (obj == NULL || obj->kind != GT_J_OBJ)
    return gt_fail(err, code, "%s: expected json object", where);
  if (obj->count != n)
    return gt_fail(err, code, "%s: expected %u keys, got %u",
                   where, (unsigned)n, (unsigned)obj->count);
  for (i = 0u; i < n; i++) {
    if (gt_jget(obj, keys[i]) == NULL)
      return gt_fail(err, code, "%s: missing key '%s'", where, keys[i]);
  }
  return 1;
}

static int gt_want_u64(GtErr *err, const char *code, const char *where,
                       const GtJNode *obj, const char *key, uint64_t *out) {
  const GtJNode *n = gt_jget(obj, key);
  if (n == NULL || n->kind != GT_J_INT || n->is_neg)
    return gt_fail(err, code, "%s.%s: expected non-negative integer", where, key);
  *out = n->u64;
  return 1;
}

static int gt_want_i64(GtErr *err, const char *code, const char *where,
                       const GtJNode *obj, const char *key, int64_t *out) {
  const GtJNode *n = gt_jget(obj, key);
  if (n == NULL || n->kind != GT_J_INT || (!n->is_neg && n->u64 > (uint64_t)INT64_MAX))
    return gt_fail(err, code, "%s.%s: expected signed 64-bit integer", where, key);
  *out = n->i64;
  return 1;
}

static int gt_want_str(GtErr *err, const char *code, const char *where,
                       const GtJNode *obj, const char *key,
                       const char **out_s, size_t *out_len) {
  const GtJNode *n = gt_jget(obj, key);
  if (n == NULL || n->kind != GT_J_STR)
    return gt_fail(err, code, "%s.%s: expected string", where, key);
  *out_s = n->str;
  *out_len = n->str_len;
  return 1;
}

/* ---- Independent BN254 Fr PLONKish checker ---- */

static Fe gt_fe_signed(int64_t v) {
  Fe out;
  if (v >= 0LL) {
    fr_from_u64(&out, (uint64_t)v);
    return out;
  }
  {
    Fe mag;
    uint64_t u = (uint64_t)(-(v + 1LL)) + 1ULL;
    fr_from_u64(&mag, u);
    fr_neg(&out, &mag);
    return out;
  }
}

static int gt_parse_fe(const GtJNode *n, Fe *out) {
  const char *s;
  size_t len;
  if (n == NULL || n->kind != GT_J_STR)
    return 0;
  s = n->str;
  len = n->str_len;
  if (len < 3u || s[0] != '0' || s[1] != 'x')
    return 0;
  if (len > 3u && s[2] == '0')
    return 0;
  return fr_from_hex(out, s + 2u, len - 2u);
}

typedef enum {
  GT_EX_CONST,
  GT_EX_QUERY,
  GT_EX_NEG,
  GT_EX_ADD,
  GT_EX_MUL
} GtExprKind;

typedef struct GtExpr GtExpr;
struct GtExpr {
  GtExprKind kind;
  Fe val;
  unsigned col_kind; /* 0 = advice, 1 = fixed, 2 = instance */
  uint32_t col;
  int32_t rot;
  const GtExpr *a;
  const GtExpr *b;
};

typedef struct {
  Fe *vals;
  uint32_t len;
} GtCol;

typedef struct {
  Arena *arena;
  GtErr *err;
  uint32_t n;
  uint32_t rows;
  uint32_t counts[3];
  GtCol *cols[3];
} GtPlonk;

static Fe gt_cell(const GtPlonk *p, unsigned kind, uint32_t col, uint32_t row) {
  Fe z;
  if (col < p->counts[kind] && row < p->cols[kind][col].len)
    return p->cols[kind][col].vals[row];
  memset(&z, 0, sizeof z);
  return z;
}

static uint32_t gt_rot_row(uint32_t row, int32_t rot, uint32_t n) {
  int64_t r = ((int64_t)row + (int64_t)rot) % (int64_t)n;
  if (r < 0LL)
    r += (int64_t)n;
  return (uint32_t)r;
}

static const GtExpr *gt_read_expr(GtPlonk *p, const GtJNode *node, unsigned depth) {
  GtExpr *ex;
  const char *k;
  const GtJNode *v;

  if (depth > GT_EXPR_DEPTH_MAX) {
    gt_fail(p->err, "GOV_PROOF", "plonkish: expression exceeds depth %u", (unsigned)GT_EXPR_DEPTH_MAX);
    return NULL;
  }
  if (node == NULL || node->kind != GT_J_OBJ || node->count != 1u) {
    gt_fail(p->err, "GOV_PROOF", "plonkish: expression must be a 1-key object");
    return NULL;
  }
  k = node->keys[0];
  v = node->items[0];
  ex = (GtExpr *)arena_alloc(p->arena, sizeof *ex);
  if (ex == NULL) {
    gt_fail(p->err, "GOV_MEM", "verifier arena limit reached");
    return NULL;
  }

  if (strcmp(k, "c") == 0) {
    if (!gt_parse_fe(v, &ex->val)) {
      gt_fail(p->err, "GOV_PROOF", "plonkish: bad constant field element");
      return NULL;
    }
    ex->kind = GT_EX_CONST;
    return ex;
  }
  if (strcmp(k, "a") == 0 || strcmp(k, "f") == 0 || strcmp(k, "i") == 0) {
    unsigned ck = k[0] == 'a' ? 0u : (k[0] == 'f' ? 1u : 2u);
    int64_t col_i, rot_i;
    if (v->kind != GT_J_ARR || v->count != 2u ||
        v->items[0]->kind != GT_J_INT || v->items[0]->is_neg ||
        v->items[1]->kind != GT_J_INT) {
      gt_fail(p->err, "GOV_PROOF", "plonkish: bad column query");
      return NULL;
    }
    col_i = v->items[0]->i64;
    rot_i = v->items[1]->i64;
    if (col_i < 0LL || (uint64_t)col_i >= (uint64_t)p->counts[ck] ||
        rot_i < -(int64_t)p->n || rot_i > (int64_t)p->n) {
      gt_fail(p->err, "GOV_PROOF", "plonkish: column query out of range");
      return NULL;
    }
    ex->kind = GT_EX_QUERY;
    ex->col_kind = ck;
    ex->col = (uint32_t)col_i;
    ex->rot = (int32_t)rot_i;
    return ex;
  }
  if (strcmp(k, "-") == 0) {
    ex->kind = GT_EX_NEG;
    ex->a = gt_read_expr(p, v, depth + 1u);
    return ex->a != NULL ? ex : NULL;
  }
  if (strcmp(k, "+") == 0 || strcmp(k, "*") == 0) {
    if (v->kind != GT_J_ARR || v->count != 2u) {
      gt_fail(p->err, "GOV_PROOF", "plonkish: binary op expects 2 operands");
      return NULL;
    }
    ex->kind = k[0] == '+' ? GT_EX_ADD : GT_EX_MUL;
    ex->a = gt_read_expr(p, v->items[0], depth + 1u);
    ex->b = ex->a != NULL ? gt_read_expr(p, v->items[1], depth + 1u) : NULL;
    return ex->b != NULL ? ex : NULL;
  }
  gt_fail(p->err, "GOV_PROOF", "plonkish: unknown expression tag '%s'", k);
  return NULL;
}

static Fe gt_eval_expr(const GtPlonk *p, const GtExpr *ex, uint32_t row) {
  Fe a, b, out;
  switch (ex->kind) {
  case GT_EX_CONST:
    return ex->val;
  case GT_EX_QUERY:
    return gt_cell(p, ex->col_kind, ex->col, gt_rot_row(row, ex->rot, p->n));
  case GT_EX_NEG:
    a = gt_eval_expr(p, ex->a, row);
    fr_neg(&out, &a);
    return out;
  case GT_EX_ADD:
    a = gt_eval_expr(p, ex->a, row);
    b = gt_eval_expr(p, ex->b, row);
    fr_add(&out, &a, &b);
    return out;
  case GT_EX_MUL:
    a = gt_eval_expr(p, ex->a, row);
    b = gt_eval_expr(p, ex->b, row);
    fr_mul(&out, &a, &b);
    return out;
  }
  memset(&out, 0, sizeof out);
  return out;
}

static int gt_check_table_expr(GtPlonk *p, const GtExpr *ex, uint8_t used_table[GT_COLS_MAX]) {
  switch (ex->kind) {
  case GT_EX_CONST:
    return 1;
  case GT_EX_QUERY:
    if (ex->col_kind != 1u)
      return gt_fail(p->err, "GOV_PROOF", "plonkish: lookup table must use fixed columns only");
    used_table[ex->col] = 1u;
    return 1;
  case GT_EX_NEG:
    return gt_check_table_expr(p, ex->a, used_table);
  case GT_EX_ADD:
  case GT_EX_MUL:
    return gt_check_table_expr(p, ex->a, used_table) &&
           gt_check_table_expr(p, ex->b, used_table);
  }
  return 0;
}

static size_t gt_cmp_width;

static int gt_fe_cmp(const Fe *a, const Fe *b) {
  unsigned i;
  for (i = FR_LIMBS; i > 0u; i--) {
    uint32_t av = a->w[i - 1u];
    uint32_t bv = b->w[i - 1u];
    if (av != bv)
      return av < bv ? -1 : 1;
  }
  return 0;
}

static int gt_tuple_cmp(const void *pa, const void *pb) {
  const Fe *a = (const Fe *)pa;
  const Fe *b = (const Fe *)pb;
  size_t k;
  for (k = 0u; k < gt_cmp_width; k++) {
    int c = gt_fe_cmp(&a[k], &b[k]);
    if (c != 0)
      return c;
  }
  return 0;
}

static int gt_read_cols(GtPlonk *p, const GtJNode *node, const char *where,
                        uint32_t count, uint32_t min_len, uint32_t max_len, GtCol **out) {
  GtCol *cols;
  uint32_t i, r;

  if (node == NULL || node->kind != GT_J_ARR || node->count != (size_t)count)
    return gt_fail(p->err, "GOV_PROOF", "plonkish: %s column count mismatch", where);
  if (count == 0u) {
    *out = NULL;
    return 1;
  }
  cols = (GtCol *)arena_alloc(p->arena, (size_t)count * sizeof *cols);
  if (cols == NULL)
    return gt_fail(p->err, "GOV_MEM", "verifier arena limit reached");

  for (i = 0u; i < count; i++) {
    const GtJNode *col_n = node->items[i];
    if (col_n == NULL || col_n->kind != GT_J_ARR ||
        col_n->count < (size_t)min_len || col_n->count > (size_t)max_len)
      return gt_fail(p->err, "GOV_PROOF", "plonkish: %s column %u length out of range",
                     where, (unsigned)i);
    cols[i].len = (uint32_t)col_n->count;
    if (cols[i].len > 0u) {
      cols[i].vals = (Fe *)arena_alloc(p->arena, (size_t)cols[i].len * sizeof *cols[i].vals);
      if (cols[i].vals == NULL)
        return gt_fail(p->err, "GOV_MEM", "verifier arena limit reached");
      for (r = 0u; r < cols[i].len; r++) {
        if (!gt_parse_fe(col_n->items[r], &cols[i].vals[r]))
          return gt_fail(p->err, "GOV_PROOF", "plonkish: bad field element in %s[%u][%u]",
                         where, (unsigned)i, (unsigned)r);
      }
    }
  }
  *out = cols;
  return 1;
}

static int gt_check_gates(GtPlonk *p, const GtJNode *gates) {
  static const char *const GATE_KEYS[2] = {"name", "polys"};
  size_t gi, pi;
  uint32_t row;

  if (gates == NULL || gates->kind != GT_J_ARR)
    return gt_fail(p->err, "GOV_PROOF", "plonkish: gates missing or not an array");
  for (gi = 0u; gi < gates->count; gi++) {
    const GtJNode *g = gates->items[gi];
    const GtJNode *gname;
    const GtJNode *polys;
    if (!gt_want_keys(p->err, "GOV_PROOF", "plonkish.gate", g, GATE_KEYS, 2u))
      return 0;
    gname = gt_jget(g, "name");
    polys = gt_jget(g, "polys");
    if (gname == NULL || gname->kind != GT_J_STR || gname->str_len == 0u ||
        polys == NULL || polys->kind != GT_J_ARR || polys->count == 0u)
      return gt_fail(p->err, "GOV_PROOF", "plonkish: invalid gate definition");
    for (pi = 0u; pi < polys->count; pi++) {
      const GtExpr *ex = gt_read_expr(p, polys->items[pi], 0u);
      if (ex == NULL)
        return 0;
      for (row = 0u; row < p->n; row++) {
        Fe v = gt_eval_expr(p, ex, row);
        if (!fr_is_zero(&v)) {
          char hex[67];
          fr_to_hex(hex, &v);
          return gt_fail(p->err, "GOV_PROOF", "plonkish: gate %s poly %u is %s on row %u",
                         gname->str, (unsigned)pi, hex, (unsigned)row);
        }
      }
    }
  }
  return 1;
}

static int gt_check_lookups(GtPlonk *p, const GtJNode *lookups, uint8_t used_table[GT_COLS_MAX]) {
  static const char *const LK_KEYS[3] = {"name", "inputs", "tables"};
  size_t li, k;
  uint32_t row;

  if (lookups == NULL || lookups->kind != GT_J_ARR)
    return gt_fail(p->err, "GOV_PROOF", "plonkish: lookups missing or not an array");
  for (li = 0u; li < lookups->count; li++) {
    const GtJNode *lk = lookups->items[li];
    const GtJNode *lname;
    const GtJNode *inputs;
    const GtJNode *tables;
    const GtExpr **in_ex;
    const GtExpr **tb_ex;
    size_t width, tuple_bytes;
    Fe *tbuf;
    Fe *ibuf;

    if (!gt_want_keys(p->err, "GOV_PROOF", "plonkish.lookup", lk, LK_KEYS, 3u))
      return 0;
    lname = gt_jget(lk, "name");
    inputs = gt_jget(lk, "inputs");
    tables = gt_jget(lk, "tables");
    if (lname == NULL || lname->kind != GT_J_STR || lname->str_len == 0u ||
        inputs == NULL || inputs->kind != GT_J_ARR ||
        tables == NULL || tables->kind != GT_J_ARR ||
        inputs->count == 0u || inputs->count != tables->count)
      return gt_fail(p->err, "GOV_PROOF", "plonkish: invalid lookup definition");

    width = inputs->count;
    in_ex = (const GtExpr **)arena_alloc(p->arena, width * sizeof *in_ex);
    tb_ex = (const GtExpr **)arena_alloc(p->arena, width * sizeof *tb_ex);
    if (in_ex == NULL || tb_ex == NULL)
      return gt_fail(p->err, "GOV_MEM", "verifier arena limit reached");

    for (k = 0u; k < width; k++) {
      in_ex[k] = gt_read_expr(p, inputs->items[k], 0u);
      if (in_ex[k] == NULL)
        return 0;
      tb_ex[k] = gt_read_expr(p, tables->items[k], 0u);
      if (tb_ex[k] == NULL)
        return 0;
      if (!gt_check_table_expr(p, tb_ex[k], used_table))
        return 0;
    }

    if (width > GT_LOOKUP_MEM_MAX / sizeof(Fe) ||
        (size_t)p->n > GT_LOOKUP_MEM_MAX / (width * sizeof(Fe)))
      return gt_fail(p->err, "GOV_MEM", "plonkish: lookup table exceeds memory cap");
    tuple_bytes = width * sizeof(Fe);
    tbuf = (Fe *)malloc((size_t)p->n * tuple_bytes);
    ibuf = (Fe *)malloc(tuple_bytes);
    if (tbuf == NULL || ibuf == NULL) {
      free(tbuf);
      free(ibuf);
      return gt_fail(p->err, "GOV_MEM", "out of memory checking lookup");
    }

    for (row = 0u; row < p->n; row++) {
      Fe *dst = tbuf + (size_t)row * width;
      for (k = 0u; k < width; k++)
        dst[k] = gt_eval_expr(p, tb_ex[k], row);
    }
    gt_cmp_width = width;
    qsort(tbuf, (size_t)p->n, tuple_bytes, gt_tuple_cmp);

    for (row = 0u; row < p->n; row++) {
      for (k = 0u; k < width; k++)
        ibuf[k] = gt_eval_expr(p, in_ex[k], row);
      if (bsearch(ibuf, tbuf, (size_t)p->n, tuple_bytes, gt_tuple_cmp) == NULL) {
        free(tbuf);
        free(ibuf);
        return gt_fail(p->err, "GOV_PROOF", "plonkish: lookup %s fails on row %u",
                       lname->str, (unsigned)row);
      }
    }
    free(tbuf);
    free(ibuf);
  }
  return 1;
}

static int gt_read_cell(GtPlonk *p, const GtJNode *node, unsigned *ck_out,
                        uint32_t *idx_out, uint32_t *row_out) {
  static const char *const CELL_KEYS[3] = {"col", "index", "row"};
  const GtJNode *col_n;
  uint64_t idx_u = 0u, row_u = 0u;
  unsigned ck;
  uint32_t lim;

  if (!gt_want_keys(p->err, "GOV_PROOF", "plonkish.cell", node, CELL_KEYS, 3u))
    return 0;
  col_n = gt_jget(node, "col");
  if (col_n == NULL || col_n->kind != GT_J_STR)
    return gt_fail(p->err, "GOV_PROOF", "plonkish: copy cell missing col");
  if (strcmp(col_n->str, "advice") == 0) ck = 0u;
  else if (strcmp(col_n->str, "fixed") == 0) ck = 1u;
  else if (strcmp(col_n->str, "instance") == 0) ck = 2u;
  else return gt_fail(p->err, "GOV_PROOF", "plonkish: unknown copy column '%s'", col_n->str);

  if (!gt_want_u64(p->err, "GOV_PROOF", "plonkish.cell", node, "index", &idx_u) ||
      !gt_want_u64(p->err, "GOV_PROOF", "plonkish.cell", node, "row", &row_u))
    return 0;
  if (idx_u >= (uint64_t)p->counts[ck])
    return gt_fail(p->err, "GOV_PROOF", "plonkish: copy column index out of range");
  lim = ck == 2u ? p->cols[2][idx_u].len : p->rows;
  if (row_u >= (uint64_t)lim)
    return gt_fail(p->err, "GOV_PROOF", "plonkish: copy row out of range");
  *ck_out = ck;
  *idx_out = (uint32_t)idx_u;
  *row_out = (uint32_t)row_u;
  return 1;
}

typedef struct {
  unsigned kind;
  uint32_t col;
  uint32_t row;
} GtWire;

typedef struct {
  GtPlonk *plonk;
  const GtJNode *copies;
  size_t next_copy;
} GtLayout;

static int gt_check_wire(GtPlonk *p, const GtJNode *cell, GtWire want) {
  unsigned kind;
  uint32_t col, row;
  return gt_read_cell(p, cell, &kind, &col, &row) &&
         kind == want.kind && col == want.col && row == want.row;
}

static int gt_layout_copy(GtLayout *layout, GtWire a, GtWire b) {
  GtPlonk *p = layout->plonk;
  size_t i = layout->next_copy++;
  if (i < layout->copies->count) {
    const GtJNode *pair = layout->copies->items[i];
    if (pair->kind == GT_J_ARR && pair->count == 2u &&
        gt_check_wire(p, pair->items[0], a) && gt_check_wire(p, pair->items[1], b)) {
      Fe left = gt_cell(p, a.kind, a.col, a.row);
      Fe right = gt_cell(p, b.kind, b.col, b.row);
      if (fr_eq(&left, &right))
        return 1;
      return gt_fail(p->err, "GOV_PROOF", "plonkish: copy constraint %u failed", (unsigned)i);
    }
  }
  return gt_fail(p->err, "GOV_PROOF", "plonkish: noncanonical governance copy %u", (unsigned)i);
}

/* Selector positions in the v1 equations and fixed column layout. */
enum {
  GT_INIT = 1u << 0, GT_ACC = 1u << 1, GT_RELU = 1u << 2,
  GT_DEC2 = 1u << 3, GT_MUL_BIT = 1u << 4, GT_LIN = 1u << 5,
  GT_DIFF = 1u << 6, GT_COMMIT = 1u << 7, GT_DEC3 = 1u << 8,
  GT_ONE = 1u << 9
};

static int gt_layout_row(GtPlonk *p, uint32_t row, unsigned selectors,
                         int64_t weight, int64_t bias) {
  uint32_t col;
  for (col = 0u; col < GT_PROOF_FIXED; col++) {
    int64_t expected;
    Fe got, want;
    if (col < GT_COL_Q_W)
      expected = (selectors >> col) & 1u;
    else if (col == GT_COL_Q_W)
      expected = weight;
    else if (col == GT_COL_Q_C)
      expected = bias;
    else
      expected = row < GT_PROOF_TABLE_ROWS ? row : 0u;
    got = gt_cell(p, 1u, col, row);
    want = gt_fe_signed(expected);
    if (!fr_eq(&got, &want))
      return gt_fail(p->err, col == GT_COL_Q_W || col == GT_COL_Q_C ? "GOV_SCORER" : "GOV_PROOF",
                     "plonkish: unexpected fixed column %u at row %u", (unsigned)col, (unsigned)row);
  }
  return 1;
}

#define GT_ADVICE(col, row) ((GtWire){0u, col, row})
#define GT_PUBLIC(row) ((GtWire){2u, 0u, row})

static int gt_layout_score(GtLayout *layout, const GtScorerAsset *s, uint32_t slot,
                           uint32_t base) {
  GtPlonk *p = layout->plonk;
  uint32_t stride = s->d_in + 3u;
  uint32_t output = base + s->h * stride;
  uint32_t h, d;
  for (h = 0u; h < s->h; h++) {
    uint32_t start = base + h * stride;
    uint32_t relu = start + s->d_in;
    for (d = 0u; d < s->d_in; d++) {
      if (!gt_layout_row(p, start + d, GT_ACC | (d == 0u ? GT_INIT : 0u),
                         s->w1[h][d], d == 0u ? s->b1[h] : 0) ||
          !gt_layout_copy(layout, GT_ADVICE(1u, start + d), GT_PUBLIC(slot * s->d_in + d)))
        return 0;
    }
    if (!gt_layout_row(p, relu, GT_RELU, 0, 0) ||
        !gt_layout_row(p, relu + 1u, GT_DEC2, 0, 0) ||
        !gt_layout_row(p, relu + 2u, GT_DEC2, 0, 0) ||
        !gt_layout_copy(layout, GT_ADVICE(2u, relu + 1u), GT_ADVICE(1u, relu)) ||
        !gt_layout_copy(layout, GT_ADVICE(2u, relu + 2u), GT_ADVICE(2u, relu)))
      return 0;
  }
  for (h = 0u; h < s->h; h++) {
    if (!gt_layout_row(p, output + h, GT_ACC | (h == 0u ? GT_INIT : 0u),
                       s->w2[h], h == 0u ? s->b2 : 0) ||
        !gt_layout_copy(layout, GT_ADVICE(1u, output + h), GT_ADVICE(1u, base + h * stride + s->d_in)))
      return 0;
  }
  return gt_layout_row(p, output + s->h, 0u, 0, 0);
}

static int gt_layout_accumulator(GtLayout *layout, uint32_t row, uint32_t slot,
                                 uint32_t stride, uint32_t weight, GtWire input) {
  return gt_layout_row(layout->plonk, row, GT_LIN | (slot == 0u ? GT_INIT : 0u), weight, 0) &&
         gt_layout_copy(layout, GT_ADVICE(1u, row), input) &&
         (slot == 0u || gt_layout_copy(layout, GT_ADVICE(0u, row), GT_ADVICE(2u, row - stride)));
}

static int gt_check_layout(GtPlonk *p, const GtJNode *copies, const GtScorerAsset *s,
                           uint32_t pop) {
  uint32_t score_rows = s->h * (s->d_in + 4u) + 1u;
  uint32_t stride = score_rows + 9u;
  uint32_t tail = pop * stride;
  uint32_t valid = pop * s->d_in;
  uint32_t winner = valid + pop;
  uint32_t score = winner + 1u;
  uint32_t floor = winner + 2u;
  uint32_t commit = winner + 3u;
  uint32_t i;
  GtLayout layout = {p, copies, 0u};

  if (copies == NULL || copies->kind != GT_J_ARR)
    return gt_fail(p->err, "GOV_PROOF", "plonkish: copies missing or not an array");
  for (i = 0u; i < pop; i++) {
    uint32_t base = i * stride;
    uint32_t pick = base + score_rows;
    uint32_t sum_score = pick + 1u, sum_pick = pick + 2u, sum_index = pick + 3u;
    uint32_t diff = pick + 4u, gate = pick + 5u, limbs = pick + 6u;
    uint32_t pick_valid = pick + 7u, sum_valid = pick + 8u;
    if (!gt_layout_score(&layout, s, i, base) ||
        !gt_layout_row(p, pick, GT_MUL_BIT, 0, 0) ||
        !gt_layout_copy(&layout, GT_ADVICE(1u, pick), GT_ADVICE(0u, pick - 1u)) ||
        !gt_layout_accumulator(&layout, sum_score, i, stride, 1u, GT_ADVICE(2u, pick)) ||
        !gt_layout_accumulator(&layout, sum_pick, i, stride, 1u, GT_ADVICE(0u, pick)) ||
        !gt_layout_accumulator(&layout, sum_index, i, stride, i, GT_ADVICE(0u, pick)) ||
        !gt_layout_row(p, diff, GT_DIFF, 0, 1) ||
        !gt_layout_copy(&layout, GT_ADVICE(0u, diff), GT_PUBLIC(score)) ||
        !gt_layout_copy(&layout, GT_ADVICE(1u, diff), GT_ADVICE(0u, pick - 1u)) ||
        !gt_layout_copy(&layout, GT_ADVICE(2u, diff), GT_ADVICE(2u, sum_pick)) ||
        !gt_layout_row(p, gate, GT_COMMIT, 0, 0) ||
        !gt_layout_copy(&layout, GT_ADVICE(1u, gate), GT_PUBLIC(valid + i)) ||
        !gt_layout_row(p, limbs, GT_DEC3, 0, 0) ||
        !gt_layout_row(p, pick_valid, GT_MUL_BIT, 0, 0) ||
        !gt_layout_copy(&layout, GT_ADVICE(0u, pick_valid), GT_ADVICE(0u, pick)) ||
        !gt_layout_copy(&layout, GT_ADVICE(1u, pick_valid), GT_PUBLIC(valid + i)) ||
        !gt_layout_accumulator(&layout, sum_valid, i, stride, 1u, GT_ADVICE(2u, pick_valid)))
      return 0;
  }

  if (!gt_layout_row(p, tail, GT_ONE, 0, 0) ||
      !gt_layout_copy(&layout, GT_ADVICE(0u, tail), GT_ADVICE(2u, tail - 7u)) ||
      !gt_layout_row(p, tail + 1u, GT_ONE, 0, 0) ||
      !gt_layout_copy(&layout, GT_ADVICE(0u, tail + 1u), GT_ADVICE(2u, tail - 1u)) ||
      !gt_layout_copy(&layout, GT_ADVICE(0u, tail + 1u), GT_PUBLIC(commit)) ||
      !gt_layout_row(p, tail + 2u, GT_DIFF, 0, 1) ||
      !gt_layout_copy(&layout, GT_ADVICE(0u, tail + 2u), GT_PUBLIC(score)) ||
      !gt_layout_copy(&layout, GT_ADVICE(1u, tail + 2u), GT_PUBLIC(floor)) ||
      !gt_layout_copy(&layout, GT_ADVICE(2u, tail + 2u), GT_ADVICE(0u, tail)) ||
      !gt_layout_row(p, tail + 3u, GT_COMMIT, 0, 0) ||
      !gt_layout_copy(&layout, GT_ADVICE(1u, tail + 3u), GT_PUBLIC(commit)) ||
      !gt_layout_row(p, tail + 4u, GT_DEC3, 0, 0) ||
      !gt_layout_copy(&layout, GT_ADVICE(2u, tail - 8u), GT_PUBLIC(score)) ||
      !gt_layout_copy(&layout, GT_ADVICE(2u, tail - 6u), GT_PUBLIC(winner)))
    return 0;
  if (layout.next_copy != copies->count)
    return gt_fail(p->err, "GOV_PROOF", "plonkish: extra governance copies");
  for (i = tail + 5u; i < p->rows; i++) {
    if (!gt_layout_row(p, i, 0u, 0, 0))
      return 0;
  }
  return 1;
}

#undef GT_ADVICE
#undef GT_PUBLIC

/* Run the C regression checks against a compiled fixture's parsed circuit. */
static int gt_test_layout(GtPlonk *p, const GtJNode *c, const GtScorerAsset *scorer,
                          uint32_t pop) {
  const GtJNode *gates = gt_jget(c, "gates");
  const GtJNode *lookups = gt_jget(c, "lookups");
  const GtJNode *copies = gt_jget(c, "copies");
  const GtJNode empty = {.kind = GT_J_ARR};
  GtErr expected = {0};
  GtPlonk test = *p;
  Fe selector = p->cols[1][0].vals[0];
  int accepted;

  if (gt_check_equations(p->arena, &expected, &empty, lookups))
    return gt_fail(p->err, "GOV_PROOF", "layout test accepted missing gates");
  memset(&expected, 0, sizeof expected);
  if (gt_check_equations(p->arena, &expected, gates, &empty))
    return gt_fail(p->err, "GOV_PROOF", "layout test accepted missing lookups");
  memset(&expected, 0, sizeof expected);
  test.err = &expected;
  if (gt_check_layout(&test, &empty, scorer, pop))
    return gt_fail(p->err, "GOV_PROOF", "layout test accepted missing copies");
  memset(&expected, 0, sizeof expected);
  p->cols[1][0].vals[0] = gt_fe_signed(0);
  accepted = gt_check_layout(&test, copies, scorer, pop);
  p->cols[1][0].vals[0] = selector;
  if (accepted)
    return gt_fail(p->err, "GOV_PROOF", "layout test accepted a disabled selector");
  return 1;
}

/* ---- Single notary-gov v1 bundle verification ---- */

static int gt_verify_bundle(const GtModelAsset *model, const GtScorerAsset *scorer,
                            const char *l1, size_t l1_len,
                            const char *l2, size_t l2_len,
                            const char *l3, size_t l3_len,
                            const char *raw_start, size_t raw_len,
                            int check_layout, GtErr *err) {
  static const char *const TOP_KEYS[13] = {
    "notary-gov", "name", "model", "scorer", "mem", "seed",
    "pop", "gens", "floor", "trace", "winner", "proof", "plonkish"
  };
  static const char *const MODEL_KEYS[3] = {"sha256", "bytes", "max_tok"};
  static const char *const SCORER_KEYS[3] = {"sha256", "d_in", "h"};
  static const char *const MEM_KEYS[6] = {"model", "infer", "pop", "scorer", "peak", "max"};
  static const char *const TRACE_KEYS[4] = {"gen", "elite", "score", "digest"};
  static const char *const WIN_KEYS[4] = {"index", "score", "name", "src"};
  static const char *const PROOF_KEYS[3] = {"k", "rows", "public_count"};
  static const char *const PK_TOP_KEYS[3] = {"notary-plonkish", "field", "circuits"};
  static const char *const PK_ENT_KEYS[2] = {"circuit", "witness"};
  static const char *const PK_CIR_KEYS[12] = {
    "name", "field", "k", "rows", "advice", "fixed", "instance",
    "gates", "lookups", "copies", "fixed_values", "public"
  };
  static const char *const PK_WIT_KEYS[3] = {"name", "advice", "instance"};

  Arena arena;
  GtJParser jp;
  GtJNode *root;
  uint64_t ver_u = 0u, m_bytes = 0u, max_tok = 0u, sc_din = 0u, sc_h = 0u;
  uint64_t pop = 0u, gens = 0u;
  uint64_t mem_model = 0u, mem_infer = 0u, mem_pop = 0u, mem_scorer = 0u, mem_peak = 0u, mem_max = 0u;
  uint64_t w_infer, w_pop, w_peak;
  uint64_t win_idx = 0u, pf_k = 0u, pf_rows = 0u, pf_pub = 0u;
  int64_t floor_i = 0LL, win_score = 0LL;
  uint64_t last_elite = 0u;
  int64_t last_score = 0LL;
  const char *bname = NULL; size_t bname_len = 0u;
  const char *m_sha = NULL; size_t m_sha_len = 0u;
  const char *sc_sha = NULL; size_t sc_sha_len = 0u;
  const char *seed_s = NULL; size_t seed_len = 0u;
  const char *wname_hex = NULL; size_t wname_hex_len = 0u;
  const char *wsrc_hex = NULL; size_t wsrc_hex_len = 0u;
  unsigned char wname_bytes[GT_NAME_MAX];
  unsigned char wsrc_bytes[GT_SRC_MAX];
  size_t wname_len = 0u, wsrc_len = 0u;
  int8_t x_win[GT_DIN_MAX];
  int64_t recomputed_score;
  const GtJNode *mod_n, *sc_n, *mem_n, *trace_n, *win_n, *pf_n, *pk_n;
  uint32_t raw_rows, want_used, want_k, want_pub;
  int ok = 0;
  size_t i;

  /* 1. Strict 3-line framing checks. */
  if (l1_len < 12u || memcmp(l1 + l1_len - 12u, ",\"plonkish\":", 12u) != 0)
    return gt_fail(err, "GOV_PROOF", "bundle line 1 must end with ,\"plonkish\":");
  if (l2_len < 21u || memcmp(l2, "{\"notary-plonkish\":1,", 21u) != 0)
    return gt_fail(err, "GOV_PROOF", "bundle line 2 must start with {\"notary-plonkish\":1,");
  if (l3_len != 1u || l3[0] != '}')
    return gt_fail(err, "GOV_PROOF", "bundle line 3 must be exact '}'");

  /* 2. Strict JSON parse over the 3-line bundle. */
  arena_init(&arena, GT_ARENA_LIMIT);
  jp.src = raw_start;
  jp.len = raw_len;
  jp.pos = 0u;
  jp.arena = &arena;
  jp.err = err;
  root = gt_parse_val(&jp, 0u);
  if (root == NULL)
    goto done;
  gt_skip_ws(&jp);
  if (jp.pos != jp.len) {
    gt_fail(err, "GOV_PROOF", "json: trailing tokens after bundle");
    goto done;
  }

  /* 3. Top-level schema & version. */
  if (!gt_want_keys(err, "GOV_PROOF", "bundle", root, TOP_KEYS, 13u))
    goto done;
  if (!gt_want_u64(err, "GOV_PROOF", "bundle", root, "notary-gov", &ver_u) || ver_u != 1ULL) {
    gt_fail(err, "GOV_PROOF", "bundle.notary-gov must be 1");
    goto done;
  }
  if (!gt_want_str(err, "GOV_PROOF", "bundle", root, "name", &bname, &bname_len) ||
      bname_len == 0u || bname_len > GT_NAME_MAX) {
    gt_fail(err, "GOV_PROOF", "bundle.name must be 1..255 bytes");
    goto done;
  }
  for (i = 0u; i < bname_len; i++) {
    unsigned char ch = (unsigned char)bname[i];
    if (ch < 0x21u || ch > 0x7eu) {
      gt_fail(err, "GOV_PROOF", "bundle.name contains invalid character");
      goto done;
    }
  }

  /* 4. Model metadata vs --model asset. */
  mod_n = gt_jget(root, "model");
  if (!gt_want_keys(err, "GOV_PROOF", "bundle.model", mod_n, MODEL_KEYS, 3u))
    goto done;
  if (!gt_want_u64(err, "GOV_MODEL_SIZE", "bundle.model", mod_n, "bytes", &m_bytes) ||
      m_bytes == 0u || m_bytes > GT_MODEL_BYTES_MAX || m_bytes != model->bytes) {
    gt_fail(err, "GOV_MODEL_SIZE", "bundle model.bytes %llu does not match --model size %llu",
            (unsigned long long)m_bytes, (unsigned long long)model->bytes);
    goto done;
  }
  if (!gt_want_str(err, "GOV_MODEL_FMT", "bundle.model", mod_n, "sha256", &m_sha, &m_sha_len) ||
      !gt_is_hex64(m_sha, m_sha_len) || strcmp(m_sha, model->sha256_hex) != 0) {
    gt_fail(err, "GOV_MODEL_FMT", "bundle model.sha256 does not match --model file");
    goto done;
  }
  if (!gt_want_u64(err, "GOV_LIMIT", "bundle.model", mod_n, "max_tok", &max_tok) ||
      max_tok < 1u || max_tok > GT_MAX_TOKENS) {
    gt_fail(err, "GOV_LIMIT", "bundle model.max_tok %llu out of range 1..%u",
            (unsigned long long)max_tok, (unsigned)GT_MAX_TOKENS);
    goto done;
  }

  /* 5. Scorer metadata vs --scorer asset. */
  sc_n = gt_jget(root, "scorer");
  if (!gt_want_keys(err, "GOV_PROOF", "bundle.scorer", sc_n, SCORER_KEYS, 3u))
    goto done;
  if (!gt_want_str(err, "GOV_SCORER", "bundle.scorer", sc_n, "sha256", &sc_sha, &sc_sha_len) ||
      !gt_is_hex64(sc_sha, sc_sha_len) || strcmp(sc_sha, scorer->sha256_hex) != 0) {
    gt_fail(err, "GOV_SCORER", "bundle scorer.sha256 does not match --scorer file");
    goto done;
  }
  if (!gt_want_u64(err, "GOV_SCORER", "bundle.scorer", sc_n, "d_in", &sc_din) ||
      !gt_want_u64(err, "GOV_SCORER", "bundle.scorer", sc_n, "h", &sc_h) ||
      sc_din != (uint64_t)scorer->d_in || sc_h != (uint64_t)scorer->h) {
    gt_fail(err, "GOV_SCORER", "bundle scorer dims %llux%llu do not match --scorer %ux%u",
            (unsigned long long)sc_din, (unsigned long long)sc_h,
            (unsigned)scorer->d_in, (unsigned)scorer->h);
    goto done;
  }

  /* 6. GA static E-9 bounds: pop, gens. */
  if (!gt_want_u64(err, "GOV_LIMIT", "bundle", root, "pop", &pop) ||
      pop < 1u || pop > GT_POP_MAX) {
    gt_fail(err, "GOV_LIMIT", "bundle pop %llu out of range 1..%u",
            (unsigned long long)pop, (unsigned)GT_POP_MAX);
    goto done;
  }
  if (!gt_want_u64(err, "GOV_LIMIT", "bundle", root, "gens", &gens) ||
      gens < 1u || gens > GT_GENS_MAX) {
    gt_fail(err, "GOV_LIMIT", "bundle gens %llu out of range 1..%u",
            (unsigned long long)gens, (unsigned)GT_GENS_MAX);
    goto done;
  }

  /* 7. Static E-8 peak memory proof summary. */
  mem_n = gt_jget(root, "mem");
  if (!gt_want_keys(err, "GOV_PROOF", "bundle.mem", mem_n, MEM_KEYS, 6u))
    goto done;
  if (!gt_want_u64(err, "GOV_MEM", "bundle.mem", mem_n, "model", &mem_model) ||
      !gt_want_u64(err, "GOV_MEM", "bundle.mem", mem_n, "infer", &mem_infer) ||
      !gt_want_u64(err, "GOV_MEM", "bundle.mem", mem_n, "pop", &mem_pop) ||
      !gt_want_u64(err, "GOV_MEM", "bundle.mem", mem_n, "scorer", &mem_scorer) ||
      !gt_want_u64(err, "GOV_MEM", "bundle.mem", mem_n, "peak", &mem_peak) ||
      !gt_want_u64(err, "GOV_MEM", "bundle.mem", mem_n, "max", &mem_max))
    goto done;

  w_infer = GT_INFER_FIXED_BYTES + (GT_CTX_BASE + max_tok) * GT_INFER_TOKEN_BYTES;
  w_pop = pop * GT_GENOME_SLOT_BYTES;
  w_peak = m_bytes + w_infer + w_pop + GT_SCORER_SCRATCH_BYTES;
  if (mem_model != m_bytes || mem_infer != w_infer || mem_pop != w_pop ||
      mem_scorer != GT_SCORER_SCRATCH_BYTES || mem_max != GT_PEAK_MEM_MAX ||
      mem_peak != w_peak || w_peak > GT_PEAK_MEM_MAX) {
    gt_fail(err, "GOV_MEM", "E-8 peak memory mismatch or exceeds %llu bytes (got %llu, want %llu)",
            (unsigned long long)GT_PEAK_MEM_MAX,
            (unsigned long long)mem_peak, (unsigned long long)w_peak);
    goto done;
  }

  /* 8. Seed and floor bounds. */
  if (!gt_want_str(err, "GOV_PROOF", "bundle", root, "seed", &seed_s, &seed_len) ||
      !gt_is_hex64(seed_s, seed_len)) {
    gt_fail(err, "GOV_PROOF", "bundle.seed must be 64 lowercase hex digits");
    goto done;
  }
  if (!gt_want_i64(err, "GOV_PROOF", "bundle", root, "floor", &floor_i) ||
      floor_i > GT_FLOOR_MAX || floor_i < -GT_FLOOR_MAX) {
    gt_fail(err, "GOV_PROOF", "bundle.floor out of range [-2^34, 2^34]");
    goto done;
  }

  /* 9. Trace records. */
  trace_n = gt_jget(root, "trace");
  if (trace_n == NULL || trace_n->kind != GT_J_ARR || trace_n->count != (size_t)gens) {
    gt_fail(err, "GOV_LIMIT", "bundle.trace length does not match gens %llu",
            (unsigned long long)gens);
    goto done;
  }
  for (i = 0u; i < trace_n->count; i++) {
    const GtJNode *tr = trace_n->items[i];
    uint64_t tr_gen = 0u, tr_elite = 0u;
    int64_t tr_score = 0LL;
    const char *tr_dig = NULL; size_t tr_dig_len = 0u;
    if (!gt_want_keys(err, "GOV_PROOF", "bundle.trace", tr, TRACE_KEYS, 4u))
      goto done;
    if (!gt_want_u64(err, "GOV_LIMIT", "bundle.trace", tr, "gen", &tr_gen) || tr_gen != (uint64_t)i) {
      gt_fail(err, "GOV_LIMIT", "bundle.trace[%u].gen mismatch", (unsigned)i);
      goto done;
    }
    if (!gt_want_u64(err, "GOV_LIMIT", "bundle.trace", tr, "elite", &tr_elite) || tr_elite >= pop) {
      gt_fail(err, "GOV_LIMIT", "bundle.trace[%u].elite out of range", (unsigned)i);
      goto done;
    }
    if (!gt_want_i64(err, "GOV_PROOF", "bundle.trace", tr, "score", &tr_score) ||
        tr_score > GT_FLOOR_MAX || tr_score < -GT_FLOOR_MAX) {
      gt_fail(err, "GOV_PROOF", "bundle.trace[%u].score out of range", (unsigned)i);
      goto done;
    }
    if (!gt_want_str(err, "GOV_PROOF", "bundle.trace", tr, "digest", &tr_dig, &tr_dig_len) ||
        !gt_is_hex64(tr_dig, tr_dig_len)) {
      gt_fail(err, "GOV_PROOF", "bundle.trace[%u].digest invalid hex", (unsigned)i);
      goto done;
    }
    last_elite = tr_elite;
    last_score = tr_score;
  }

  /* 10. Winner fields, independent scorer recomputation, and commit gate. */
  win_n = gt_jget(root, "winner");
  if (!gt_want_keys(err, "GOV_PROOF", "bundle.winner", win_n, WIN_KEYS, 4u))
    goto done;
  if (!gt_want_u64(err, "GOV_LIMIT", "bundle.winner", win_n, "index", &win_idx) || win_idx >= pop) {
    gt_fail(err, "GOV_LIMIT", "bundle.winner.index %llu out of range 0..%llu",
            (unsigned long long)win_idx, (unsigned long long)(pop - 1u));
    goto done;
  }
  if (!gt_want_i64(err, "GOV_PROOF", "bundle.winner", win_n, "score", &win_score) ||
      win_score > GT_FLOOR_MAX || win_score < -GT_FLOOR_MAX) {
    gt_fail(err, "GOV_PROOF", "bundle.winner.score out of range");
    goto done;
  }
  if (!gt_want_str(err, "GOV_LIMIT", "bundle.winner", win_n, "name", &wname_hex, &wname_hex_len) ||
      !gt_decode_hex(wname_hex, wname_hex_len, wname_bytes, GT_NAME_MAX, &wname_len) ||
      wname_len == 0u) {
    gt_fail(err, "GOV_LIMIT", "bundle.winner.name must be 1..255 bytes of lowercase hex");
    goto done;
  }
  if (!gt_want_str(err, "GOV_LIMIT", "bundle.winner", win_n, "src", &wsrc_hex, &wsrc_hex_len) ||
      !gt_decode_hex(wsrc_hex, wsrc_hex_len, wsrc_bytes, GT_SRC_MAX, &wsrc_len)) {
    gt_fail(err, "GOV_LIMIT", "bundle.winner.src must be 0..4096 bytes of lowercase hex");
    goto done;
  }

  gt_features(wname_bytes, wname_len, wsrc_bytes, wsrc_len, scorer->d_in, x_win);
  recomputed_score = gt_eval_scorer(scorer, x_win);
  if (recomputed_score != win_score) {
    gt_fail(err, "GOV_SCORER", "winner score %lld does not match recomputed scorer value %lld",
            (long long)win_score, (long long)recomputed_score);
    goto done;
  }
  if (last_elite != win_idx || last_score != win_score) {
    gt_fail(err, "GOV_AMEND", "final trace elite (%llu, %lld) does not match winner (%llu, %lld)",
            (unsigned long long)last_elite, (long long)last_score,
            (unsigned long long)win_idx, (long long)win_score);
    goto done;
  }
  if (win_score < floor_i) {
    gt_fail(err, "GOV_AMEND", "winner score %lld is below floor %lld",
            (long long)win_score, (long long)floor_i);
    goto done;
  }

  /* 11. Proof metadata vs static PLONKish bound. */
  pf_n = gt_jget(root, "proof");
  if (!gt_want_keys(err, "GOV_PROOF", "bundle.proof", pf_n, PROOF_KEYS, 3u))
    goto done;
  if (!gt_want_u64(err, "GOV_PROOF", "bundle.proof", pf_n, "k", &pf_k) ||
      !gt_want_u64(err, "GOV_PROOF", "bundle.proof", pf_n, "rows", &pf_rows) ||
      !gt_want_u64(err, "GOV_PROOF", "bundle.proof", pf_n, "public_count", &pf_pub))
    goto done;

  raw_rows = (uint32_t)pop * (scorer->h * (scorer->d_in + 4u) + 10u) + 5u;
  if (raw_rows == 0u || raw_rows > GT_PROOF_ROWS_MAX) {
    gt_fail(err, "GOV_PROOF", "static proof rows %u exceeds k<=16 bound %u",
            (unsigned)raw_rows, (unsigned)GT_PROOF_ROWS_MAX);
    goto done;
  }
  want_used = raw_rows < GT_PROOF_TABLE_ROWS ? GT_PROOF_TABLE_ROWS : raw_rows;
  want_k = GT_PROOF_K_MIN;
  while (want_k < GT_PROOF_K_MAX && want_used + GT_PROOF_BLINDING > (1u << want_k))
    want_k++;
  want_pub = (uint32_t)pop * scorer->d_in + (uint32_t)pop + 4u;
  if (pf_k != (uint64_t)want_k || pf_rows != (uint64_t)want_used || pf_pub != (uint64_t)want_pub) {
    gt_fail(err, "GOV_PROOF", "proof header (k=%llu, rows=%llu, pub=%llu) != expected (%u, %u, %u)",
            (unsigned long long)pf_k, (unsigned long long)pf_rows, (unsigned long long)pf_pub,
            (unsigned)want_k, (unsigned)want_used, (unsigned)want_pub);
    goto done;
  }

  /* 12. Independent BN254 Fr PLONKish verification and cross-binding. */
  pk_n = gt_jget(root, "plonkish");
  if (!gt_want_keys(err, "GOV_PROOF", "bundle.plonkish", pk_n, PK_TOP_KEYS, 3u))
    goto done;
  {
    uint64_t pk_ver = 0u;
    const char *pk_field = NULL; size_t pk_field_len = 0u;
    const GtJNode *cirs, *ent, *c, *w;
    const char *cname = NULL; size_t cname_len = 0u;
    const char *wname = NULL; size_t wname_len2 = 0u;
    const char *cfield = NULL; size_t cfield_len = 0u;
    uint64_t ck = 0u, crows = 0u, cadv = 0u, cfix = 0u, cins = 0u, cpub = 0u;
    GtPlonk pl;
    uint32_t headroom, j;
    uint8_t used_table[GT_COLS_MAX];
    char want_cname[GT_NAME_MAX + 5u];

    if (!gt_want_u64(err, "GOV_PROOF", "plonkish", pk_n, "notary-plonkish", &pk_ver) || pk_ver != 1ULL) {
      gt_fail(err, "GOV_PROOF", "plonkish.notary-plonkish must be 1");
      goto done;
    }
    if (!gt_want_str(err, "GOV_PROOF", "plonkish", pk_n, "field", &pk_field, &pk_field_len) ||
        strcmp(pk_field, "bn254-fr") != 0) {
      gt_fail(err, "GOV_PROOF", "plonkish.field must be bn254-fr");
      goto done;
    }
    cirs = gt_jget(pk_n, "circuits");
    if (cirs == NULL || cirs->kind != GT_J_ARR || cirs->count != 1u) {
      gt_fail(err, "GOV_PROOF", "plonkish.circuits must have exactly 1 entry");
      goto done;
    }
    ent = cirs->items[0];
    if (!gt_want_keys(err, "GOV_PROOF", "plonkish.circuits[0]", ent, PK_ENT_KEYS, 2u))
      goto done;
    c = gt_jget(ent, "circuit");
    w = gt_jget(ent, "witness");
    if (!gt_want_keys(err, "GOV_PROOF", "plonkish.circuit", c, PK_CIR_KEYS, 12u) ||
        !gt_want_keys(err, "GOV_PROOF", "plonkish.witness", w, PK_WIT_KEYS, 3u))
      goto done;

    memcpy(want_cname, "gov.", 4u);
    memcpy(want_cname + 4u, bname, bname_len + 1u);
    if (!gt_want_str(err, "GOV_PROOF", "plonkish.circuit", c, "name", &cname, &cname_len) ||
        !gt_want_str(err, "GOV_PROOF", "plonkish.witness", w, "name", &wname, &wname_len2) ||
        strcmp(cname, want_cname) != 0 || strcmp(wname, want_cname) != 0) {
      gt_fail(err, "GOV_PROOF", "plonkish circuit/witness name must be '%s'", want_cname);
      goto done;
    }
    if (!gt_want_str(err, "GOV_PROOF", "plonkish.circuit", c, "field", &cfield, &cfield_len) ||
        strcmp(cfield, "bn254-fr") != 0) {
      gt_fail(err, "GOV_PROOF", "plonkish circuit field must be bn254-fr");
      goto done;
    }
    if (!gt_want_u64(err, "GOV_PROOF", "plonkish.circuit", c, "k", &ck) ||
        !gt_want_u64(err, "GOV_PROOF", "plonkish.circuit", c, "rows", &crows) ||
        !gt_want_u64(err, "GOV_PROOF", "plonkish.circuit", c, "advice", &cadv) ||
        !gt_want_u64(err, "GOV_PROOF", "plonkish.circuit", c, "fixed", &cfix) ||
        !gt_want_u64(err, "GOV_PROOF", "plonkish.circuit", c, "instance", &cins) ||
        !gt_want_u64(err, "GOV_PROOF", "plonkish.circuit", c, "public", &cpub))
      goto done;
    if (ck != pf_k || crows != pf_rows || cadv != GT_PROOF_ADVICE ||
        cfix != GT_PROOF_FIXED || cins != GT_PROOF_INSTANCE || cpub != pf_pub) {
      gt_fail(err, "GOV_PROOF", "plonkish circuit dimensions do not match proof header");
      goto done;
    }

    memset(&pl, 0, sizeof pl);
    pl.arena = &arena;
    pl.err = err;
    pl.n = 1u << (unsigned)ck;
    pl.rows = (uint32_t)crows;
    pl.counts[0] = (uint32_t)cadv;
    pl.counts[1] = (uint32_t)cfix;
    pl.counts[2] = (uint32_t)cins;
    headroom = pl.n - GT_PROOF_BLINDING;

    if (!gt_read_cols(&pl, gt_jget(c, "fixed_values"), "fixed_values", pl.counts[1], pl.rows, pl.rows, &pl.cols[1]) ||
        !gt_read_cols(&pl, gt_jget(w, "advice"), "advice", pl.counts[0], pl.rows, pl.rows, &pl.cols[0]) ||
        !gt_read_cols(&pl, gt_jget(w, "instance"), "instance", pl.counts[2], 0u, headroom, &pl.cols[2]))
      goto done;
    if (pl.cols[2][0].len != (uint32_t)cpub) {
      gt_fail(err, "GOV_PROOF", "plonkish witness instance[0] length mismatch");
      goto done;
    }

    /* Cross-check public values against header, commit gate, and recomputed winner features. */
    {
      const Fe *pub = pl.cols[2][0].vals;
      uint32_t pub_v0 = (uint32_t)pop * scorer->d_in;
      uint32_t pub_w = pub_v0 + (uint32_t)pop;
      uint32_t pub_s = pub_w + 1u;
      uint32_t pub_fl = pub_s + 1u;
      uint32_t pub_ok = pub_fl + 1u;
      Fe fe_one = gt_fe_signed(1LL);
      Fe fe_zero = gt_fe_signed(0LL);
      Fe fe_w = gt_fe_signed((int64_t)win_idx);
      Fe fe_s = gt_fe_signed(win_score);
      Fe fe_fl = gt_fe_signed(floor_i);

      if (!fr_eq(&pub[pub_ok], &fe_one)) {
        gt_fail(err, "GOV_AMEND", "plonkish public r4_ok is not 1");
        goto done;
      }
      if (!fr_eq(&pub[pub_v0 + (uint32_t)win_idx], &fe_one)) {
        gt_fail(err, "GOV_AMEND", "plonkish public valid[winner] is not 1");
        goto done;
      }
      for (j = 0u; j < (uint32_t)pop; j++) {
        if (!fr_eq(&pub[pub_v0 + j], &fe_one) && !fr_eq(&pub[pub_v0 + j], &fe_zero)) {
          gt_fail(err, "GOV_PROOF", "plonkish: public valid[%u] is not boolean", (unsigned)j);
          goto done;
        }
      }
      for (j = 0u; j < pub_v0; j++) {
        Fe clipped = gt_fe_signed((int64_t)(pub[j].w[0] & 127u));
        if (!fr_eq(&pub[j], &clipped)) {
          gt_fail(err, "GOV_PROOF", "plonkish: public feature %u is outside 0..127", (unsigned)j);
          goto done;
        }
      }
      if (!fr_eq(&pub[pub_w], &fe_w) || !fr_eq(&pub[pub_s], &fe_s) || !fr_eq(&pub[pub_fl], &fe_fl)) {
        gt_fail(err, "GOV_PROOF", "plonkish public winner/score/floor mismatch with bundle header");
        goto done;
      }
      for (j = 0u; j < scorer->d_in; j++) {
        Fe fe_x = gt_fe_signed((int64_t)x_win[j]);
        if (!fr_eq(&pub[(uint32_t)win_idx * scorer->d_in + j], &fe_x)) {
          gt_fail(err, "GOV_SCORER", "plonkish public feature %u for winner does not match winner genome",
                  (unsigned)j);
          goto done;
        }
      }
    }

    if (!gt_check_equations(&arena, err, gt_jget(c, "gates"), gt_jget(c, "lookups")) ||
        !gt_check_layout(&pl, gt_jget(c, "copies"), scorer, (uint32_t)pop))
      goto done;

    /* Evaluate the checked v1 equations over the supplied witness. */
    if (!gt_check_gates(&pl, gt_jget(c, "gates")))
      goto done;
    memset(used_table, 0, sizeof used_table);
    if (!gt_check_lookups(&pl, gt_jget(c, "lookups"), used_table))
      goto done;
    if (check_layout && !gt_test_layout(&pl, c, scorer, (uint32_t)pop))
      goto done;
  }

  ok = 1;
done:
  arena_release(&arena);
  return ok;
}

/* ---- Main CLI driver ---- */

int main(int argc, char **argv) {
  const char *model_path = NULL;
  const char *scorer_path = NULL;
  const char *bundle_path = NULL;
  GtErr err;
  GtModelAsset model;
  GtScorerAsset scorer;
  uint64_t bsize = 0u;
  unsigned char *bbuf = NULL;
  const char *text;
  size_t pos = 0u;
  size_t bundles = 0u;
  int check_layout = argc > 1 && strcmp(argv[1], "--check-layout") == 0;
  int i;

  memset(&err, 0, sizeof err);

  for (i = 1 + check_layout; i < argc; i++) {
    if (strcmp(argv[i], "--model") == 0) {
      if (model_path != NULL || i + 1 >= argc || argv[i + 1][0] == '\0') {
        gt_usage(&err, "expected single --model PATH");
        goto fail;
      }
      model_path = argv[++i];
    } else if (strcmp(argv[i], "--scorer") == 0) {
      if (scorer_path != NULL || i + 1 >= argc || argv[i + 1][0] == '\0') {
        gt_usage(&err, "expected single --scorer PATH");
        goto fail;
      }
      scorer_path = argv[++i];
    } else if (argv[i][0] == '-') {
      gt_usage(&err, "unknown option '%s'", argv[i]);
      goto fail;
    } else {
      if (bundle_path != NULL) {
        gt_usage(&err, "unexpected extra argument '%s'", argv[i]);
        goto fail;
      }
      bundle_path = argv[i];
    }
  }
  if (model_path == NULL || scorer_path == NULL || bundle_path == NULL) {
    gt_usage(&err, "govtool --model PATH --scorer PATH BUNDLE");
    goto fail;
  }

  if (!gt_load_model(model_path, &model, &err))
    goto fail;
  if (!gt_load_scorer(scorer_path, &scorer, &err))
    goto fail;

  if (!gt_file_size(bundle_path, &bsize, &err))
    goto fail;
  if (bsize == 0u || bsize > (uint64_t)GT_BUNDLE_FILE_MAX) {
    gt_fail(&err, "GOV_PROOF", "bundle file size %llu out of range", (unsigned long long)bsize);
    goto fail;
  }
  if (!gt_read_exact(bundle_path, (size_t)bsize, &bbuf, &err))
    goto fail;

  if (memchr(bbuf, '\0', (size_t)bsize) != NULL) {
    gt_fail(&err, "GOV_PROOF", "bundle contains NUL byte");
    goto fail;
  }
  text = (const char *)bbuf;
  if (text[(size_t)bsize - 1u] != '\n') {
    gt_fail(&err, "GOV_PROOF", "bundle must end with newline");
    goto fail;
  }

  while (pos < (size_t)bsize) {
    size_t l1_s, l1_e, l2_s, l2_e, l3_s, l3_e;
    const char *nl;

    l1_s = pos;
    nl = (const char *)memchr(text + pos, '\n', (size_t)bsize - pos);
    if (nl == NULL) {
      gt_fail(&err, "GOV_PROOF", "incomplete bundle line 1");
      goto fail;
    }
    l1_e = (size_t)(nl - text);
    pos = l1_e + 1u;

    if (pos >= (size_t)bsize) {
      gt_fail(&err, "GOV_PROOF", "truncated bundle: missing line 2");
      goto fail;
    }
    l2_s = pos;
    nl = (const char *)memchr(text + pos, '\n', (size_t)bsize - pos);
    if (nl == NULL) {
      gt_fail(&err, "GOV_PROOF", "incomplete bundle line 2");
      goto fail;
    }
    l2_e = (size_t)(nl - text);
    pos = l2_e + 1u;

    if (pos >= (size_t)bsize) {
      gt_fail(&err, "GOV_PROOF", "truncated bundle: missing line 3");
      goto fail;
    }
    l3_s = pos;
    nl = (const char *)memchr(text + pos, '\n', (size_t)bsize - pos);
    if (nl == NULL) {
      gt_fail(&err, "GOV_PROOF", "incomplete bundle line 3");
      goto fail;
    }
    l3_e = (size_t)(nl - text);
    pos = l3_e + 1u;

    if (!gt_verify_bundle(&model, &scorer,
                          text + l1_s, l1_e - l1_s,
                          text + l2_s, l2_e - l2_s,
                          text + l3_s, l3_e - l3_s,
                          text + l1_s, (l3_e + 1u) - l1_s,
                          check_layout, &err))
      goto fail;
    bundles++;
  }

  free(bbuf);
  if (bundles == 0u) {
    gt_fail(&err, "GOV_PROOF", "empty bundle file");
    goto fail;
  }
  printf("ok: %u bundles, %u proofs\n", (unsigned)bundles, (unsigned)bundles);
  return 0;

fail:
  free(bbuf);
  fprintf(stderr, "govtool: %s: %s\n", err.code != NULL ? err.code : "GOV_PROOF", err.msg);
  return err.exit_code != 0 ? err.exit_code : 1;
}

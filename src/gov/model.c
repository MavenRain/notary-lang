/* NMOD v1 fixed-point integer transformer format and inference engine (S9 U2).
 * Pure integer C99, no floating-point types or math library, no 128-bit ints,
 * no negative shifts, no struct-cast decoding. */
#include "gov/model.h"

#include <stdlib.h>
#include <string.h>

const char *nmod_code(NmodStatus st) {
  switch (st) {
  case NMOD_OK:
    return "OK";
  case NMOD_ERR_SIZE:
    return "GOV_MODEL_SIZE";
  case NMOD_ERR_FMT:
    return "GOV_MODEL_FMT";
  case NMOD_ERR_LIMIT:
    return "GOV_LIMIT";
  case NMOD_ERR_MEM:
    return "GOV_MEM";
  case NMOD_ERR_IO:
    return "IO";
  }
  return "GOV_MODEL_FMT";
}

static uint64_t nmod_load_peak_bytes;

uint64_t nmod_last_load_peak(void) {
  return nmod_load_peak_bytes;
}

static uint32_t nmod_rd32(const unsigned char *p) {
  return (uint32_t)p[0] |
         ((uint32_t)p[1] << 8) |
         ((uint32_t)p[2] << 16) |
         ((uint32_t)p[3] << 24);
}

static uint64_t nmod_rd64(const unsigned char *p) {
  return (uint64_t)nmod_rd32(p) | ((uint64_t)nmod_rd32(p + 4u) << 32);
}

static int32_t nmod_rdi32(const unsigned char *p) {
  uint32_t u = nmod_rd32(p);
  int64_t s = u < 0x80000000u ? (int64_t)u : (int64_t)u - 4294967296LL;
  return (int32_t)s;
}

static int8_t nmod_rdi8(unsigned char u) {
  return u < 128u ? (int8_t)u : (int8_t)((int)u - 256);
}

static int32_t nmod_clamp(int64_t v) {
  if (v < -32767LL)
    return -32767;
  if (v > 32767LL)
    return 32767;
  return (int32_t)v;
}

/* floor((v + 2^(k-1)) / 2^k) for k in 1..31, or v when k == 0.
 * Uses unsigned division on magnitude so no negative shift ever occurs. */
static int64_t nmod_rsr(int64_t v, uint32_t k) {
  uint64_t d;
  uint64_t half;
  int64_t num;
  if (k == 0u)
    return v;
  d = 1ULL << k;
  half = 1ULL << (k - 1u);
  num = v + (int64_t)half;
  if (num >= 0LL)
    return (int64_t)((uint64_t)num / d);
  {
    uint64_t mag = (uint64_t)(-(num + 1LL)) + 1ULL;
    uint64_t q = mag / d;
    uint64_t r = mag % d;
    return -(int64_t)(r == 0ULL ? q : q + 1ULL);
  }
}

static int32_t nmod_rescale(int64_t acc, int32_t s, uint32_t quant_shift) {
  return nmod_clamp(nmod_rsr(acc * (int64_t)s, quant_shift));
}

static void nmod_norm(const int32_t *x, int32_t *y, uint32_t dim) {
  uint64_t sum = 0ULL;
  uint32_t i;
  int64_t m;
  for (i = 0u; i < dim; i++) {
    int64_t xi = (int64_t)x[i];
    sum += (uint64_t)(xi < 0LL ? -xi : xi);
  }
  m = (int64_t)(sum / (uint64_t)dim);
  if (m < 1LL)
    m = 1LL;
  for (i = 0u; i < dim; i++)
    y[i] = nmod_clamp(((int64_t)x[i] * 64LL) / m);
}

static void nmod_matvec_rescale(const int8_t *w, const int32_t *b, const int32_t *in,
                                uint32_t rows, uint32_t cols, int32_t scale,
                                uint32_t quant_shift, int32_t *out) {
  uint32_t r;
  uint32_t c;
  for (r = 0u; r < rows; r++) {
    const int8_t *row = w + (size_t)r * (size_t)cols;
    int64_t acc = (int64_t)b[r];
    for (c = 0u; c < cols; c++)
      acc += (int64_t)row[c] * (int64_t)in[c];
    out[r] = nmod_rescale(acc, scale, quant_shift);
  }
}

NmodStatus nmod_validate_header(const unsigned char hdr[NMOD_HEADER_BYTES],
                                uint64_t total_size, NmodHeader *hdr_out) {
  NmodHeader h;
  uint64_t a_bytes;
  uint64_t b_count;
  uint64_t want;
  uint64_t layer_b;

  if (total_size > NMOD_BYTES_MAX)
    return NMOD_ERR_SIZE;
  if (hdr == NULL || total_size < NMOD_HEADER_BYTES)
    return NMOD_ERR_FMT;
  if (hdr[0] != 'N' || hdr[1] != 'M' || hdr[2] != 'O' || hdr[3] != 'D')
    return NMOD_ERR_FMT;

  h.version = nmod_rd32(hdr + 4u);
  if (h.version != NMOD_VERSION)
    return NMOD_ERR_FMT;

  h.dim = nmod_rd32(hdr + 8u);
  h.hidden_dim = nmod_rd32(hdr + 12u);
  h.n_layers = nmod_rd32(hdr + 16u);
  h.n_heads = nmod_rd32(hdr + 20u);
  h.vocab_size = nmod_rd32(hdr + 24u);
  h.seq_len = nmod_rd32(hdr + 28u);
  h.quant_shift = nmod_rd32(hdr + 32u);
  h.expected_bytes = nmod_rd64(hdr + 36u);

  if (h.expected_bytes > NMOD_BYTES_MAX)
    return NMOD_ERR_SIZE;

  if (h.dim < 1u || h.dim > NMOD_DIM_MAX ||
      h.hidden_dim < 1u || h.hidden_dim > NMOD_HIDDEN_MAX ||
      h.n_layers < 1u || h.n_layers > NMOD_LAYERS_MAX ||
      h.n_heads < 1u || h.n_heads > NMOD_HEADS_MAX ||
      (h.dim % h.n_heads) != 0u ||
      h.vocab_size != NMOD_VOCAB_SIZE ||
      h.seq_len < NMOD_SEQ_MIN || h.seq_len > NMOD_SEQ_MAX ||
      h.quant_shift > NMOD_SHIFT_MAX ||
      (uint64_t)h.n_layers * (uint64_t)h.dim > (uint64_t)NMOD_LAYER_DIM_CAP)
    return NMOD_ERR_FMT;

  a_bytes = 512ULL * (uint64_t)h.dim +
            (uint64_t)h.seq_len * (uint64_t)h.dim +
            (uint64_t)h.n_layers * (4ULL * (uint64_t)h.dim * (uint64_t)h.dim +
                                    2ULL * (uint64_t)h.dim * (uint64_t)h.hidden_dim);
  layer_b = 5ULL * (uint64_t)h.dim + (uint64_t)h.hidden_dim + 4ULL;
  b_count = (uint64_t)h.n_layers * layer_b + 256ULL;
  want = (uint64_t)NMOD_HEADER_BYTES + a_bytes + 4ULL * b_count;

  if (h.expected_bytes != want || total_size != want)
    return NMOD_ERR_FMT;

  h.weights_bytes = a_bytes;
  h.biases_count = b_count;
  if (hdr_out != NULL)
    *hdr_out = h;
  return NMOD_OK;
}

NmodStatus nmod_validate(const unsigned char *data, size_t size, NmodHeader *hdr_out) {
  NmodHeader h;
  NmodStatus st;
  uint64_t layer_b;
  uint64_t b_off;
  uint32_t l;
  uint32_t k;

  st = nmod_validate_header(data, (uint64_t)size, &h);
  if (st != NMOD_OK)
    return st;

  layer_b = 5ULL * (uint64_t)h.dim + (uint64_t)h.hidden_dim + 4ULL;
  b_off = (uint64_t)NMOD_HEADER_BYTES + h.weights_bytes;
  for (l = 0u; l < h.n_layers; l++) {
    uint64_t scale_base = b_off + 4ULL * ((uint64_t)l * layer_b + 5ULL * (uint64_t)h.dim + (uint64_t)h.hidden_dim);
    for (k = 0u; k < 4u; k++) {
      int32_t sc = nmod_rdi32(data + (size_t)(scale_base + 4ULL * (uint64_t)k));
      if (sc < NMOD_SCALE_MIN || sc > NMOD_SCALE_MAX)
        return NMOD_ERR_FMT;
    }
  }

  if (hdr_out != NULL)
    *hdr_out = h;
  return NMOD_OK;
}

void nmod_free(NmodModel *m) {
  if (m == NULL)
    return;
  free(m->weights);
  free(m->biases);
  free(m->layers);
  memset(m, 0, sizeof *m);
}

static NmodStatus nmod_wire_and_check_scales(NmodModel *out) {
  NmodHeader h = out->hdr;
  size_t wpos;
  size_t bpos;
  size_t dim = (size_t)h.dim;
  size_t hid = (size_t)h.hidden_dim;
  size_t seq = (size_t)h.seq_len;
  size_t dd = dim * dim;
  size_t dh = dim * hid;
  uint32_t l;

  wpos = 0u;
  out->tok_emb = out->weights + wpos;
  wpos += 256u * dim;
  out->pos_emb = out->weights + wpos;
  wpos += seq * dim;
  for (l = 0u; l < h.n_layers; l++) {
    out->layers[l].wq = out->weights + wpos; wpos += dd;
    out->layers[l].wk = out->weights + wpos; wpos += dd;
    out->layers[l].wv = out->weights + wpos; wpos += dd;
    out->layers[l].wo = out->weights + wpos; wpos += dd;
    out->layers[l].w1 = out->weights + wpos; wpos += dh;
    out->layers[l].w2 = out->weights + wpos; wpos += dh;
  }
  out->w_out = out->weights + wpos;
  wpos += 256u * dim;

  bpos = 0u;
  for (l = 0u; l < h.n_layers; l++) {
    int32_t s_qkv;
    int32_t s_o;
    int32_t s_1;
    int32_t s_2;
    out->layers[l].bq = out->biases + bpos; bpos += dim;
    out->layers[l].bk = out->biases + bpos; bpos += dim;
    out->layers[l].bv = out->biases + bpos; bpos += dim;
    out->layers[l].bo = out->biases + bpos; bpos += dim;
    out->layers[l].b1 = out->biases + bpos; bpos += hid;
    out->layers[l].b2 = out->biases + bpos; bpos += dim;
    s_qkv = out->biases[bpos++];
    s_o = out->biases[bpos++];
    s_1 = out->biases[bpos++];
    s_2 = out->biases[bpos++];
    if (s_qkv < NMOD_SCALE_MIN || s_qkv > NMOD_SCALE_MAX ||
        s_o < NMOD_SCALE_MIN || s_o > NMOD_SCALE_MAX ||
        s_1 < NMOD_SCALE_MIN || s_1 > NMOD_SCALE_MAX ||
        s_2 < NMOD_SCALE_MIN || s_2 > NMOD_SCALE_MAX)
      return NMOD_ERR_FMT;
    out->layers[l].s_qkv = s_qkv;
    out->layers[l].s_o = s_o;
    out->layers[l].s_1 = s_1;
    out->layers[l].s_2 = s_2;
  }
  out->b_out = out->biases + bpos;
  bpos += 256u;

  if ((uint64_t)wpos != h.weights_bytes || (uint64_t)bpos != h.biases_count)
    return NMOD_ERR_FMT;
  return NMOD_OK;
}

NmodStatus nmod_load(const unsigned char *data, size_t size, NmodModel *out) {
  NmodHeader h;
  NmodStatus st;
  size_t i;
  const unsigned char *sec_a;
  const unsigned char *sec_b;

  if (out == NULL)
    return NMOD_ERR_FMT;
  memset(out, 0, sizeof *out);

  st = nmod_validate(data, size, &h);
  if (st != NMOD_OK)
    return st;

  out->hdr = h;
  out->weights = (int8_t *)malloc((size_t)h.weights_bytes);
  out->biases = (int32_t *)malloc((size_t)h.biases_count * sizeof(int32_t));
  out->layers = (NmodLayer *)malloc((size_t)h.n_layers * sizeof(NmodLayer));
  if (out->weights == NULL || out->biases == NULL || out->layers == NULL) {
    nmod_free(out);
    return NMOD_ERR_MEM;
  }

  sec_a = data + NMOD_HEADER_BYTES;
  for (i = 0u; i < (size_t)h.weights_bytes; i++)
    out->weights[i] = nmod_rdi8(sec_a[i]);

  sec_b = sec_a + (size_t)h.weights_bytes;
  for (i = 0u; i < (size_t)h.biases_count; i++)
    out->biases[i] = nmod_rdi32(sec_b + 4u * i);

  st = nmod_wire_and_check_scales(out);
  if (st != NMOD_OK) {
    nmod_free(out);
    return st;
  }
  return NMOD_OK;
}

NmodStatus nmod_load_fp(FILE *f, size_t chunk_bytes, NmodModel *out,
                        unsigned char sha256_out[SHA256_DIGEST]) {
  unsigned char hdr_buf[NMOD_HEADER_BYTES];
  unsigned char *chunk = NULL;
  NmodHeader h;
  NmodStatus st;
  Sha256Ctx sha;
  long sz;
  uint64_t rem_a;
  uint64_t rem_b;
  size_t w_off;
  size_t b_off;
  size_t chunk_ints;
  size_t i;
  int extra;
  int err;

  nmod_load_peak_bytes = 0ULL;
  if (out != NULL)
    memset(out, 0, sizeof *out);
  if (sha256_out != NULL)
    memset(sha256_out, 0, SHA256_DIGEST);
  if (f == NULL || out == NULL)
    return NMOD_ERR_FMT;
  if (chunk_bytes < 4u || chunk_bytes > NMOD_IO_CHUNK_BYTES || (chunk_bytes % 4u) != 0u)
    return NMOD_ERR_LIMIT;

  if (fseek(f, 0L, SEEK_END) != 0)
    return NMOD_ERR_IO;
  sz = ftell(f);
  if (sz < 0L || fseek(f, 0L, SEEK_SET) != 0)
    return NMOD_ERR_IO;

  if ((uint64_t)sz > NMOD_BYTES_MAX)
    return NMOD_ERR_SIZE;
  if ((uint64_t)sz < (uint64_t)NMOD_HEADER_BYTES)
    return NMOD_ERR_FMT;

  if (fread(hdr_buf, 1u, NMOD_HEADER_BYTES, f) != NMOD_HEADER_BYTES || ferror(f))
    return NMOD_ERR_IO;

  st = nmod_validate_header(hdr_buf, (uint64_t)sz, &h);
  if (st != NMOD_OK)
    return st;

  if (sha256_out != NULL) {
    sha256_init(&sha);
    sha256_update(&sha, hdr_buf, NMOD_HEADER_BYTES);
  }

  out->hdr = h;
  out->weights = (int8_t *)malloc((size_t)h.weights_bytes);
  out->biases = (int32_t *)malloc((size_t)h.biases_count * sizeof(int32_t));
  out->layers = (NmodLayer *)malloc((size_t)h.n_layers * sizeof(NmodLayer));
  chunk = (unsigned char *)malloc(chunk_bytes);
  if (out->weights == NULL || out->biases == NULL || out->layers == NULL || chunk == NULL) {
    free(chunk);
    nmod_free(out);
    return NMOD_ERR_MEM;
  }

  nmod_load_peak_bytes = h.weights_bytes +
                         h.biases_count * (uint64_t)sizeof(int32_t) +
                         (uint64_t)h.n_layers * (uint64_t)sizeof(NmodLayer) +
                         (uint64_t)chunk_bytes;

  rem_a = h.weights_bytes;
  w_off = 0u;
  while (rem_a > 0ULL) {
    size_t want = rem_a > (uint64_t)chunk_bytes ? chunk_bytes : (size_t)rem_a;
    size_t got = fread(chunk, 1u, want, f);
    if (got != want || ferror(f)) {
      free(chunk);
      nmod_free(out);
      return NMOD_ERR_IO;
    }
    if (sha256_out != NULL)
      sha256_update(&sha, chunk, got);
    for (i = 0u; i < got; i++)
      out->weights[w_off + i] = nmod_rdi8(chunk[i]);
    w_off += got;
    rem_a -= (uint64_t)got;
  }

  chunk_ints = chunk_bytes / 4u;
  rem_b = h.biases_count;
  b_off = 0u;
  while (rem_b > 0ULL) {
    size_t want_ints = rem_b > (uint64_t)chunk_ints ? chunk_ints : (size_t)rem_b;
    size_t want_bytes = want_ints * 4u;
    size_t got = fread(chunk, 1u, want_bytes, f);
    if (got != want_bytes || ferror(f)) {
      free(chunk);
      nmod_free(out);
      return NMOD_ERR_IO;
    }
    if (sha256_out != NULL)
      sha256_update(&sha, chunk, got);
    for (i = 0u; i < want_ints; i++)
      out->biases[b_off + i] = nmod_rdi32(chunk + 4u * i);
    b_off += want_ints;
    rem_b -= (uint64_t)want_ints;
  }

  extra = fgetc(f);
  err = ferror(f);
  free(chunk);
  if (err || extra != EOF) {
    nmod_free(out);
    return NMOD_ERR_IO;
  }

  st = nmod_wire_and_check_scales(out);
  if (st != NMOD_OK) {
    nmod_free(out);
    return st;
  }
  if (sha256_out != NULL)
    sha256_final(&sha, sha256_out);
  return NMOD_OK;
}

NmodStatus nmod_load_file(const char *path, NmodModel *out,
                          unsigned char sha256_out[SHA256_DIGEST]) {
  FILE *f;
  NmodStatus st;

  if (out != NULL)
    memset(out, 0, sizeof *out);
  if (sha256_out != NULL)
    memset(sha256_out, 0, SHA256_DIGEST);
  if (path == NULL || out == NULL)
    return NMOD_ERR_FMT;
  f = fopen(path, "rb");
  if (f == NULL)
    return NMOD_ERR_IO;
  st = nmod_load_fp(f, NMOD_IO_CHUNK_BYTES, out, sha256_out);
  fclose(f);
  return st;
}

typedef struct {
  int16_t *k_cache;
  int16_t *v_cache;
  int32_t *x;
  int32_t *norm;
  int32_t *q;
  int32_t *k;
  int32_t *v;
  int32_t *att;
  int32_t *proj;
  int32_t *h;
  int32_t *w;
} NmodScratch;

static void nmod_scratch_free(NmodScratch *s) {
  free(s->k_cache);
  free(s->v_cache);
  free(s->x);
  free(s->norm);
  free(s->q);
  free(s->k);
  free(s->v);
  free(s->att);
  free(s->proj);
  free(s->h);
  free(s->w);
  memset(s, 0, sizeof *s);
}

static unsigned char nmod_step(const NmodModel *m, uint32_t pos, uint32_t kv_seq,
                               unsigned char tok, NmodScratch *s) {
  uint32_t dim = m->hdr.dim;
  uint32_t hid = m->hdr.hidden_dim;
  uint32_t n_layers = m->hdr.n_layers;
  uint32_t n_heads = m->hdr.n_heads;
  uint32_t head_dim = dim / n_heads;
  uint32_t qshift = m->hdr.quant_shift;
  const int8_t *te = m->tok_emb + (size_t)tok * (size_t)dim;
  const int8_t *pe = m->pos_emb + (size_t)pos * (size_t)dim;
  uint32_t i;
  uint32_t l;
  uint32_t best_id;
  int64_t best_logit;

  for (i = 0u; i < dim; i++)
    s->x[i] = (int32_t)te[i] + (int32_t)pe[i];

  for (l = 0u; l < n_layers; l++) {
    const NmodLayer *ly = &m->layers[l];
    int16_t *kc_layer = s->k_cache + (size_t)l * (size_t)kv_seq * (size_t)dim;
    int16_t *vc_layer = s->v_cache + (size_t)l * (size_t)kv_seq * (size_t)dim;
    int16_t *kc_pos = kc_layer + (size_t)pos * (size_t)dim;
    int16_t *vc_pos = vc_layer + (size_t)pos * (size_t)dim;
    uint32_t hd;

    nmod_norm(s->x, s->norm, dim);
    nmod_matvec_rescale(ly->wq, ly->bq, s->norm, dim, dim, ly->s_qkv, qshift, s->q);
    nmod_matvec_rescale(ly->wk, ly->bk, s->norm, dim, dim, ly->s_qkv, qshift, s->k);
    nmod_matvec_rescale(ly->wv, ly->bv, s->norm, dim, dim, ly->s_qkv, qshift, s->v);

    for (i = 0u; i < dim; i++) {
      kc_pos[i] = (int16_t)s->k[i];
      vc_pos[i] = (int16_t)s->v[i];
    }

    for (hd = 0u; hd < n_heads; hd++) {
      uint32_t hb = hd * head_dim;
      uint32_t j;
      uint32_t d;
      int64_t w_sum = 0LL;

      for (j = 0u; j <= pos; j++) {
        const int16_t *kj = kc_layer + (size_t)j * (size_t)dim + (size_t)hb;
        int64_t dot = 0LL;
        int64_t wj;
        for (d = 0u; d < head_dim; d++)
          dot += (int64_t)s->q[hb + d] * (int64_t)kj[d];
        wj = nmod_rsr(dot, qshift);
        if (wj < 0LL)
          wj = 0LL;
        if (wj > 32767LL)
          wj = 32767LL;
        s->w[j] = (int32_t)wj;
        w_sum += wj;
      }

      if (w_sum == 0LL) {
        for (d = 0u; d < head_dim; d++)
          s->att[hb + d] = (int32_t)vc_pos[hb + d];
      } else {
        for (d = 0u; d < head_dim; d++) {
          int64_t acc = 0LL;
          for (j = 0u; j <= pos; j++) {
            const int16_t *vj = vc_layer + (size_t)j * (size_t)dim + (size_t)hb;
            acc += (int64_t)s->w[j] * (int64_t)vj[d];
          }
          s->att[hb + d] = nmod_clamp(acc / w_sum);
        }
      }
    }

    nmod_matvec_rescale(ly->wo, ly->bo, s->att, dim, dim, ly->s_o, qshift, s->proj);
    for (i = 0u; i < dim; i++)
      s->x[i] = nmod_clamp((int64_t)s->x[i] + (int64_t)s->proj[i]);

    nmod_norm(s->x, s->norm, dim);
    nmod_matvec_rescale(ly->w1, ly->b1, s->norm, hid, dim, ly->s_1, qshift, s->h);
    for (i = 0u; i < hid; i++) {
      if (s->h[i] < 0)
        s->h[i] = 0;
    }
    nmod_matvec_rescale(ly->w2, ly->b2, s->h, dim, hid, ly->s_2, qshift, s->proj);
    for (i = 0u; i < dim; i++)
      s->x[i] = nmod_clamp((int64_t)s->x[i] + (int64_t)s->proj[i]);
  }

  nmod_norm(s->x, s->norm, dim);
  best_id = 0u;
  best_logit = 0LL;
  for (i = 0u; i < NMOD_VOCAB_SIZE; i++) {
    const int8_t *row = m->w_out + (size_t)i * (size_t)dim;
    int64_t logit = (int64_t)m->b_out[i];
    uint32_t c;
    for (c = 0u; c < dim; c++)
      logit += (int64_t)row[c] * (int64_t)s->norm[c];
    if (i == 0u || logit > best_logit) {
      best_logit = logit;
      best_id = i;
    }
  }
  return (unsigned char)best_id;
}

NmodStatus nmod_infer(const NmodModel *m, const unsigned char *prompt, size_t prompt_len,
                      uint32_t max_tok, unsigned char *out, size_t *out_len) {
  NmodScratch s;
  size_t kv_seq;
  size_t kv_elems;
  size_t n_in;
  size_t avail;
  size_t out_n;
  size_t i;
  unsigned char tok;

  if (m == NULL || m->weights == NULL || m->biases == NULL || m->layers == NULL ||
      out == NULL || out_len == NULL || (prompt_len > 0u && prompt == NULL))
    return NMOD_ERR_FMT;
  if (max_tok == 0u || max_tok > NMOD_MAX_TOKENS)
    return NMOD_ERR_LIMIT;

  n_in = prompt_len < (size_t)(m->hdr.seq_len - 1u) ? prompt_len : (size_t)(m->hdr.seq_len - 1u);
  avail = (size_t)m->hdr.seq_len - n_in;
  out_n = (size_t)max_tok < avail ? (size_t)max_tok : avail;
  kv_seq = n_in + out_n;

  memset(&s, 0, sizeof s);
  kv_elems = (size_t)m->hdr.n_layers * kv_seq * (size_t)m->hdr.dim;
  s.k_cache = (int16_t *)malloc(kv_elems * sizeof(int16_t));
  s.v_cache = (int16_t *)malloc(kv_elems * sizeof(int16_t));
  s.x = (int32_t *)malloc((size_t)m->hdr.dim * sizeof(int32_t));
  s.norm = (int32_t *)malloc((size_t)m->hdr.dim * sizeof(int32_t));
  s.q = (int32_t *)malloc((size_t)m->hdr.dim * sizeof(int32_t));
  s.k = (int32_t *)malloc((size_t)m->hdr.dim * sizeof(int32_t));
  s.v = (int32_t *)malloc((size_t)m->hdr.dim * sizeof(int32_t));
  s.att = (int32_t *)malloc((size_t)m->hdr.dim * sizeof(int32_t));
  s.proj = (int32_t *)malloc((size_t)m->hdr.dim * sizeof(int32_t));
  s.h = (int32_t *)malloc((size_t)m->hdr.hidden_dim * sizeof(int32_t));
  s.w = (int32_t *)malloc(kv_seq * sizeof(int32_t));
  if (s.k_cache == NULL || s.v_cache == NULL || s.x == NULL || s.norm == NULL ||
      s.q == NULL || s.k == NULL || s.v == NULL || s.att == NULL ||
      s.proj == NULL || s.h == NULL || s.w == NULL) {
    nmod_scratch_free(&s);
    return NMOD_ERR_MEM;
  }

  tok = nmod_step(m, 0u, (uint32_t)kv_seq, 0u, &s);
  for (i = 0u; i < n_in; i++)
    tok = nmod_step(m, (uint32_t)(i + 1u), (uint32_t)kv_seq, prompt[i], &s);
  out[0] = tok;

  for (i = 1u; i < out_n; i++) {
    tok = nmod_step(m, (uint32_t)(n_in + i), (uint32_t)kv_seq, tok, &s);
    out[i] = tok;
  }

  nmod_scratch_free(&s);
  *out_len = out_n;
  return NMOD_OK;
}

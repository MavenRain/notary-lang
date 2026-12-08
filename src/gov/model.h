/* NMOD v1 fixed-point integer transformer format and inference engine (S9 U2).
 * Pure integer C99, no floating-point types or math library, deterministic greedy
 * argmax with lowest-id tie-break and static loop bounds (no EOS). */
#ifndef NOTARY_GOV_MODEL_H
#define NOTARY_GOV_MODEL_H

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#include "base/sha256.h"

#define NMOD_HEADER_BYTES 44u
#define NMOD_IO_CHUNK_BYTES 65536u
#define NMOD_VERSION 1u
#define NMOD_DIM_MAX 4096u
#define NMOD_HIDDEN_MAX 16384u
#define NMOD_LAYERS_MAX 64u
#define NMOD_HEADS_MAX 64u
#define NMOD_VOCAB_SIZE 256u
#define NMOD_SEQ_MIN 2u
#define NMOD_SEQ_MAX 4353u
#define NMOD_SHIFT_MAX 31u
#define NMOD_LAYER_DIM_CAP 57344u
#define NMOD_SCALE_MIN 1
#define NMOD_SCALE_MAX 65536
#define NMOD_MAX_TOKENS 256u
#define NMOD_BYTES_MAX 3000000000ULL

typedef enum {
  NMOD_OK = 0,
  NMOD_ERR_SIZE,
  NMOD_ERR_FMT,
  NMOD_ERR_LIMIT,
  NMOD_ERR_MEM,
  NMOD_ERR_IO
} NmodStatus;

typedef struct {
  uint32_t version;
  uint32_t dim;
  uint32_t hidden_dim;
  uint32_t n_layers;
  uint32_t n_heads;
  uint32_t vocab_size;
  uint32_t seq_len;
  uint32_t quant_shift;
  uint64_t expected_bytes;
  uint64_t weights_bytes;
  uint64_t biases_count;
} NmodHeader;

typedef struct {
  int8_t *wq;
  int8_t *wk;
  int8_t *wv;
  int8_t *wo;
  int8_t *w1;
  int8_t *w2;
  int32_t *bq;
  int32_t *bk;
  int32_t *bv;
  int32_t *bo;
  int32_t *b1;
  int32_t *b2;
  int32_t s_qkv;
  int32_t s_o;
  int32_t s_1;
  int32_t s_2;
} NmodLayer;

typedef struct {
  NmodHeader hdr;
  int8_t *weights;
  int32_t *biases;
  int8_t *tok_emb;
  int8_t *pos_emb;
  int8_t *w_out;
  int32_t *b_out;
  NmodLayer *layers;
} NmodModel;

/* Maps a status to its notary-lang diagnostic code string (or "OK"). */
const char *nmod_code(NmodStatus st);

/* Validates a 44-byte NMOD v1 header against TOTAL_SIZE without reading sections. */
NmodStatus nmod_validate_header(const unsigned char hdr[NMOD_HEADER_BYTES],
                                uint64_t total_size, NmodHeader *hdr_out);

/* Validates an NMOD v1 image byte-by-byte without allocation. */
NmodStatus nmod_validate(const unsigned char *data, size_t size, NmodHeader *hdr_out);

/* Validates and loads an NMOD v1 image into owned integer buffers. */
NmodStatus nmod_load(const unsigned char *data, size_t size, NmodModel *out);

/* Validates, streams in chunks of at most NMOD_IO_CHUNK_BYTES (multiple of 4),
 * and loads an NMOD v1 stream into owned integer buffers without a full-file copy.
 * When SHA256_OUT is non-NULL, writes the exact SHA-256 of the file bytes. */
NmodStatus nmod_load_fp(FILE *f, size_t chunk_bytes, NmodModel *out,
                        unsigned char sha256_out[SHA256_DIGEST]);

/* Opens PATH and loads it with nmod_load_fp using NMOD_IO_CHUNK_BYTES chunks. */
NmodStatus nmod_load_file(const char *path, NmodModel *out,
                          unsigned char sha256_out[SHA256_DIGEST]);

/* Peak heap bytes allocated during the most recent nmod_load_fp call. */
uint64_t nmod_last_load_peak(void);

/* Releases all memory owned by M and zeroes the struct. */
void nmod_free(NmodModel *m);

/* Deterministic pure-integer greedy decode (BOS 0, static loop, no EOS).
 * Writes out_n = min(max_tok, seq_len - min(prompt_len, seq_len - 1)) bytes
 * into OUT and stores out_n in *OUT_LEN. */
NmodStatus nmod_infer(const NmodModel *m, const unsigned char *prompt, size_t prompt_len,
                      uint32_t max_tok, unsigned char *out, size_t *out_len);

#endif

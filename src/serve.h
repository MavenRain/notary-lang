/* HTTP/1.1 + x402 v2 verification server for langc (notary-lang S11 U2).
 * C99 and TinyCC safe: no 128-bit ints, no default in enum switches. */
#ifndef NOTARY_SERVE_H
#define NOTARY_SERVE_H

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#include "front/base.h"
#include "front/check.h"

#define SERVE_CONFIG_MAX_BYTES 65536u
#define SERVE_STR_MAX 256u
#define SERVE_REQ_LINE_MAX 2048u
#define SERVE_HEADER_BLOCK_MAX 8192u
#define SERVE_HEADERS_MAX 32u
#define SERVE_BODY_MAX ((size_t)1 << 20)
#define SERVE_ARENA_BYTES ((size_t)64 << 20)
#define SERVE_QUERY_OUT_MAX ((size_t)16 << 20)
#define SERVE_DEADLINE_MS 5000u
#define SERVE_BACKLOG 16
#define SERVE_PROOF_PATH_MAX 64u

typedef struct {
  int placeholder;
  char note[SERVE_STR_MAX + 1u];
  char base_url[SERVE_STR_MAX + 1u];
  char network[SERVE_STR_MAX + 1u];
  char asset[SERVE_STR_MAX + 1u];
  char pay_to[SERVE_STR_MAX + 1u];
  int has_facilitator;
  char facilitator[SERVE_STR_MAX + 1u];
  char entity[SERVE_STR_MAX + 1u];
  char contact[SERVE_STR_MAX + 1u];
  char price_check_circuit[32];
  char price_query_laws[32];
  char price_verify_record_proof[32];
} ServeConfig;

typedef struct {
  const char *db_path;
  CheckMode mode;
} ServeToolEnv;

typedef struct {
  ServeToolEnv tool;
  const ServeConfig *cfg;
  unsigned deadline_ms;
} ServeEnv;

/* Build-time embedded free serve assets (build/serve_assets.c). */
extern const unsigned char serve_asset_openapi[];
extern const size_t serve_asset_openapi_len;
extern const unsigned char serve_asset_llms[];
extern const size_t serve_asset_llms_len;
extern const unsigned char serve_asset_ai_donate[];
extern const size_t serve_asset_ai_donate_len;

/* Populates OUT with the compiled Q-S11-1 placeholder defaults. */
void serve_config_default(ServeConfig *out);

/* Loads and validates a notary-serve-v1 JSON config file into OUT.
 * Returns 1 on success, 0 with diag code SERVE_CONFIG on fault. */
int serve_config_load(Arena *arena, const char *path, ServeConfig *out, Diag *diag);

/* Exported verification handlers (never called by the HTTP layer in U2).
 * Each writes one JSON object on OUT and returns 200, 400, or 500. */
int serve_tool_check_circuit(const ServeToolEnv *env, const char *body, size_t len, FILE *out);
int serve_tool_query_laws(const ServeToolEnv *env, const char *body, size_t len, FILE *out);
int serve_tool_verify_record_proof(const ServeToolEnv *env, const char *body, size_t len, FILE *out);

/* Reads one HTTP/1.1 request from IN and writes one response on OUT.
 * Returns 1 when a response was written (including 4xx/5xx), 0 on IO fault. */
int serve_stdio(const ServeEnv *env, FILE *in, FILE *out, Diag *diag);

/* Binds and listens on 127.0.0.1:PORT (PORT == 0 selects an ephemeral port).
 * Returns 1 on success, 0 with diag code SERVE_BIND on fault. */
int serve_listen(uint16_t port, int *fd_out, uint16_t *bound_out, Diag *diag);

/* Accepts and handles one sequential connection on LISTEN_FD, then closes it.
 * Returns 1 when handled, 0 on fatal accept fault (diag code IO). */
int serve_accept_one(const ServeEnv *env, int listen_fd, Diag *diag);

/* Listens on 127.0.0.1:PORT, prints the listening line on NOTE, and serves
 * connections sequentially until a fatal accept fault or signal. Returns 0. */
int serve_port(const ServeEnv *env, uint16_t port, FILE *note, Diag *diag);

#endif

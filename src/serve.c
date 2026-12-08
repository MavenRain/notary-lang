/* HTTP/1.1 + x402 v2 verification server for langc (notary-lang S11 U2).
 * C99 and TinyCC safe: no 128-bit ints, no default in enum switches. */
#define _POSIX_C_SOURCE 200809L

#include "serve.h"

#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <netinet/in.h>
#include <poll.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>

#include "base/merkle.h"
#include "cir.h"
#include "db/db.h"
#include "db/poseidon2.h"
#include "db/query.h"
#include "front/front.h"
#include "jsonin.h"
#include "x402.h"

/* 127.0.0.1 in host byte order. _POSIX_C_SOURCE hides INADDR_LOOPBACK on macOS. */
#define LOOPBACK_IPV4 ((in_addr_t)0x7f000001UL)

/* Buffer large enough for request line + CRLF + header block + final CRLF + slack. */
#define HEAD_BUF_CAP (SERVE_REQ_LINE_MAX + 2u + SERVE_HEADER_BLOCK_MAX + 2u + 256u)

/* ---- 1. Static placeholder assets (U3 replaces this table with embedded repo files) ---- */

typedef struct {
  const char *path;
  const char *content_type;
  const unsigned char *bytes;
  const size_t *len;
} ServeAsset;

static const ServeAsset SERVE_ASSETS[] = {
  {"/openapi.yaml", "application/yaml", serve_asset_openapi, &serve_asset_openapi_len},
  {"/llms.txt", "text/plain; charset=utf-8", serve_asset_llms, &serve_asset_llms_len},
  {"/.well-known/ai-donate.json", "application/json", serve_asset_ai_donate, &serve_asset_ai_donate_len},
};

typedef enum {
  ROUTE_NONE,
  ROUTE_FREE_OPENAPI,
  ROUTE_FREE_LLMS,
  ROUTE_FREE_AI_DONATE,
  ROUTE_PAID_CHECK_CIRCUIT,
  ROUTE_PAID_QUERY_LAWS,
  ROUTE_PAID_VERIFY_RECORD_PROOF
} ServeRoute;

typedef enum {
  HTTP_GET,
  HTTP_POST
} HttpMethod;

/* ---- 2. Configuration ---- */

static void copy_str(char *dst, size_t cap, const char *src, size_t len) {
  if (len >= cap) len = cap - 1u;
  if (len > 0u) memcpy(dst, src, len);
  dst[len] = '\0';
}

void serve_config_default(ServeConfig *out) {
  static const char DEF_NOTE[] =
    "Placeholder values only. No address, facilitator, or price is real. Replace each value before a live deployment.";
  static const char DEF_BASE[] = "https://example.invalid";
  static const char DEF_NET[] = "eip155:84532";
  static const char DEF_ASSET[] = "0x036CbD53842c5426634e7929541eC2318f3dCF7e";
  static const char DEF_PAYTO[] = "0x0000000000000000000000000000000000000000";
  static const char DEF_FAC[] = "https://facilitator.example.invalid";
  static const char DEF_ENT[] = "Example Entity (placeholder, not a real recipient)";
  static const char DEF_CONTACT[] = "https://example.invalid/contact";
  if (out == NULL) return;
  memset(out, 0, sizeof *out);
  out->placeholder = 1;
  copy_str(out->note, sizeof out->note, DEF_NOTE, sizeof DEF_NOTE - 1u);
  copy_str(out->base_url, sizeof out->base_url, DEF_BASE, sizeof DEF_BASE - 1u);
  copy_str(out->network, sizeof out->network, DEF_NET, sizeof DEF_NET - 1u);
  copy_str(out->asset, sizeof out->asset, DEF_ASSET, sizeof DEF_ASSET - 1u);
  copy_str(out->pay_to, sizeof out->pay_to, DEF_PAYTO, sizeof DEF_PAYTO - 1u);
  out->has_facilitator = 1;
  copy_str(out->facilitator, sizeof out->facilitator, DEF_FAC, sizeof DEF_FAC - 1u);
  copy_str(out->entity, sizeof out->entity, DEF_ENT, sizeof DEF_ENT - 1u);
  copy_str(out->contact, sizeof out->contact, DEF_CONTACT, sizeof DEF_CONTACT - 1u);
  copy_str(out->price_check_circuit, sizeof out->price_check_circuit, "50000", 5u);
  copy_str(out->price_query_laws, sizeof out->price_query_laws, "10000", 5u);
  copy_str(out->price_verify_record_proof, sizeof out->price_verify_record_proof, "20000", 5u);
}

static int is_ascii_digit(char c) {
  return c >= '0' && c <= '9';
}

static int is_ascii_hex(char c) {
  return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
}

static int key_eq(const JsonValue *m, const char *name) {
  size_t n = strlen(name);
  return m->key != NULL && m->key_len == n && memcmp(m->key, name, n) == 0;
}

static int valid_cfg_str(const JsonValue *v) {
  return v != NULL && v->kind == JSON_STRING && !jsonin_has_nul(v) && v->len <= SERVE_STR_MAX;
}

static int valid_evm_addr(const char *s, size_t len) {
  size_t i;
  if (len != 42u || s[0] != '0' || s[1] != 'x') return 0;
  for (i = 2u; i < 42u; i++) {
    if (!is_ascii_hex(s[i])) return 0;
  }
  return 1;
}

static int valid_caip2_eip155(const char *s, size_t len) {
  size_t i;
  if (len < 8u || len > 27u) return 0;
  if (memcmp(s, "eip155:", 7u) != 0) return 0;
  for (i = 7u; i < len; i++) {
    if (!is_ascii_digit(s[i])) return 0;
  }
  return 1;
}

static int valid_price_str(const char *s, size_t len) {
  size_t i;
  if (len < 1u || len > 20u) return 0;
  if (s[0] < '1' || s[0] > '9') return 0;
  for (i = 1u; i < len; i++) {
    if (!is_ascii_digit(s[i])) return 0;
  }
  return 1;
}

int serve_config_load(Arena *arena, const char *path, ServeConfig *out, Diag *diag) {
  FILE *f;
  char *buf;
  size_t nread;
  const JsonValue *root = NULL;
  const JsonValue *m;
  const JsonValue *schema;
  JsonStatus st;

  if (arena == NULL || path == NULL || out == NULL) {
    return diag_fail(diag, "SERVE_CONFIG", NULL, "invalid config arguments");
  }
  serve_config_default(out);

  f = fopen(path, "rb");
  if (f == NULL) {
    return diag_fail(diag, "SERVE_CONFIG", NULL, "cannot open config '%s'", path);
  }
  buf = arena_alloc(arena, SERVE_CONFIG_MAX_BYTES + 2u);
  if (buf == NULL) {
    fclose(f);
    return diag_fail(diag, "SERVE_CONFIG", NULL, "out of memory reading config");
  }
  nread = fread(buf, 1u, SERVE_CONFIG_MAX_BYTES + 1u, f);
  if (ferror(f)) {
    fclose(f);
    return diag_fail(diag, "SERVE_CONFIG", NULL, "cannot read config '%s'", path);
  }
  fclose(f);
  if (nread > SERVE_CONFIG_MAX_BYTES) {
    return diag_fail(diag, "SERVE_CONFIG", NULL, "config exceeds %u bytes", SERVE_CONFIG_MAX_BYTES);
  }

  st = jsonin_parse(arena, buf, nread, &root);
  if (st != JSONIN_OK || root == NULL || root->kind != JSON_OBJECT) {
    return diag_fail(diag, "SERVE_CONFIG", NULL, "config must be a valid JSON object");
  }

  for (m = root->first; m != NULL; m = m->next) {
    if (key_eq(m, "schema") || key_eq(m, "placeholder") || key_eq(m, "note") ||
        key_eq(m, "baseUrl") || key_eq(m, "network") || key_eq(m, "asset") ||
        key_eq(m, "payTo") || key_eq(m, "facilitator") || key_eq(m, "entity") ||
        key_eq(m, "contact") || key_eq(m, "prices")) {
      continue;
    }
    return diag_fail(diag, "SERVE_CONFIG", NULL, "unknown config key '%.*s'",
                     (int)(m->key_len > 64u ? 64u : m->key_len), m->key != NULL ? m->key : "");
  }

  schema = jsonin_get(root, "schema");
  if (!valid_cfg_str(schema) || schema->len != 15u ||
      memcmp(schema->text, "notary-serve-v1", 15u) != 0) {
    return diag_fail(diag, "SERVE_CONFIG", NULL, "config key 'schema' must be 'notary-serve-v1'");
  }

  m = jsonin_get(root, "placeholder");
  if (m != NULL) {
    if (m->kind != JSON_TRUE && m->kind != JSON_FALSE) {
      return diag_fail(diag, "SERVE_CONFIG", NULL, "config key 'placeholder' must be boolean");
    }
    out->placeholder = (m->kind == JSON_TRUE) ? 1 : 0;
  }

  m = jsonin_get(root, "note");
  if (m != NULL) {
    if (!valid_cfg_str(m)) {
      return diag_fail(diag, "SERVE_CONFIG", NULL, "config key 'note' must be a string <= 256 bytes");
    }
    copy_str(out->note, sizeof out->note, m->text, m->len);
  }

  m = jsonin_get(root, "baseUrl");
  if (m != NULL) {
    if (!valid_cfg_str(m) || m->len == 0u) {
      return diag_fail(diag, "SERVE_CONFIG", NULL, "config key 'baseUrl' must be a non-empty string <= 256 bytes");
    }
    copy_str(out->base_url, sizeof out->base_url, m->text, m->len);
  }

  m = jsonin_get(root, "network");
  if (m != NULL) {
    if (!valid_cfg_str(m) || !valid_caip2_eip155(m->text, m->len)) {
      return diag_fail(diag, "SERVE_CONFIG", NULL, "config key 'network' must match eip155:<digits>");
    }
    copy_str(out->network, sizeof out->network, m->text, m->len);
  }

  m = jsonin_get(root, "asset");
  if (m != NULL) {
    if (!valid_cfg_str(m) || !valid_evm_addr(m->text, m->len)) {
      return diag_fail(diag, "SERVE_CONFIG", NULL, "config key 'asset' must be a 40-hex 0x address");
    }
    copy_str(out->asset, sizeof out->asset, m->text, m->len);
  }

  m = jsonin_get(root, "payTo");
  if (m != NULL) {
    if (!valid_cfg_str(m) || !valid_evm_addr(m->text, m->len)) {
      return diag_fail(diag, "SERVE_CONFIG", NULL, "config key 'payTo' must be a 40-hex 0x address");
    }
    copy_str(out->pay_to, sizeof out->pay_to, m->text, m->len);
  }

  m = jsonin_get(root, "facilitator");
  if (m != NULL) {
    if (m->kind == JSON_NULL) {
      out->has_facilitator = 0;
      out->facilitator[0] = '\0';
    } else if (valid_cfg_str(m) && m->len > 0u) {
      out->has_facilitator = 1;
      copy_str(out->facilitator, sizeof out->facilitator, m->text, m->len);
    } else {
      return diag_fail(diag, "SERVE_CONFIG", NULL, "config key 'facilitator' must be a non-empty string or null");
    }
  }

  m = jsonin_get(root, "entity");
  if (m != NULL) {
    if (!valid_cfg_str(m)) {
      return diag_fail(diag, "SERVE_CONFIG", NULL, "config key 'entity' must be a string <= 256 bytes");
    }
    copy_str(out->entity, sizeof out->entity, m->text, m->len);
  }

  m = jsonin_get(root, "contact");
  if (m != NULL) {
    if (!valid_cfg_str(m)) {
      return diag_fail(diag, "SERVE_CONFIG", NULL, "config key 'contact' must be a string <= 256 bytes");
    }
    copy_str(out->contact, sizeof out->contact, m->text, m->len);
  }

  m = jsonin_get(root, "prices");
  if (m != NULL) {
    const JsonValue *pm;
    if (m->kind != JSON_OBJECT) {
      return diag_fail(diag, "SERVE_CONFIG", NULL, "config key 'prices' must be an object");
    }
    for (pm = m->first; pm != NULL; pm = pm->next) {
      if (!valid_cfg_str(pm) || !valid_price_str(pm->text, pm->len)) {
        return diag_fail(diag, "SERVE_CONFIG", NULL, "invalid price value in config");
      }
      if (key_eq(pm, "check-circuit")) {
        copy_str(out->price_check_circuit, sizeof out->price_check_circuit, pm->text, pm->len);
      } else if (key_eq(pm, "query-laws")) {
        copy_str(out->price_query_laws, sizeof out->price_query_laws, pm->text, pm->len);
      } else if (key_eq(pm, "verify-record-proof")) {
        copy_str(out->price_verify_record_proof, sizeof out->price_verify_record_proof, pm->text, pm->len);
      } else {
        return diag_fail(diag, "SERVE_CONFIG", NULL, "unknown key in config 'prices'");
      }
    }
  }

  return 1;
}

/* ---- 3. Exported verification handlers ---- */

static int write_tool_error(FILE *out, int status, const char *msg) {
  if (out == NULL) return 500;
  if (fputs("{\"error\":", out) == EOF) return 500;
  if (!x402_write_json_str(out, msg, strlen(msg))) return 500;
  if (fputs("}", out) == EOF) return 500;
  return status;
}

static int parse_tool_object(Arena *arena, const char *body, size_t len,
                             const JsonValue **out_root, FILE *out) {
  JsonStatus st;
  if (body == NULL && len > 0u) {
    return write_tool_error(out, 400, "missing request body");
  }
  st = jsonin_parse(arena, body != NULL ? body : "", len, out_root);
  switch (st) {
    case JSONIN_OK:
      break;
    case JSONIN_OOM:
      return write_tool_error(out, 500, "out of memory");
    case JSONIN_DEPTH:
      return write_tool_error(out, 400, "json nesting exceeds 32");
    case JSONIN_DUP_KEY:
      return write_tool_error(out, 400, "duplicate json key");
    case JSONIN_SYNTAX:
    case JSONIN_UTF8:
      return write_tool_error(out, 400, "invalid json");
  }
  if (*out_root == NULL || (*out_root)->kind != JSON_OBJECT) {
    return write_tool_error(out, 400, "expected json object");
  }
  return 0;
}

int serve_tool_check_circuit(const ServeToolEnv *env, const char *body, size_t len, FILE *out) {
  Arena arena;
  const JsonValue *root = NULL;
  const JsonValue *m;
  const JsonValue *src = NULL;
  const JsonValue *mode_v = NULL;
  CirMode cir_mode = CIR_MODE_PLONKISH;
  const char *mode_name = "plonkish";
  CheckMode cmode = env != NULL ? env->mode : CHECK_GUEST;
  Diag diag;
  DeclList decls;
  Machine machine;
  CirProgram cprog;
  int err_rc;
  int ok = 1;
  size_t i;

  if (out == NULL) return 500;
  arena_init(&arena, SERVE_ARENA_BYTES);
  err_rc = parse_tool_object(&arena, body, len, &root, out);
  if (err_rc != 0) {
    arena_release(&arena);
    return err_rc;
  }

  for (m = root->first; m != NULL; m = m->next) {
    if (key_eq(m, "source")) {
      src = m;
    } else if (key_eq(m, "mode")) {
      mode_v = m;
    } else {
      arena_release(&arena);
      return write_tool_error(out, 400, "unknown key");
    }
  }
  if (src == NULL || src->kind != JSON_STRING || jsonin_has_nul(src)) {
    arena_release(&arena);
    return write_tool_error(out, 400, "missing or invalid 'source' string");
  }
  if (src->len > SOURCE_MAX_BYTES) {
    arena_release(&arena);
    return write_tool_error(out, 400, "source exceeds limit");
  }
  if (mode_v == NULL || mode_v->kind != JSON_STRING || jsonin_has_nul(mode_v)) {
    arena_release(&arena);
    return write_tool_error(out, 400, "missing or invalid 'mode' string");
  }
  if (mode_v->len == 8u && memcmp(mode_v->text, "plonkish", 8u) == 0) {
    cir_mode = CIR_MODE_PLONKISH;
    mode_name = "plonkish";
  } else if (mode_v->len == 3u && memcmp(mode_v->text, "air", 3u) == 0) {
    cir_mode = CIR_MODE_AIR;
    mode_name = "air";
  } else {
    arena_release(&arena);
    return write_tool_error(out, 400, "mode must be 'plonkish' or 'air'");
  }

  diag_init(&diag);
  memset(&decls, 0, sizeof decls);
  memset(&machine, 0, sizeof machine);
  memset(&cprog, 0, sizeof cprog);

  if (!front_load(&arena, "<serve>", src->text, src->len, &decls, &diag) ||
      !check_program(&arena, &decls, &machine, &diag, cmode) ||
      !circuit_lower_program(&machine, cir_mode, &cprog)) {
    ok = 0;
  } else {
    for (i = 0u; i < cprog.circuit_count; i++) {
      if (!cir_check(&cprog.circuits[i], &diag)) {
        ok = 0;
        break;
      }
    }
  }

  if (ok) {
    int wr = fprintf(out, "{\"ok\":true,\"mode\":\"%s\",\"circuits\":%llu}",
                     mode_name, (unsigned long long)cprog.circuit_count);
    arena_release(&arena);
    return wr < 0 ? 500 : 200;
  }

  {
    const char *code = (diag.set && diag.code != NULL) ? diag.code : "ERROR";
    const char *msg = diag.set ? diag.msg : "circuit check failed";
    int wok = fputs("{\"ok\":false,\"code\":", out) != EOF &&
              x402_write_json_str(out, code, strlen(code)) &&
              fputs(",\"message\":", out) != EOF &&
              x402_write_json_str(out, msg, strlen(msg)) &&
              fputs("}", out) != EOF;
    arena_release(&arena);
    return wok ? 200 : 500;
  }
}

/* Captures FILE * output via tmpfile() (ISO C99, portable on TinyCC and macOS). */
static int read_tmpfile_all(FILE *f, char **out_buf, size_t *out_len) {
  long pos;
  size_t len;
  char *buf;
  if (fflush(f) != 0) return 0;
  pos = ftell(f);
  if (pos < 0) return 0;
  len = (size_t)pos;
  if (fseek(f, 0L, SEEK_SET) != 0) return 0;
  buf = malloc(len + 1u);
  if (buf == NULL) return 0;
  if (len > 0u && fread(buf, 1u, len, f) != len) {
    free(buf);
    return 0;
  }
  buf[len] = '\0';
  *out_buf = buf;
  *out_len = len;
  return 1;
}

int serve_tool_query_laws(const ServeToolEnv *env, const char *body, size_t len, FILE *out) {
  Arena arena;
  const JsonValue *root = NULL;
  const JsonValue *m;
  const JsonValue *form_v = NULL;
  const JsonValue *arg_v = NULL;
  char *form_s;
  char *arg_s;
  const char *db_path = (env != NULL && env->db_path != NULL) ? env->db_path : "notary.db";
  CheckMode cmode = env != NULL ? env->mode : CHECK_GUEST;
  sqlite3 *db = NULL;
  DbStatus ds;
  Diag diag;
  QueryEnv qenv;
  Machine domain;
  int need_domain;
  FILE *qout;
  int qrc;
  char *qbuf = NULL;
  size_t qlen = 0u;
  int err_rc;

  if (out == NULL) return 500;
  arena_init(&arena, SERVE_ARENA_BYTES);
  err_rc = parse_tool_object(&arena, body, len, &root, out);
  if (err_rc != 0) {
    arena_release(&arena);
    return err_rc;
  }

  for (m = root->first; m != NULL; m = m->next) {
    if (key_eq(m, "form")) {
      form_v = m;
    } else if (key_eq(m, "arg")) {
      arg_v = m;
    } else {
      arena_release(&arena);
      return write_tool_error(out, 400, "unknown key");
    }
  }
  if (form_v == NULL || form_v->kind != JSON_STRING || jsonin_has_nul(form_v)) {
    arena_release(&arena);
    return write_tool_error(out, 400, "missing or invalid 'form' string");
  }
  if (arg_v == NULL || arg_v->kind != JSON_STRING || jsonin_has_nul(arg_v)) {
    arena_release(&arena);
    return write_tool_error(out, 400, "missing or invalid 'arg' string");
  }
  form_s = arena_strndup(&arena, form_v->text, form_v->len);
  arg_s = arena_strndup(&arena, arg_v->text, arg_v->len);
  if (form_s == NULL || arg_s == NULL) {
    arena_release(&arena);
    return write_tool_error(out, 500, "out of memory");
  }
  if (!query_form_known(form_s)) {
    arena_release(&arena);
    return write_tool_error(out, 400, "unknown query form");
  }

  ds = db_open(&db, db_path, DB_OPEN_READ);
  if (ds != DB_OK) {
    const char *msg = db_status_text(ds);
    int wok = fputs("{\"ok\":false,\"code\":\"DB_OPEN\",\"message\":", out) != EOF &&
              x402_write_json_str(out, msg, strlen(msg)) &&
              fputs("}", out) != EOF;
    arena_release(&arena);
    return wok ? 200 : 500;
  }

  diag_init(&diag);
  memset(&qenv, 0, sizeof qenv);
  qenv.out_limit = SERVE_QUERY_OUT_MAX;
  need_domain = strcmp(form_s, "type") == 0 || strcmp(form_s, "find-by-signature") == 0;
  if (need_domain) {
    DeclList decls;
    memset(&decls, 0, sizeof decls);
    memset(&domain, 0, sizeof domain);
    if (!front_load(&arena, "<serve>", "", 0u, &decls, &diag) ||
        !check_program(&arena, &decls, &domain, &diag, cmode)) {
      db_close(db);
      arena_release(&arena);
      return write_tool_error(out, 500, "failed to load domain");
    }
    qenv.arena = &arena;
    qenv.domain = &domain;
    qenv.mode = cmode;
    qenv.diag = &diag;
  }

  qout = tmpfile();
  if (qout == NULL) {
    db_close(db);
    arena_release(&arena);
    return write_tool_error(out, 500, "internal error");
  }
  qrc = query_run_env(db, &qenv, form_s, arg_s, qout);
  db_close(db);
  if (!read_tmpfile_all(qout, &qbuf, &qlen)) {
    fclose(qout);
    arena_release(&arena);
    return write_tool_error(out, 500, "internal error");
  }
  fclose(qout);

  if (qlen > SERVE_QUERY_OUT_MAX) {
    int wok = fputs("{\"ok\":false,\"code\":\"OUTPUT_LIMIT\",\"message\":\"query output exceeds limit\"}", out) != EOF;
    free(qbuf);
    arena_release(&arena);
    return wok ? 200 : 500;
  }
  if (qrc == 2) {
    free(qbuf);
    arena_release(&arena);
    return write_tool_error(out, 400, "unknown query form");
  }
  if (qrc != 0) {
    const char *msg;
    size_t mlen;
    int wok;
    if (diag.set) {
      msg = diag.msg;
      mlen = strlen(msg);
    } else if (qlen > 0u) {
      mlen = qlen;
      while (mlen > 0u && qbuf[mlen - 1u] == '\n') mlen--;
      msg = qbuf;
    } else {
      msg = "query fault";
      mlen = strlen(msg);
    }
    wok = fputs("{\"ok\":false,\"code\":\"QUERY_FAULT\",\"message\":", out) != EOF &&
          x402_write_json_str(out, msg, mlen) &&
          fputs("}", out) != EOF;
    free(qbuf);
    arena_release(&arena);
    return wok ? 200 : 500;
  }

  {
    int wok = fputs("{\"ok\":true,\"form\":", out) != EOF &&
              x402_write_json_str(out, form_s, strlen(form_s)) &&
              fputs(",\"lines\":[", out) != EOF;
    size_t pos = 0u;
    int first = 1;
    while (wok && pos < qlen) {
      size_t start = pos;
      size_t end;
      while (pos < qlen && qbuf[pos] != '\n') pos++;
      end = pos;
      if (pos < qlen && qbuf[pos] == '\n') pos++;
      if (!first && fputc(',', out) == EOF) {
        wok = 0;
        break;
      }
      first = 0;
      if (!x402_write_json_str(out, qbuf + start, end - start)) {
        wok = 0;
        break;
      }
    }
    if (wok && fputs("]}", out) == EOF) wok = 0;
    free(qbuf);
    arena_release(&arena);
    return wok ? 200 : 500;
  }
}

static int parse_u64_dec_json(const JsonValue *v, uint64_t *out) {
  uint64_t acc = 0u;
  size_t i;
  if (v == NULL || v->kind != JSON_STRING || jsonin_has_nul(v)) return 0;
  if (v->len < 1u || v->len > 20u) return 0;
  if (v->len > 1u && v->text[0] == '0') return 0;
  for (i = 0u; i < v->len; i++) {
    uint64_t d;
    if (!is_ascii_digit(v->text[i])) return 0;
    d = (uint64_t)(v->text[i] - '0');
    if (acc > (UINT64_MAX - d) / 10u) return 0;
    acc = acc * 10u + d;
  }
  *out = acc;
  return 1;
}

static int hex_lo_nibble(char c) {
  if (c >= '0' && c <= '9') return (int)(c - '0');
  if (c >= 'a' && c <= 'f') return (int)(c - 'a') + 10;
  return -1;
}

static int parse_digest_json(const JsonValue *v, MDigest *out) {
  size_t i;
  if (v == NULL || v->kind != JSON_STRING || jsonin_has_nul(v)) return 0;
  if (v->len != 2u * MERKLE_DIGEST) return 0;
  for (i = 0u; i < MERKLE_DIGEST; i++) {
    int hi = hex_lo_nibble(v->text[2u * i]);
    int lo = hex_lo_nibble(v->text[2u * i + 1u]);
    if (hi < 0 || lo < 0) return 0;
    out->b[i] = (unsigned char)(((unsigned int)hi << 4) | (unsigned int)lo);
  }
  return 1;
}

static int parse_path_json(const JsonValue *v, MDigest path[SERVE_PROOF_PATH_MAX], size_t *out_n) {
  const JsonValue *el;
  size_t n = 0u;
  if (v == NULL || v->kind != JSON_ARRAY) return 0;
  if (v->count > SERVE_PROOF_PATH_MAX) return 0;
  for (el = v->first; el != NULL; el = el->next) {
    if (n >= SERVE_PROOF_PATH_MAX) return 0;
    if (!parse_digest_json(el, &path[n])) return 0;
    n++;
  }
  *out_n = n;
  return 1;
}

int serve_tool_verify_record_proof(const ServeToolEnv *env, const char *body, size_t len, FILE *out) {
  Arena arena;
  const JsonValue *root = NULL;
  const JsonValue *m;
  const JsonValue *hash_v = NULL;
  const JsonValue *kind_v = NULL;
  HashKind hkind = HASH_SHA256;
  const char *hash_name = "sha256";
  int is_inclusion = 0;
  P2Params p2;
  MHasher hasher;
  MDigest path[SERVE_PROOF_PATH_MAX];
  size_t path_n = 0u;
  int valid = 0;
  int err_rc;

  (void)env;
  if (out == NULL) return 500;
  arena_init(&arena, SERVE_ARENA_BYTES);
  err_rc = parse_tool_object(&arena, body, len, &root, out);
  if (err_rc != 0) {
    arena_release(&arena);
    return err_rc;
  }

  hash_v = jsonin_get(root, "hash");
  kind_v = jsonin_get(root, "kind");
  if (hash_v == NULL || hash_v->kind != JSON_STRING || jsonin_has_nul(hash_v)) {
    arena_release(&arena);
    return write_tool_error(out, 400, "missing or invalid 'hash' string");
  }
  if (hash_v->len == 6u && memcmp(hash_v->text, "sha256", 6u) == 0) {
    hkind = HASH_SHA256;
    hash_name = "sha256";
  } else if (hash_v->len == 9u && memcmp(hash_v->text, "poseidon2", 9u) == 0) {
    hkind = HASH_POSEIDON2;
    hash_name = "poseidon2";
  } else {
    arena_release(&arena);
    return write_tool_error(out, 400, "hash must be 'sha256' or 'poseidon2'");
  }

  if (kind_v == NULL || kind_v->kind != JSON_STRING || jsonin_has_nul(kind_v)) {
    arena_release(&arena);
    return write_tool_error(out, 400, "missing or invalid 'kind' string");
  }
  if (kind_v->len == 9u && memcmp(kind_v->text, "inclusion", 9u) == 0) {
    is_inclusion = 1;
  } else if (kind_v->len == 11u && memcmp(kind_v->text, "consistency", 11u) == 0) {
    is_inclusion = 0;
  } else {
    arena_release(&arena);
    return write_tool_error(out, 400, "kind must be 'inclusion' or 'consistency'");
  }

  hasher.kind = hkind;
  if (hkind == HASH_POSEIDON2) {
    p2_params(&p2);
    hasher.p2 = &p2;
  } else {
    hasher.p2 = NULL;
  }

  if (is_inclusion) {
    uint64_t idx = 0u;
    uint64_t sz = 0u;
    MDigest leaf;
    MDigest root_d;
    for (m = root->first; m != NULL; m = m->next) {
      if (key_eq(m, "hash") || key_eq(m, "kind") || key_eq(m, "index") ||
          key_eq(m, "size") || key_eq(m, "leaf") || key_eq(m, "path") || key_eq(m, "root")) {
        continue;
      }
      arena_release(&arena);
      return write_tool_error(out, 400, "unknown key");
    }
    if (!parse_u64_dec_json(jsonin_get(root, "index"), &idx) ||
        !parse_u64_dec_json(jsonin_get(root, "size"), &sz) ||
        !parse_digest_json(jsonin_get(root, "leaf"), &leaf) ||
        !parse_digest_json(jsonin_get(root, "root"), &root_d) ||
        !parse_path_json(jsonin_get(root, "path"), path, &path_n)) {
      arena_release(&arena);
      return write_tool_error(out, 400, "invalid inclusion proof fields");
    }
    valid = mmr_verify_inclusion(&hasher, idx, sz, &leaf, path, path_n, &root_d);
  } else {
    uint64_t old_sz = 0u;
    uint64_t new_sz = 0u;
    MDigest r1;
    MDigest r2;
    for (m = root->first; m != NULL; m = m->next) {
      if (key_eq(m, "hash") || key_eq(m, "kind") || key_eq(m, "old") ||
          key_eq(m, "new") || key_eq(m, "root1") || key_eq(m, "root2") || key_eq(m, "path")) {
        continue;
      }
      arena_release(&arena);
      return write_tool_error(out, 400, "unknown key");
    }
    if (!parse_u64_dec_json(jsonin_get(root, "old"), &old_sz) ||
        !parse_u64_dec_json(jsonin_get(root, "new"), &new_sz) ||
        !parse_digest_json(jsonin_get(root, "root1"), &r1) ||
        !parse_digest_json(jsonin_get(root, "root2"), &r2) ||
        !parse_path_json(jsonin_get(root, "path"), path, &path_n)) {
      arena_release(&arena);
      return write_tool_error(out, 400, "invalid consistency proof fields");
    }
    valid = mmr_verify_consistency(&hasher, old_sz, new_sz, &r1, &r2, path, path_n);
  }

  arena_release(&arena);
  if (fprintf(out, "{\"ok\":true,\"kind\":\"%s\",\"hash\":\"%s\",\"valid\":%s}",
              is_inclusion ? "inclusion" : "consistency", hash_name,
              valid ? "true" : "false") < 0) {
    return 500;
  }
  return 200;
}

/* ---- 4. HTTP/1.1 state machine ---- */

typedef struct {
  int (*read)(void *ctx, char *buf, size_t cap, size_t *got);
  void *ctx;
} ServeReader;

typedef struct {
  char *data;
  size_t len;
  size_t cap;
  int failed;
} RespBuf;

static void resp_init(RespBuf *b) {
  b->data = NULL;
  b->len = 0u;
  b->cap = 0u;
  b->failed = 0;
}

static void resp_free(RespBuf *b) {
  free(b->data);
  b->data = NULL;
  b->len = 0u;
  b->cap = 0u;
}

static int resp_put(RespBuf *b, const char *s, size_t n) {
  if (b->failed) return 0;
  if (n == 0u) return 1;
  if (n > SIZE_MAX - b->len) {
    b->failed = 1;
    return 0;
  }
  if (b->len + n > b->cap) {
    size_t ncap = b->cap == 0u ? 1024u : b->cap;
    char *ndata;
    while (ncap < b->len + n) {
      if (ncap > SIZE_MAX / 2u) {
        ncap = b->len + n;
        break;
      }
      ncap *= 2u;
    }
    ndata = realloc(b->data, ncap);
    if (ndata == NULL) {
      b->failed = 1;
      return 0;
    }
    b->data = ndata;
    b->cap = ncap;
  }
  memcpy(b->data + b->len, s, n);
  b->len += n;
  return 1;
}

static int resp_puts(RespBuf *b, const char *s) {
  return resp_put(b, s, strlen(s));
}

static const char *http_reason(int status) {
  if (status == 200) return "OK";
  if (status == 400) return "Bad Request";
  if (status == 402) return "Payment Required";
  if (status == 404) return "Not Found";
  if (status == 405) return "Method Not Allowed";
  if (status == 408) return "Request Timeout";
  if (status == 413) return "Content Too Large";
  if (status == 414) return "URI Too Long";
  if (status == 431) return "Request Header Fields Too Large";
  if (status == 505) return "HTTP Version Not Supported";
  return "Internal Server Error";
}

static int build_http_response(RespBuf *out, int status, const char *content_type,
                               const char *extra_name, const char *extra_val,
                               const char *body, size_t body_len) {
  char head[256];
  int n;
  n = snprintf(head, sizeof head,
               "HTTP/1.1 %d %s\r\n"
               "Content-Type: %s\r\n",
               status, http_reason(status), content_type);
  if (n < 0 || (size_t)n >= sizeof head) return 0;
  if (!resp_put(out, head, (size_t)n)) return 0;
  if (extra_name != NULL && extra_val != NULL) {
    if (!resp_puts(out, extra_name) || !resp_puts(out, ": ") ||
        !resp_puts(out, extra_val) || !resp_puts(out, "\r\n")) {
      return 0;
    }
  }
  n = snprintf(head, sizeof head,
               "Content-Length: %llu\r\n"
               "Connection: close\r\n"
               "\r\n",
               (unsigned long long)body_len);
  if (n < 0 || (size_t)n >= sizeof head) return 0;
  if (!resp_put(out, head, (size_t)n)) return 0;
  return resp_put(out, body, body_len);
}

static int build_fault_response(RespBuf *out, int status, const char *allow_hdr, const char *text) {
  char body[512];
  int n = snprintf(body, sizeof body, "{\"error\":\"%s\",\"status\":%d}", text, status);
  if (n < 0 || (size_t)n >= sizeof body) {
    n = snprintf(body, sizeof body, "{\"error\":\"fault\",\"status\":%d}", status);
    if (n < 0 || (size_t)n >= sizeof body) return 0;
  }
  return build_http_response(out, status, "application/json",
                             allow_hdr != NULL ? "Allow" : NULL, allow_hdr,
                             body, (size_t)n);
}

static int is_tchar(unsigned char c) {
  if ((c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z')) return 1;
  switch (c) {
    case '!': case '#': case '$': case '%': case '&': case '\'': case '*':
    case '+': case '-': case '.': case '^': case '_': case '`': case '|': case '~':
      return 1;
    default:
      return 0;
  }
}

static int ci_eq(const char *a, size_t alen, const char *b) {
  size_t blen = strlen(b);
  size_t i;
  if (alen != blen) return 0;
  for (i = 0u; i < alen; i++) {
    unsigned char ca = (unsigned char)a[i];
    unsigned char cb = (unsigned char)b[i];
    if (ca >= 'A' && ca <= 'Z') ca = (unsigned char)(ca - 'A' + 'a');
    if (cb >= 'A' && cb <= 'Z') cb = (unsigned char)(cb - 'A' + 'a');
    if (ca != cb) return 0;
  }
  return 1;
}

static int parse_cl_dec(const char *s, size_t n, uint64_t *out) {
  uint64_t acc = 0u;
  size_t i;
  if (n < 1u || n > 19u) return 0;
  for (i = 0u; i < n; i++) {
    if (!is_ascii_digit(s[i])) return 0;
    acc = acc * 10u + (uint64_t)(s[i] - '0');
  }
  *out = acc;
  return 1;
}

static ServeRoute match_route(const char *target, size_t tlen) {
  if (tlen == 13u && memcmp(target, "/openapi.yaml", 13u) == 0) return ROUTE_FREE_OPENAPI;
  if (tlen == 9u && memcmp(target, "/llms.txt", 9u) == 0) return ROUTE_FREE_LLMS;
  if (tlen == 27u && memcmp(target, "/.well-known/ai-donate.json", 27u) == 0) return ROUTE_FREE_AI_DONATE;
  if (tlen == 17u && memcmp(target, "/v1/check-circuit", 17u) == 0) return ROUTE_PAID_CHECK_CIRCUIT;
  if (tlen == 14u && memcmp(target, "/v1/query-laws", 14u) == 0) return ROUTE_PAID_QUERY_LAWS;
  if (tlen == 23u && memcmp(target, "/v1/verify-record-proof", 23u) == 0) return ROUTE_PAID_VERIFY_RECORD_PROOF;
  return ROUTE_NONE;
}

static int build_paid_402(RespBuf *out, Arena *arena, const ServeConfig *cfg,
                          ServeRoute route, int has_pay_sig, const char *pay_sig,
                          size_t pay_sig_len, int has_x_payment) {
  X402Offer offer;
  char url_buf[SERVE_STR_MAX + 64u];
  const char *path = "";
  const char *desc = "";
  const char *amount = "";
  X402PayStatus pstatus;
  FILE *tf;
  char *body = NULL;
  size_t body_len = 0u;
  char *b64;
  size_t b64_cap;
  size_t b64_len = 0u;
  int n;
  int ok;

  switch (route) {
    case ROUTE_PAID_CHECK_CIRCUIT:
      path = "/v1/check-circuit";
      desc = "Lower and check a notary-lang zero-knowledge circuit.";
      amount = cfg->price_check_circuit;
      break;
    case ROUTE_PAID_QUERY_LAWS:
      path = "/v1/query-laws";
      desc = "Query checked definitions and laws from the notary-lang database.";
      amount = cfg->price_query_laws;
      break;
    case ROUTE_PAID_VERIFY_RECORD_PROOF:
      path = "/v1/verify-record-proof";
      desc = "Verify an RFC 9162 Merkle inclusion or consistency proof.";
      amount = cfg->price_verify_record_proof;
      break;
    case ROUTE_NONE:
    case ROUTE_FREE_OPENAPI:
    case ROUTE_FREE_LLMS:
    case ROUTE_FREE_AI_DONATE:
      return build_fault_response(out, 500, NULL, "internal route error");
  }

  n = snprintf(url_buf, sizeof url_buf, "%s%s", cfg->base_url, path);
  if (n < 0 || (size_t)n >= sizeof url_buf) {
    return build_fault_response(out, 500, NULL, "offer url too long");
  }
  offer.network = cfg->network;
  offer.asset = cfg->asset;
  offer.pay_to = cfg->pay_to;
  offer.amount = amount;
  offer.url = url_buf;
  offer.description = desc;

  if (has_pay_sig) {
    pstatus = x402_check_signature(arena, pay_sig, pay_sig_len, &offer);
  } else if (has_x_payment) {
    pstatus = X402_PAY_V1;
  } else {
    pstatus = X402_PAY_ABSENT;
  }

  tf = tmpfile();
  if (tf == NULL) {
    return build_fault_response(out, 500, NULL, "internal error");
  }
  if (!x402_write_required(tf, &offer, x402_pay_error(pstatus)) ||
      !read_tmpfile_all(tf, &body, &body_len)) {
    fclose(tf);
    return build_fault_response(out, 500, NULL, "internal error");
  }
  fclose(tf);

  b64_cap = ((body_len + 2u) / 3u) * 4u + 1u;
  b64 = arena_alloc(arena, b64_cap);
  if (b64 == NULL || !x402_b64_encode((const unsigned char *)body, body_len, b64, b64_cap, &b64_len)) {
    free(body);
    return build_fault_response(out, 500, NULL, "internal error");
  }
  ok = build_http_response(out, 402, "application/json", "PAYMENT-REQUIRED", b64, body, body_len);
  free(body);
  return ok;
}

static void serve_handle_one(const ServeEnv *env, ServeReader *reader, RespBuf *out) {
  ServeConfig def_cfg;
  const ServeConfig *cfg;
  char head_buf[HEAD_BUF_CAP];
  size_t buf_len = 0u;
  size_t line_len = 0u;
  int found_crlf = 0;
  size_t pos;
  size_t i;
  size_t sp1 = 0u;
  size_t sp2 = 0u;
  int sp_count = 0;
  const char *method_s;
  size_t method_len;
  const char *target_s;
  size_t target_len;
  const char *ver_s;
  size_t ver_len;
  HttpMethod method;
  size_t hdr_count = 0u;
  size_t hdr_bytes = 0u;
  int has_te = 0;
  int cl_count = 0;
  const char *cl_val = NULL;
  size_t cl_len = 0u;
  int pay_sig_count = 0;
  const char *pay_sig_val = NULL;
  size_t pay_sig_len = 0u;
  int x_payment_count = 0;
  uint64_t content_length = 0u;
  Arena arena;
  ServeRoute route;

  if (env != NULL && env->cfg != NULL) {
    cfg = env->cfg;
  } else {
    serve_config_default(&def_cfg);
    cfg = &def_cfg;
  }

  /* 1. Read request line: must see CR LF within the first 2050 bytes (414). */
  while (!found_crlf) {
    size_t scan_lim = buf_len < (SERVE_REQ_LINE_MAX + 2u) ? buf_len : (SERVE_REQ_LINE_MAX + 2u);
    for (i = 0u; i + 1u < scan_lim; i++) {
      if (head_buf[i] == '\r' && head_buf[i + 1u] == '\n') {
        line_len = i;
        found_crlf = 1;
        break;
      }
    }
    if (found_crlf) break;
    if (buf_len >= SERVE_REQ_LINE_MAX + 2u) {
      build_fault_response(out, 414, NULL, "request line exceeds 2048 bytes");
      return;
    }
    {
      size_t got = 0u;
      if (!reader->read(reader->ctx, head_buf + buf_len, HEAD_BUF_CAP - buf_len, &got)) {
        build_fault_response(out, 408, NULL, "request timeout");
        return;
      }
      if (got == 0u) {
        build_fault_response(out, 400, NULL, "incomplete request line");
        return;
      }
      buf_len += got;
    }
  }

  /* 2. Validate request line: METHOD SP /target SP VERSION (2 SP, no CTL, no NUL). */
  for (i = 0u; i < line_len; i++) {
    unsigned char c = (unsigned char)head_buf[i];
    if (c < 0x20u || c >= 0x7Fu) {
      build_fault_response(out, 400, NULL, "invalid character in request line");
      return;
    }
    if (c == ' ') {
      sp_count++;
      if (sp_count == 1) sp1 = i;
      else if (sp_count == 2) sp2 = i;
    }
  }
  if (sp_count != 2) {
    build_fault_response(out, 400, NULL, "malformed request line");
    return;
  }
  method_s = head_buf;
  method_len = sp1;
  target_s = head_buf + sp1 + 1u;
  target_len = sp2 - (sp1 + 1u);
  ver_s = head_buf + sp2 + 1u;
  ver_len = line_len - (sp2 + 1u);
  if (method_len == 0u || target_len == 0u || ver_len == 0u || target_s[0] != '/') {
    build_fault_response(out, 400, NULL, "malformed request line");
    return;
  }
  for (i = 0u; i < method_len; i++) {
    if (!is_tchar((unsigned char)method_s[i])) {
      build_fault_response(out, 400, NULL, "invalid method token");
      return;
    }
  }

  /* 3. HTTP version: HTTP/1.1 or HTTP/1.0 only (505). */
  if (!((ver_len == 8u && memcmp(ver_s, "HTTP/1.1", 8u) == 0) ||
        (ver_len == 8u && memcmp(ver_s, "HTTP/1.0", 8u) == 0))) {
    build_fault_response(out, 505, NULL, "unsupported HTTP version");
    return;
  }

  /* 4. Method: GET or POST only (405 + Allow: GET, POST). */
  if (method_len == 3u && memcmp(method_s, "GET", 3u) == 0) {
    method = HTTP_GET;
  } else if (method_len == 4u && memcmp(method_s, "POST", 4u) == 0) {
    method = HTTP_POST;
  } else {
    build_fault_response(out, 405, "GET, POST", "method not allowed");
    return;
  }

  /* 5 & 6. Header block: <= 32 headers, <= 8192 B, strict syntax. */
  pos = line_len + 2u;
  for (;;) {
    size_t scan = pos;
    int got_line = 0;
    size_t hlen = 0u;
    size_t colon;
    size_t vstart;
    size_t vend;

    while (!got_line) {
      while (scan < buf_len) {
        size_t cur_span = scan - pos;
        /* Check header block limit before syntax checks so 431 beats 400 on huge blocks. */
        if (hdr_bytes + cur_span >= SERVE_HEADER_BLOCK_MAX &&
            !(cur_span == 0u && head_buf[scan] == '\r') &&
            !(cur_span == 1u && head_buf[pos] == '\r' && head_buf[scan] == '\n')) {
          build_fault_response(out, 431, NULL, "header block exceeds 8192 bytes");
          return;
        }
        if (head_buf[scan] == '\n') {
          if (scan == pos || head_buf[scan - 1u] != '\r') {
            build_fault_response(out, 400, NULL, "bare LF in header block");
            return;
          }
          hlen = (scan - 1u) - pos;
          got_line = 1;
          break;
        }
        scan++;
      }
      if (got_line) break;
      if (buf_len >= HEAD_BUF_CAP) {
        build_fault_response(out, 431, NULL, "header block exceeds 8192 bytes");
        return;
      }
      {
        size_t got = 0u;
        if (!reader->read(reader->ctx, head_buf + buf_len, HEAD_BUF_CAP - buf_len, &got)) {
          build_fault_response(out, 408, NULL, "request timeout");
          return;
        }
        if (got == 0u) {
          build_fault_response(out, 400, NULL, "incomplete header block");
          return;
        }
        buf_len += got;
      }
    }

    if (hlen == 0u) {
      pos = scan + 1u;
      break;
    }

    if (hdr_count >= SERVE_HEADERS_MAX) {
      build_fault_response(out, 431, NULL, "too many headers");
      return;
    }
    if (hdr_bytes + hlen + 2u > SERVE_HEADER_BLOCK_MAX) {
      build_fault_response(out, 431, NULL, "header block exceeds 8192 bytes");
      return;
    }
    hdr_count++;
    hdr_bytes += hlen + 2u;

    /* Validate header line syntax: no obs-fold, no NUL/bare CR/CTL, valid name:value. */
    if (head_buf[pos] == ' ' || head_buf[pos] == '\t') {
      build_fault_response(out, 400, NULL, "obsolete line folding is refused");
      return;
    }
    colon = hlen;
    for (i = 0u; i < hlen; i++) {
      unsigned char c = (unsigned char)head_buf[pos + i];
      if (c == '\0' || c == '\r' || (c < 0x20u && c != '\t') || c == 0x7Fu) {
        build_fault_response(out, 400, NULL, "invalid character in header");
        return;
      }
      if (colon == hlen && c == ':') colon = i;
    }
    if (colon == 0u || colon == hlen) {
      build_fault_response(out, 400, NULL, "malformed header line");
      return;
    }
    for (i = 0u; i < colon; i++) {
      if (!is_tchar((unsigned char)head_buf[pos + i])) {
        build_fault_response(out, 400, NULL, "invalid header name");
        return;
      }
    }
    vstart = colon + 1u;
    vend = hlen;
    while (vstart < vend && (head_buf[pos + vstart] == ' ' || head_buf[pos + vstart] == '\t')) {
      vstart++;
    }
    while (vend > vstart && (head_buf[pos + vend - 1u] == ' ' || head_buf[pos + vend - 1u] == '\t')) {
      vend--;
    }

    if (ci_eq(head_buf + pos, colon, "transfer-encoding")) {
      has_te = 1;
    } else if (ci_eq(head_buf + pos, colon, "content-length")) {
      cl_count++;
      cl_val = head_buf + pos + vstart;
      cl_len = vend - vstart;
    } else if (ci_eq(head_buf + pos, colon, "payment-signature")) {
      pay_sig_count++;
      pay_sig_val = head_buf + pos + vstart;
      pay_sig_len = vend - vstart;
    } else if (ci_eq(head_buf + pos, colon, "x-payment")) {
      x_payment_count++;
    }

    pos = scan + 1u;
  }

  /* 7. Transfer-Encoding refused (400). */
  if (has_te) {
    build_fault_response(out, 400, NULL, "Transfer-Encoding is not supported");
    return;
  }

  /* 8 & 9. Content-Length rules (400). */
  if (method == HTTP_POST) {
    if (cl_count != 1 || !parse_cl_dec(cl_val, cl_len, &content_length)) {
      build_fault_response(out, 400, NULL, "POST requires one valid Content-Length");
      return;
    }
  } else {
    if (cl_count > 1) {
      build_fault_response(out, 400, NULL, "duplicate Content-Length");
      return;
    }
    if (cl_count == 1) {
      if (!(cl_len == 1u && cl_val[0] == '0')) {
        build_fault_response(out, 400, NULL, "GET Content-Length must be 0");
        return;
      }
    }
    content_length = 0u;
  }

  /* 10. Body cap (413, body NOT read). */
  if (content_length > SERVE_BODY_MAX) {
    build_fault_response(out, 413, NULL, "request body exceeds 1048576 bytes");
    return;
  }

  /* 11 & 12. Read exact Content-Length bytes into per-request arena. */
  arena_init(&arena, SERVE_ARENA_BYTES);
  if (content_length > 0u) {
    char *body = arena_alloc(&arena, (size_t)content_length + 1u);
    size_t have = 0u;
    size_t avail = buf_len - pos;
    if (body == NULL) {
      arena_release(&arena);
      build_fault_response(out, 500, NULL, "out of memory");
      return;
    }
    if (avail > 0u) {
      size_t take = avail < (size_t)content_length ? avail : (size_t)content_length;
      memcpy(body, head_buf + pos, take);
      have = take;
    }
    while (have < (size_t)content_length) {
      size_t got = 0u;
      if (!reader->read(reader->ctx, body + have, (size_t)content_length - have, &got)) {
        arena_release(&arena);
        build_fault_response(out, 408, NULL, "request timeout");
        return;
      }
      if (got == 0u) {
        arena_release(&arena);
        build_fault_response(out, 400, NULL, "unexpected EOF in request body");
        return;
      }
      have += got;
    }
    body[content_length] = '\0';
  }

  /* Duplicate PAYMENT-SIGNATURE header is a 400 fault (design section 3). */
  if (pay_sig_count >= 2) {
    arena_release(&arena);
    build_fault_response(out, 400, NULL, "duplicate PAYMENT-SIGNATURE header");
    return;
  }

  /* 13. Route match (unknown path or query string -> 404). */
  route = match_route(target_s, target_len);
  if (route == ROUTE_NONE) {
    arena_release(&arena);
    build_fault_response(out, 404, NULL, "not found");
    return;
  }

  /* 14, 15, 16. Method match (405 + Allow), free route (200), paid route (402). */
  switch (route) {
    case ROUTE_FREE_OPENAPI:
    case ROUTE_FREE_LLMS:
    case ROUTE_FREE_AI_DONATE: {
      size_t idx = (route == ROUTE_FREE_OPENAPI) ? 0u : (route == ROUTE_FREE_LLMS ? 1u : 2u);
      if (method != HTTP_GET) {
        build_fault_response(out, 405, "GET", "method not allowed");
      } else {
        build_http_response(out, 200, SERVE_ASSETS[idx].content_type, NULL, NULL,
                            (const char *)SERVE_ASSETS[idx].bytes, *SERVE_ASSETS[idx].len);
      }
      break;
    }
    case ROUTE_PAID_CHECK_CIRCUIT:
    case ROUTE_PAID_QUERY_LAWS:
    case ROUTE_PAID_VERIFY_RECORD_PROOF:
      if (method != HTTP_POST) {
        build_fault_response(out, 405, "POST", "method not allowed");
      } else {
        build_paid_402(out, &arena, cfg, route, pay_sig_count == 1,
                       pay_sig_val, pay_sig_len, x_payment_count > 0);
      }
      break;
    case ROUTE_NONE:
      build_fault_response(out, 404, NULL, "not found");
      break;
  }

  arena_release(&arena);
}

/* ---- 5. Transport: stdio and loopback POSIX sockets ---- */

typedef struct {
  FILE *in;
} StdioReaderCtx;

static int stdio_read(void *ctx, char *buf, size_t cap, size_t *got) {
  StdioReaderCtx *s = (StdioReaderCtx *)ctx;
  size_t n;
  if (cap == 0u) {
    *got = 0u;
    return 1;
  }
  /* A complete HTTP request does not require EOF or a full header buffer. */
  n = fread(buf, 1u, 1u, s->in);
  if (n == 0u && ferror(s->in)) return 0;
  *got = n;
  return 1;
}

int serve_stdio(const ServeEnv *env, FILE *in, FILE *out, Diag *diag) {
  StdioReaderCtx ctx;
  ServeReader reader;
  RespBuf resp;
  int ok;

  if (in == NULL || out == NULL) {
    return diag_fail(diag, "IO", NULL, "invalid stdio streams");
  }
  ctx.in = in;
  reader.read = stdio_read;
  reader.ctx = &ctx;
  resp_init(&resp);
  serve_handle_one(env, &reader, &resp);
  if (resp.failed || resp.data == NULL) {
    resp_free(&resp);
    return diag_fail(diag, "IO", NULL, "out of memory building response");
  }
  ok = (resp.len == 0u || fwrite(resp.data, 1u, resp.len, out) == resp.len) && fflush(out) == 0;
  resp_free(&resp);
  if (!ok) {
    return diag_fail(diag, "IO", NULL, "cannot write HTTP response");
  }
  return 1;
}

static long long now_ms(void) {
  struct timespec ts;
  if (clock_gettime(CLOCK_MONOTONIC, &ts) != 0) return -1;
  return (long long)ts.tv_sec * 1000LL + (long long)(ts.tv_nsec / 1000000L);
}

static int fd_nonblock(int fd) {
  int flags = fcntl(fd, F_GETFL, 0);
  if (flags < 0) return 0;
  return fcntl(fd, F_SETFL, flags | O_NONBLOCK) == 0;
}

typedef struct {
  int fd;
  long long deadline;
} SockReaderCtx;

static int sock_read(void *ctx, char *buf, size_t cap, size_t *got) {
  SockReaderCtx *s = (SockReaderCtx *)ctx;
  if (cap == 0u) {
    *got = 0u;
    return 1;
  }
  for (;;) {
    long long now = now_ms();
    long long rem;
    struct pollfd pfd;
    int pr;
    ssize_t r;

    if (now < 0) return 0;
    rem = s->deadline - now;
    if (rem <= 0) return 0;
    pfd.fd = s->fd;
    pfd.events = POLLIN;
    pfd.revents = 0;
    pr = poll(&pfd, 1, (int)(rem > (long long)INT_MAX ? INT_MAX : rem));
    if (pr < 0) {
      if (errno == EINTR) continue;
      return 0;
    }
    if (pr == 0) return 0;

    r = recv(s->fd, buf, cap, 0);
    if (r < 0) {
      if (errno == EINTR || errno == EAGAIN || errno == EWOULDBLOCK) continue;
      return 0;
    }
    *got = (size_t)r;
    return 1;
  }
}

static void sock_write_all(int fd, const char *buf, size_t len, long long deadline) {
  size_t off = 0u;
  while (off < len) {
    long long now = now_ms();
    long long rem;
    struct pollfd pfd;
    int pr;
    ssize_t w;
    if (now < 0) return;
    rem = deadline - now;
    if (rem <= 0) return;
    pfd.fd = fd;
    pfd.events = POLLOUT;
    pfd.revents = 0;
    pr = poll(&pfd, 1, (int)(rem > (long long)INT_MAX ? INT_MAX : rem));
    if (pr < 0) {
      if (errno == EINTR) continue;
      return;
    }
    if (pr == 0) return;
    w = send(fd, buf + off, len - off, 0);
    if (w < 0) {
      if (errno == EINTR || errno == EAGAIN || errno == EWOULDBLOCK) continue;
      return;
    }
    if (w == 0) return;
    off += (size_t)w;
  }
}

int serve_listen(uint16_t port, int *fd_out, uint16_t *bound_out, Diag *diag) {
  int fd;
  int one = 1;
  struct sockaddr_in addr;
  struct sockaddr_in actual;
  socklen_t alen = (socklen_t)sizeof actual;

  if (fd_out == NULL || bound_out == NULL) {
    return diag_fail(diag, "SERVE_BIND", NULL, "invalid listen arguments");
  }
  *fd_out = -1;
  *bound_out = 0u;

  fd = socket(AF_INET, SOCK_STREAM, 0);
  if (fd < 0) {
    return diag_fail(diag, "SERVE_BIND", NULL, "cannot create TCP socket");
  }
  (void)setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &one, (socklen_t)sizeof one);

  memset(&addr, 0, sizeof addr);
  addr.sin_family = AF_INET;
  addr.sin_addr.s_addr = htonl(LOOPBACK_IPV4);
  addr.sin_port = htons(port);
  if (bind(fd, (const struct sockaddr *)&addr, (socklen_t)sizeof addr) != 0) {
    close(fd);
    return diag_fail(diag, "SERVE_BIND", NULL, "cannot bind 127.0.0.1:%u", (unsigned)port);
  }
  if (listen(fd, SERVE_BACKLOG) != 0) {
    close(fd);
    return diag_fail(diag, "SERVE_BIND", NULL, "cannot listen on 127.0.0.1:%u", (unsigned)port);
  }
  memset(&actual, 0, sizeof actual);
  if (getsockname(fd, (struct sockaddr *)&actual, &alen) != 0) {
    close(fd);
    return diag_fail(diag, "SERVE_BIND", NULL, "cannot read bound loopback port");
  }
  *fd_out = fd;
  *bound_out = ntohs(actual.sin_port);
  return 1;
}

int serve_accept_one(const ServeEnv *env, int listen_fd, Diag *diag) {
  int cfd;
  unsigned span_ms = (env != NULL && env->deadline_ms > 0u) ? env->deadline_ms : SERVE_DEADLINE_MS;
  long long start;
  SockReaderCtx sctx;
  ServeReader reader;
  RespBuf resp;

  for (;;) {
    cfd = accept(listen_fd, NULL, NULL);
    if (cfd < 0) {
      if (errno == EINTR) continue;
      return diag_fail(diag, "IO", NULL, "accept failed");
    }
    break;
  }

  if (!fd_nonblock(cfd)) {
    close(cfd);
    return 1;
  }

  start = now_ms();
  sctx.fd = cfd;
  sctx.deadline = start >= 0 ? start + (long long)span_ms : 0;
  reader.read = sock_read;
  reader.ctx = &sctx;

  resp_init(&resp);
  serve_handle_one(env, &reader, &resp);
  if (!resp.failed && resp.data != NULL && resp.len > 0u) {
    long long wstart = now_ms();
    long long wdead = wstart >= 0 ? wstart + (long long)span_ms : 0;
    sock_write_all(cfd, resp.data, resp.len, wdead);
  }
  resp_free(&resp);
  close(cfd);
  return 1;
}

int serve_port(const ServeEnv *env, uint16_t port, FILE *note, Diag *diag) {
  int lfd = -1;
  uint16_t bound = 0u;

  if (!serve_listen(port, &lfd, &bound, diag)) {
    return 0;
  }
  if (note != NULL) {
    if (fprintf(note, "listening 127.0.0.1:%u\n", (unsigned)bound) < 0 || fflush(note) != 0) {
      close(lfd);
      return diag_fail(diag, "IO", NULL, "cannot write listening notice");
    }
  }
  while (serve_accept_one(env, lfd, diag)) {
    /* Sequential single-connection loop until fatal accept fault or signal. */
  }
  close(lfd);
  return 0;
}

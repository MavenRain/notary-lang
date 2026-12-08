/* Offline discovery, OpenAPI, funding, and ai-donate validator (notary-lang S11 U3).
 * Usage: build/disctool ROOT BADDIR
 * C99 and TinyCC safe: no 128-bit ints, no default in enum switches, no dirent/fork/net. */
#include <ctype.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "front/base.h"
#include "jsonin.h"

#define DISC_FILE_MAX_BYTES 131072u
#define DISC_ARENA_BYTES ((size_t)8 << 20)
#define DISC_PATH_MAX 1024u
#define DISC_TEXT_MAX 256u

typedef struct {
  char *bytes;
  size_t len;
} Blob;

typedef enum {
  DISC_OK,
  DISC_SERVER_JSON,
  DISC_SERVER_SCHEMA,
  DISC_SERVER_NAME,
  DISC_SERVER_DESC,
  DISC_SERVER_VERSION,
  DISC_SERVER_META,
  DISC_OPENAPI_JSON,
  DISC_OPENAPI_VERSION,
  DISC_OPENAPI_INFO,
  DISC_OPENAPI_ROUTE,
  DISC_OPENAPI_FREE,
  DISC_OPENAPI_402,
  DISC_OPENAPI_PAYMENT_REQUIRED,
  DISC_OPENAPI_PAYMENT_RESPONSE,
  DISC_OPENAPI_SIGNATURE,
  DISC_OPENAPI_X402,
  DISC_OPENAPI_SCHEMA,
  DISC_LLMS_ASCII,
  DISC_LLMS_H1,
  DISC_LLMS_SUMMARY,
  DISC_LLMS_H2,
  DISC_LLMS_LINK,
  DISC_LLMS_PLACEHOLDER,
  DISC_FUNDING_JSON,
  DISC_FUNDING_VERSION,
  DISC_FUNDING_ENTITY,
  DISC_FUNDING_PROJECTS,
  DISC_FUNDING_CHANNELS,
  DISC_FUNDING_PLANS,
  DISC_DONATE_JSON,
  DISC_DONATE_VERSION,
  DISC_DONATE_PLACEHOLDER,
  DISC_DONATE_POLICY,
  DISC_DONATE_CHANNELS,
  DISC_SERVE_JSON,
  DISC_CROSS_PRICE,
  DISC_CROSS_PAYTO,
  DISC_CROSS_NETWORK,
  DISC_CROSS_ASSET,
  DISC_CROSS_URL
} DiscCode;

typedef enum {
  SLOT_SERVER,
  SLOT_OPENAPI,
  SLOT_LLMS,
  SLOT_FUNDING,
  SLOT_DONATE
} DiscSlot;

typedef struct {
  const char *root;
  const char *version;
  Blob server;
  Blob openapi;
  Blob llms;
  Blob funding;
  Blob donate;
  Blob serve_cfg;
} DiscSet;

typedef enum {
  LL_BLANK,
  LL_H1,
  LL_H2,
  LL_QUOTE,
  LL_ITEM,
  LL_TEXT,
  LL_BAD
} LineKind;

typedef struct {
  const char *path;
  const char *ctype;
} FreeRouteWant;

typedef struct {
  const char *path;
  const char *price_key;
} PaidRouteWant;

typedef struct {
  const char *fixture;
  DiscSlot slot;
  DiscCode want;
} NegCase;

static const FreeRouteWant FREE_ROUTES[3] = {
  {"/openapi.yaml", "application/yaml"},
  {"/llms.txt", "text/plain; charset=utf-8"},
  {"/.well-known/ai-donate.json", "application/json"}
};

static const PaidRouteWant PAID_ROUTES[3] = {
  {"/v1/check-circuit", "check-circuit"},
  {"/v1/query-laws", "query-laws"},
  {"/v1/verify-record-proof", "verify-record-proof"}
};

static const char *const REQUIRED_LLMS_LINKS[5] = {
  "server.json",
  "docs/openapi.yaml",
  "docs/serve.example.json",
  "funding.json",
  ".well-known/ai-donate.json"
};

static const NegCase NEG_CASES[17] = {
  {"server-malformed.json", SLOT_SERVER, DISC_SERVER_JSON},
  {"server-bad-schema.json", SLOT_SERVER, DISC_SERVER_SCHEMA},
  {"server-bad-name.json", SLOT_SERVER, DISC_SERVER_NAME},
  {"openapi-bad-version.yaml", SLOT_OPENAPI, DISC_OPENAPI_VERSION},
  {"openapi-missing-route.yaml", SLOT_OPENAPI, DISC_OPENAPI_ROUTE},
  {"openapi-missing-402.yaml", SLOT_OPENAPI, DISC_OPENAPI_402},
  {"openapi-missing-payment-required.yaml", SLOT_OPENAPI, DISC_OPENAPI_PAYMENT_REQUIRED},
  {"openapi-price-drift.yaml", SLOT_OPENAPI, DISC_CROSS_PRICE},
  {"llms-no-h1.txt", SLOT_LLMS, DISC_LLMS_H1},
  {"llms-dead-link.txt", SLOT_LLMS, DISC_LLMS_LINK},
  {"llms-no-placeholder.txt", SLOT_LLMS, DISC_LLMS_PLACEHOLDER},
  {"funding-bad-version.json", SLOT_FUNDING, DISC_FUNDING_VERSION},
  {"funding-no-project.json", SLOT_FUNDING, DISC_FUNDING_PROJECTS},
  {"donate-not-placeholder.json", SLOT_DONATE, DISC_DONATE_PLACEHOLDER},
  {"donate-bad-payto.json", SLOT_DONATE, DISC_CROSS_PAYTO},
  {"donate-bad-network.json", SLOT_DONATE, DISC_CROSS_NETWORK},
  {"funding-bad-license.json", SLOT_FUNDING, DISC_FUNDING_PROJECTS}
};

static const char *disc_code_name(DiscCode c) {
  switch (c) {
    case DISC_OK: return "DISC_OK";
    case DISC_SERVER_JSON: return "SERVER_JSON";
    case DISC_SERVER_SCHEMA: return "SERVER_SCHEMA";
    case DISC_SERVER_NAME: return "SERVER_NAME";
    case DISC_SERVER_DESC: return "SERVER_DESC";
    case DISC_SERVER_VERSION: return "SERVER_VERSION";
    case DISC_SERVER_META: return "SERVER_META";
    case DISC_OPENAPI_JSON: return "OPENAPI_JSON";
    case DISC_OPENAPI_VERSION: return "OPENAPI_VERSION";
    case DISC_OPENAPI_INFO: return "OPENAPI_INFO";
    case DISC_OPENAPI_ROUTE: return "OPENAPI_ROUTE";
    case DISC_OPENAPI_FREE: return "OPENAPI_FREE";
    case DISC_OPENAPI_402: return "OPENAPI_402";
    case DISC_OPENAPI_PAYMENT_REQUIRED: return "OPENAPI_PAYMENT_REQUIRED";
    case DISC_OPENAPI_PAYMENT_RESPONSE: return "OPENAPI_PAYMENT_RESPONSE";
    case DISC_OPENAPI_SIGNATURE: return "OPENAPI_SIGNATURE";
    case DISC_OPENAPI_X402: return "OPENAPI_X402";
    case DISC_OPENAPI_SCHEMA: return "OPENAPI_SCHEMA";
    case DISC_LLMS_ASCII: return "LLMS_ASCII";
    case DISC_LLMS_H1: return "LLMS_H1";
    case DISC_LLMS_SUMMARY: return "LLMS_SUMMARY";
    case DISC_LLMS_H2: return "LLMS_H2";
    case DISC_LLMS_LINK: return "LLMS_LINK";
    case DISC_LLMS_PLACEHOLDER: return "LLMS_PLACEHOLDER";
    case DISC_FUNDING_JSON: return "FUNDING_JSON";
    case DISC_FUNDING_VERSION: return "FUNDING_VERSION";
    case DISC_FUNDING_ENTITY: return "FUNDING_ENTITY";
    case DISC_FUNDING_PROJECTS: return "FUNDING_PROJECTS";
    case DISC_FUNDING_CHANNELS: return "FUNDING_CHANNELS";
    case DISC_FUNDING_PLANS: return "FUNDING_PLANS";
    case DISC_DONATE_JSON: return "DONATE_JSON";
    case DISC_DONATE_VERSION: return "DONATE_VERSION";
    case DISC_DONATE_PLACEHOLDER: return "DONATE_PLACEHOLDER";
    case DISC_DONATE_POLICY: return "DONATE_POLICY";
    case DISC_DONATE_CHANNELS: return "DONATE_CHANNELS";
    case DISC_SERVE_JSON: return "SERVE_JSON";
    case DISC_CROSS_PRICE: return "CROSS_PRICE";
    case DISC_CROSS_PAYTO: return "CROSS_PAYTO";
    case DISC_CROSS_NETWORK: return "CROSS_NETWORK";
    case DISC_CROSS_ASSET: return "CROSS_ASSET";
    case DISC_CROSS_URL: return "CROSS_URL";
  }
  return "UNKNOWN";
}

/* ---- 1. File IO and ASCII helpers ---- */

static int join_path(char *dst, size_t cap, const char *dir, const char *rel) {
  int n = snprintf(dst, cap, "%s/%s", dir, rel);
  return n > 0 && (size_t)n < cap;
}

static int read_blob(const char *path, Blob *b) {
  FILE *f = fopen(path, "rb");
  int rerr = 0;
  b->bytes = NULL;
  b->len = 0u;
  if (f == NULL) return 0;
  b->bytes = (char *)malloc(DISC_FILE_MAX_BYTES + 2u);
  if (b->bytes != NULL) {
    b->len = fread(b->bytes, 1u, DISC_FILE_MAX_BYTES + 1u, f);
    rerr = ferror(f);
  }
  fclose(f);
  if (b->bytes == NULL || rerr != 0 || b->len > DISC_FILE_MAX_BYTES) {
    free(b->bytes);
    b->bytes = NULL;
    b->len = 0u;
    return 0;
  }
  b->bytes[b->len] = '\0';
  return 1;
}

static int file_exists(const char *path) {
  FILE *f = fopen(path, "rb");
  if (f == NULL) return 0;
  fclose(f);
  return 1;
}

static int is_plain_ascii(const Blob *b) {
  size_t i;
  if (b == NULL || b->bytes == NULL) return 0;
  for (i = 0u; i < b->len; i++) {
    unsigned char c = (unsigned char)b->bytes[i];
    if (c != '\n' && (c < 0x20u || c > 0x7eu)) return 0;
  }
  return 1;
}

static int contains_ci(const char *hay, size_t hay_len, const char *needle) {
  size_t nlen = strlen(needle);
  size_t i;
  size_t j;
  if (nlen == 0u) return 1;
  if (hay == NULL || hay_len < nlen) return 0;
  for (i = 0u; i + nlen <= hay_len; i++) {
    int match = 1;
    for (j = 0u; j < nlen; j++) {
      int a = tolower((unsigned char)hay[i + j]);
      int b = tolower((unsigned char)needle[j]);
      if (a != b) {
        match = 0;
        break;
      }
    }
    if (match) return 1;
  }
  return 0;
}

static int contains_price_token(const char *hay, size_t hay_len, const char *needle) {
  size_t nlen = strlen(needle);
  size_t i;
  if (nlen == 0u) return 1;
  if (hay == NULL || hay_len < nlen) return 0;
  for (i = 0u; i + nlen <= hay_len; i++) {
    if (memcmp(hay + i, needle, nlen) == 0) {
      if (i + nlen == hay_len || hay[i + nlen] < '0' || hay[i + nlen] > '9') {
        return 1;
      }
    }
  }
  return 0;
}

/* Reads V from ROOT/src/mcp.c serverInfo version. */
static int mcp_version(const char *root, char *out, size_t cap) {
  static const char NEEDLE[] =
    "\\\"serverInfo\\\":{\\\"name\\\":\\\"notary-langc\\\",\\\"version\\\":\\\"";
  char path[DISC_PATH_MAX];
  Blob src;
  const char *hit = NULL;
  const char *p = NULL;
  size_t n = 0u;
  int ok = 0;
  if (!join_path(path, sizeof path, root, "src/mcp.c")) return 0;
  if (!read_blob(path, &src)) return 0;
  hit = strstr(src.bytes, NEEDLE);
  if (hit != NULL) {
    p = hit + (sizeof NEEDLE - 1u);
    n = strspn(p, "0123456789abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ._-");
    ok = n > 0u && n < cap && p[n] == '\\' && p[n + 1u] == '"';
    if (ok) {
      memcpy(out, p, n);
      out[n] = '\0';
    }
  }
  free(src.bytes);
  return ok;
}

/* ---- 2. JSON helpers ---- */

static int is_kind(const JsonValue *v, JsonKind kind) {
  return v != NULL && v->kind == kind;
}

static int is_nonempty_str(const JsonValue *v) {
  return is_kind(v, JSON_STRING) && !jsonin_has_nul(v) && v->len > 0u;
}

static int str_is(const JsonValue *v, const char *want) {
  size_t wlen;
  if (!is_kind(v, JSON_STRING) || want == NULL || jsonin_has_nul(v)) return 0;
  wlen = strlen(want);
  if (v->len != wlen) return 0;
  if (wlen == 0u) return 1;
  return memcmp(v->text, want, wlen) == 0;
}

static int str_eq_jv(const JsonValue *a, const JsonValue *b) {
  if (!is_kind(a, JSON_STRING) || !is_kind(b, JSON_STRING)) return 0;
  if (jsonin_has_nul(a) || jsonin_has_nul(b)) return 0;
  if (a->len != b->len) return 0;
  if (a->len == 0u) return 1;
  return memcmp(a->text, b->text, a->len) == 0;
}

static int num_is(const JsonValue *v, const char *want) {
  size_t wlen;
  if (!is_kind(v, JSON_NUMBER) || want == NULL) return 0;
  wlen = strlen(want);
  return v->len == wlen && memcmp(v->text, want, wlen) == 0;
}

static const JsonValue *mem(const JsonValue *v, const char *name) {
  return is_kind(v, JSON_OBJECT) ? jsonin_get(v, name) : NULL;
}

static const JsonValue *at(const JsonValue *v, const char *a, const char *b,
                           const char *c, const char *d) {
  const char *names[4];
  size_t i;
  names[0] = a;
  names[1] = b;
  names[2] = c;
  names[3] = d;
  for (i = 0u; i < 4u && names[i] != NULL; i++) {
    v = mem(v, names[i]);
  }
  return v;
}

static int has_str(const JsonValue *arr, const char *want) {
  const JsonValue *it;
  if (!is_kind(arr, JSON_ARRAY)) return 0;
  for (it = arr->first; it != NULL; it = it->next) {
    if (str_is(it, want)) return 1;
  }
  return 0;
}

static const JsonValue *parse_obj(Arena *arena, const Blob *b) {
  const JsonValue *root = NULL;
  if (!is_plain_ascii(b)) return NULL;
  if (jsonin_parse(arena, b->bytes, b->len, &root) != JSONIN_OK) return NULL;
  if (!is_kind(root, JSON_OBJECT)) return NULL;
  return root;
}

/* Resolves at most one local #/components/SECTION/NAME $ref hop. */
static const JsonValue *resolve_ref(const JsonValue *oa, const JsonValue *v,
                                    const char *section) {
  const JsonValue *ref;
  char prefix[64];
  char name[DISC_TEXT_MAX];
  size_t plen;
  size_t nlen;
  int pn;
  if (!is_kind(v, JSON_OBJECT)) return NULL;
  ref = mem(v, "$ref");
  if (ref == NULL) return v;
  if (!is_kind(ref, JSON_STRING) || jsonin_has_nul(ref)) return NULL;
  pn = snprintf(prefix, sizeof prefix, "#/components/%s/", section);
  if (pn <= 0 || (size_t)pn >= sizeof prefix) return NULL;
  plen = (size_t)pn;
  if (ref->len <= plen || memcmp(ref->text, prefix, plen) != 0) return NULL;
  nlen = ref->len - plen;
  if (nlen >= sizeof name) return NULL;
  memcpy(name, ref->text + plen, nlen);
  name[nlen] = '\0';
  if (strchr(name, '/') != NULL) return NULL;
  return at(oa, "components", section, name, NULL);
}

/* Converts a 6-decimal USDC atomic string (e.g. "50000") to USD text ("0.05"). */
static int usdc_to_usd(const JsonValue *amt, char *out, size_t cap) {
  uint64_t val = 0u;
  uint64_t whole;
  uint64_t frac;
  size_t i;
  int n;
  if (!is_nonempty_str(amt) || amt->len > 18u) return 0;
  for (i = 0u; i < amt->len; i++) {
    unsigned char c = (unsigned char)amt->text[i];
    if (c < '0' || c > '9') return 0;
    val = val * 10u + (uint64_t)(c - '0');
  }
  whole = val / 1000000u;
  frac = val % 1000000u;
  if ((frac % 10000u) != 0u) return 0;
  n = snprintf(out, cap, "%llu.%02llu",
               (unsigned long long)whole,
               (unsigned long long)(frac / 10000u));
  return n > 0 && (size_t)n < cap;
}

/* ---- 3. Individual file validators ---- */

static DiscCode check_server(const JsonValue *srv, const char *version) {
  const JsonValue *name;
  const JsonValue *desc;
  const JsonValue *repo;
  const JsonValue *pub;
  const JsonValue *args;

  if (!str_is(mem(srv, "$schema"),
              "https://static.modelcontextprotocol.io/schemas/2025-12-11/server.schema.json")) {
    return DISC_SERVER_SCHEMA;
  }
  name = mem(srv, "name");
  if (!str_is(name, "io.github.MavenRain/notary-lang")) {
    return DISC_SERVER_NAME;
  }

  desc = mem(srv, "description");
  if (!is_nonempty_str(desc) || desc->len > 100u) {
    return DISC_SERVER_DESC;
  }
  if (!str_is(mem(srv, "version"), version)) {
    return DISC_SERVER_VERSION;
  }
  repo = mem(srv, "repository");
  if (!str_is(mem(repo, "url"), "https://github.com/MavenRain/notary-lang") ||
      !str_is(mem(repo, "source"), "github")) {
    return DISC_SERVER_META;
  }
  pub = at(srv, "_meta", "io.modelcontextprotocol.registry/publisher-provided", NULL, NULL);
  args = mem(pub, "args");
  if (!str_is(mem(pub, "transport"), "stdio") ||
      !str_is(mem(pub, "command"), "langc") ||
      !has_str(args, "mcp")) {
    return DISC_SERVER_META;
  }
  return DISC_OK;
}

static int paid_has_sig_param(const JsonValue *oa, const JsonValue *op) {
  const JsonValue *params = mem(op, "parameters");
  const JsonValue *it;
  if (!is_kind(params, JSON_ARRAY)) return 0;
  for (it = params->first; it != NULL; it = it->next) {
    const JsonValue *p = resolve_ref(oa, it, "parameters");
    if (str_is(mem(p, "in"), "header") && str_is(mem(p, "name"), "PAYMENT-SIGNATURE")) {
      return 1;
    }
  }
  return 0;
}

static DiscCode check_openapi(const JsonValue *oa, const char *version) {
  const JsonValue *info;
  const JsonValue *paths;
  const JsonValue *pr_props;
  const JsonValue *req_props;
  size_t i;

  if (!str_is(mem(oa, "openapi"), "3.1.0")) return DISC_OPENAPI_VERSION;

  info = mem(oa, "info");
  if (!str_is(mem(info, "title"), "notary-lang langc serve") ||
      !str_is(mem(info, "version"), version)) {
    return DISC_OPENAPI_INFO;
  }

  paths = mem(oa, "paths");
  if (!is_kind(paths, JSON_OBJECT) || paths->count != 6u) {
    return DISC_OPENAPI_ROUTE;
  }
  for (i = 0u; i < 3u; i++) {
    const JsonValue *item = mem(paths, FREE_ROUTES[i].path);
    if (!is_kind(item, JSON_OBJECT) || item->count != 1u ||
        !is_kind(mem(item, "get"), JSON_OBJECT)) {
      return DISC_OPENAPI_ROUTE;
    }
  }
  for (i = 0u; i < 3u; i++) {
    const JsonValue *item = mem(paths, PAID_ROUTES[i].path);
    if (!is_kind(item, JSON_OBJECT) || item->count != 1u ||
        !is_kind(mem(item, "post"), JSON_OBJECT)) {
      return DISC_OPENAPI_ROUTE;
    }
  }

  for (i = 0u; i < 3u; i++) {
    const JsonValue *op = at(paths, FREE_ROUTES[i].path, "get", NULL, NULL);
    const JsonValue *mt = at(op, "responses", "200", "content", FREE_ROUTES[i].ctype);
    if (!is_kind(mt, JSON_OBJECT)) return DISC_OPENAPI_FREE;
  }

  for (i = 0u; i < 3u; i++) {
    const JsonValue *op = at(paths, PAID_ROUTES[i].path, "post", NULL, NULL);
    const JsonValue *r402 = at(op, "responses", "402", NULL, NULL);
    if (!is_kind(r402, JSON_OBJECT)) return DISC_OPENAPI_402;
  }

  for (i = 0u; i < 3u; i++) {
    const JsonValue *op = at(paths, PAID_ROUTES[i].path, "post", NULL, NULL);
    const JsonValue *r402 = resolve_ref(oa, at(op, "responses", "402", NULL, NULL), "responses");
    const JsonValue *hdr = resolve_ref(oa, at(r402, "headers", "PAYMENT-REQUIRED", NULL, NULL), "headers");
    const JsonValue *schema = resolve_ref(oa, at(r402, "content", "application/json", "schema", NULL), "schemas");
    if (!is_kind(hdr, JSON_OBJECT) || !is_kind(schema, JSON_OBJECT)) {
      return DISC_OPENAPI_PAYMENT_REQUIRED;
    }
  }

  for (i = 0u; i < 3u; i++) {
    const JsonValue *op = at(paths, PAID_ROUTES[i].path, "post", NULL, NULL);
    const JsonValue *r200 = resolve_ref(oa, at(op, "responses", "200", NULL, NULL), "responses");
    const JsonValue *hdr = resolve_ref(oa, at(r200, "headers", "PAYMENT-RESPONSE", NULL, NULL), "headers");
    if (!is_kind(hdr, JSON_OBJECT)) return DISC_OPENAPI_PAYMENT_RESPONSE;
  }

  for (i = 0u; i < 3u; i++) {
    const JsonValue *op = at(paths, PAID_ROUTES[i].path, "post", NULL, NULL);
    const JsonValue *r200 = resolve_ref(oa, at(op, "responses", "200", NULL, NULL), "responses");
    const JsonValue *req_s = resolve_ref(oa, at(op, "requestBody", "content", "application/json", "schema"), "schemas");
    const JsonValue *res_s = resolve_ref(oa, at(r200, "content", "application/json", "schema", NULL), "schemas");
    if (!is_kind(req_s, JSON_OBJECT) || !is_kind(res_s, JSON_OBJECT)) {
      return DISC_OPENAPI_SCHEMA;
    }
  }

  for (i = 0u; i < 3u; i++) {
    const JsonValue *op = at(paths, PAID_ROUTES[i].path, "post", NULL, NULL);
    if (!paid_has_sig_param(oa, op)) return DISC_OPENAPI_SIGNATURE;
  }

  for (i = 0u; i < 3u; i++) {
    const JsonValue *op = at(paths, PAID_ROUTES[i].path, "post", NULL, NULL);
    const JsonValue *x = mem(op, "x-x402");
    if (!is_kind(x, JSON_OBJECT) ||
        !num_is(mem(x, "x402Version"), "2") ||
        !str_is(mem(x, "scheme"), "exact") ||
        !num_is(mem(x, "maxTimeoutSeconds"), "60") ||
        !is_kind(mem(x, "placeholder"), JSON_TRUE) ||
        !is_nonempty_str(mem(x, "network")) ||
        !is_nonempty_str(mem(x, "asset")) ||
        !is_nonempty_str(mem(x, "payTo")) ||
        !is_nonempty_str(mem(x, "amount")) ||
        !is_nonempty_str(mem(x, "usd"))) {
      return DISC_OPENAPI_X402;
    }
  }

  pr_props = at(oa, "components", "schemas", "PaymentRequired", "properties");
  req_props = at(oa, "components", "schemas", "PaymentRequirements", "properties");
  if (!is_kind(mem(pr_props, "x402Version"), JSON_OBJECT) ||
      !is_kind(mem(pr_props, "accepts"), JSON_OBJECT) ||
      !is_kind(mem(req_props, "scheme"), JSON_OBJECT) ||
      !is_kind(mem(req_props, "network"), JSON_OBJECT) ||
      !is_kind(mem(req_props, "amount"), JSON_OBJECT) ||
      !is_kind(mem(req_props, "asset"), JSON_OBJECT) ||
      !is_kind(mem(req_props, "payTo"), JSON_OBJECT) ||
      !is_kind(mem(req_props, "maxTimeoutSeconds"), JSON_OBJECT)) {
    return DISC_OPENAPI_SCHEMA;
  }

  return DISC_OK;
}

static LineKind line_kind(const char *s, size_t n) {
  if (n == 0u) return LL_BLANK;
  if (n > 2u && memcmp(s, "# ", 2u) == 0) return LL_H1;
  if (n > 3u && memcmp(s, "## ", 3u) == 0) return LL_H2;
  if (n > 2u && memcmp(s, "> ", 2u) == 0) return LL_QUOTE;
  if (n > 2u && memcmp(s, "- ", 2u) == 0) return LL_ITEM;
  return strchr("#>- ", s[0]) != NULL ? LL_BAD : LL_TEXT;
}

static int parse_item(const char *s, size_t n, char *url, size_t cap) {
  const char *close = (n > 3u && s[2] == '[') ? (const char *)memchr(s + 3, ']', n - 3u) : NULL;
  const char *start = NULL;
  const char *end = NULL;
  size_t url_len = 0u;
  size_t rest = 0u;
  if (close == NULL || close == s + 3 || close + 1 >= s + n || close[1] != '(') return 0;
  start = close + 2;
  if (start >= s + n) return 0;
  end = (const char *)memchr(start, ')', n - (size_t)(start - s));
  if (end == NULL) return 0;
  url_len = (size_t)(end - start);
  rest = n - (size_t)(end + 1 - s);
  if (url_len == 0u || url_len >= cap) return 0;
  if (rest != 0u && (rest < 3u || end[1] != ':' || end[2] != ' ')) return 0;
  memcpy(url, start, url_len);
  url[url_len] = '\0';
  return 1;
}

static int link_ok(const char *root, const char *url) {
  char full[DISC_PATH_MAX];
  if (url[0] == '/' || strstr(url, "://") != NULL ||
      strstr(url, "..") != NULL || strchr(url, '#') != NULL) {
    return 0;
  }
  if (!join_path(full, sizeof full, root, url)) return 0;
  return file_exists(full);
}

static DiscCode check_llms(const char *root, const Blob *b) {
  size_t pos = 0u;
  size_t line_no = 0u;
  int has_summary = 0;
  size_t sections = 0u;
  size_t section_items = 0u;
  int has_disc_section = 0;
  unsigned required_mask = 0u;

  if (!is_plain_ascii(b) || b->len == 0u || b->bytes[b->len - 1u] != '\n') {
    return DISC_LLMS_ASCII;
  }

  while (pos < b->len) {
    const char *s = b->bytes + pos;
    const char *nl = (const char *)memchr(s, '\n', b->len - pos);
    size_t n = nl != NULL ? (size_t)(nl - s) : (b->len - pos);
    LineKind k = line_kind(s, n);
    line_no++;
    pos = nl != NULL ? (size_t)(nl - b->bytes) + 1u : b->len;

    if (line_no == 1u) {
      if (n != 13u || memcmp(s, "# notary-lang", 13u) != 0) return DISC_LLMS_H1;
      continue;
    }

    switch (k) {
      case LL_BLANK:
        break;
      case LL_H1:
        return DISC_LLMS_H1;
      case LL_QUOTE:
        if (sections == 0u) has_summary = 1;
        break;
      case LL_H2:
        if (sections == 0u && !has_summary) return DISC_LLMS_SUMMARY;
        if (sections > 0u && section_items == 0u) return DISC_LLMS_H2;
        sections++;
        section_items = 0u;
        if (n == 24u && memcmp(s, "## Discovery and funding", 24u) == 0) {
          has_disc_section = 1;
        }
        break;
      case LL_ITEM: {
        char url[DISC_TEXT_MAX];
        size_t i;
        if (sections == 0u || !parse_item(s, n, url, sizeof url) || !link_ok(root, url)) {
          return DISC_LLMS_LINK;
        }
        for (i = 0u; i < 5u; i++) {
          if (strcmp(url, REQUIRED_LLMS_LINKS[i]) == 0) required_mask |= (1u << i);
        }
        section_items++;
        break;
      }
      case LL_TEXT:
        break;
      case LL_BAD:
        return DISC_LLMS_LINK;
    }
  }

  if (!has_summary) return DISC_LLMS_SUMMARY;
  if (sections < 3u || section_items == 0u || !has_disc_section) return DISC_LLMS_H2;
  if (required_mask != 0x1Fu) return DISC_LLMS_LINK;
  if (!contains_ci(b->bytes, b->len, "placeholder") ||
      !contains_ci(b->bytes, b->len, "x402")) {
    return DISC_LLMS_PLACEHOLDER;
  }
  return DISC_OK;
}

static const JsonValue *find_by_guid(const JsonValue *arr, const char *guid) {
  const JsonValue *it;
  if (!is_kind(arr, JSON_ARRAY)) return NULL;
  for (it = arr->first; it != NULL; it = it->next) {
    if (str_is(mem(it, "guid"), guid)) return it;
  }
  return NULL;
}

static int channel_guid_exists(const JsonValue *channels, const JsonValue *guid) {
  const JsonValue *it;
  if (!is_kind(channels, JSON_ARRAY) || !is_nonempty_str(guid)) return 0;
  for (it = channels->first; it != NULL; it = it->next) {
    if (str_eq_jv(mem(it, "guid"), guid)) return 1;
  }
  return 0;
}

static int valid_funding_entity_type(const JsonValue *v) {
  return str_is(v, "individual") || str_is(v, "group") ||
         str_is(v, "organisation") || str_is(v, "other");
}

static int valid_funding_entity_role(const JsonValue *v) {
  return str_is(v, "owner") || str_is(v, "steward") ||
         str_is(v, "maintainer") || str_is(v, "contributor") || str_is(v, "other");
}

static int valid_funding_channel_type(const JsonValue *v) {
  return str_is(v, "bank") || str_is(v, "payment-provider") ||
         str_is(v, "cheque") || str_is(v, "cash") || str_is(v, "other");
}

static int valid_funding_plan_status(const JsonValue *v) {
  return str_is(v, "active") || str_is(v, "inactive");
}

static int valid_funding_plan_freq(const JsonValue *v) {
  return str_is(v, "one-time") || str_is(v, "weekly") ||
         str_is(v, "fortnightly") || str_is(v, "monthly") ||
         str_is(v, "yearly") || str_is(v, "other");
}

static int valid_spdx_license(const JsonValue *v) {
  size_t i;
  if (!is_nonempty_str(v) || v->len <= 5u || memcmp(v->text, "spdx:", 5u) != 0) return 0;
  for (i = 5u; i < v->len; i++) {
    unsigned char c = (unsigned char)v->text[i];
    int ok = (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
             (c >= '0' && c <= '9') || c == '.' || c == '-' || c == '+';
    if (!ok) return 0;
  }
  return 1;
}

static int valid_currency_code(const JsonValue *v) {
  size_t i;
  if (!is_nonempty_str(v) || v->len != 3u) return 0;
  for (i = 0u; i < 3u; i++) {
    unsigned char c = (unsigned char)v->text[i];
    if (c < 'A' || c > 'Z') return 0;
  }
  return 1;
}

static DiscCode check_funding(const JsonValue *f) {
  const JsonValue *e;
  const JsonValue *ename;
  const JsonValue *projects;
  const JsonValue *proj;
  const JsonValue *lics;
  const JsonValue *lit;
  const JsonValue *channels;
  const JsonValue *cit;
  const JsonValue *gh;
  const JsonValue *x402;
  const JsonValue *plans;
  const JsonValue *pit;
  const JsonValue *xplan;

  if (!str_is(mem(f, "$schema"), "https://fundingjson.org/schema/v1.1.1.json") ||
      !str_is(mem(f, "version"), "v1.1.1")) {
    return DISC_FUNDING_VERSION;
  }

  e = mem(f, "entity");
  ename = mem(e, "name");
  if (!is_kind(e, JSON_OBJECT) ||
      !valid_funding_entity_type(mem(e, "type")) ||
      !valid_funding_entity_role(mem(e, "role")) ||
      !is_nonempty_str(ename) ||
      !contains_ci(ename->text, ename->len, "placeholder") ||
      !is_kind(mem(e, "email"), JSON_STRING) ||
      jsonin_has_nul(mem(e, "email")) ||
      !is_nonempty_str(mem(e, "description")) ||
      !is_nonempty_str(at(e, "webpageUrl", "url", NULL, NULL))) {
    return DISC_FUNDING_ENTITY;
  }

  projects = mem(f, "projects");
  proj = find_by_guid(projects, "notary-lang");
  lics = mem(proj, "licenses");
  if (proj == NULL ||
      !is_nonempty_str(mem(proj, "name")) ||
      !is_nonempty_str(mem(proj, "description")) ||
      !is_nonempty_str(at(proj, "webpageUrl", "url", NULL, NULL)) ||
      !is_nonempty_str(at(proj, "repositoryUrl", "url", NULL, NULL)) ||
      !is_kind(lics, JSON_ARRAY) || lics->count == 0u || lics->count > 5u) {
    return DISC_FUNDING_PROJECTS;
  }
  for (lit = lics->first; lit != NULL; lit = lit->next) {
    if (!valid_spdx_license(lit)) return DISC_FUNDING_PROJECTS;
  }

  channels = at(f, "funding", "channels", NULL, NULL);
  if (!is_kind(channels, JSON_ARRAY) || channels->count == 0u) {
    return DISC_FUNDING_CHANNELS;
  }
  for (cit = channels->first; cit != NULL; cit = cit->next) {
    if (!is_kind(cit, JSON_OBJECT) ||
        !is_nonempty_str(mem(cit, "guid")) ||
        !valid_funding_channel_type(mem(cit, "type"))) {
      return DISC_FUNDING_CHANNELS;
    }
  }
  gh = find_by_guid(channels, "github-sponsors");
  x402 = find_by_guid(channels, "x402-placeholder");
  if (gh == NULL || x402 == NULL ||
      !str_is(mem(gh, "address"), "https://github.com/sponsors/MavenRain") ||
      !is_nonempty_str(mem(x402, "address"))) {
    return DISC_FUNDING_CHANNELS;
  }

  plans = at(f, "funding", "plans", NULL, NULL);
  if (!is_kind(plans, JSON_ARRAY) || plans->count == 0u) {
    return DISC_FUNDING_PLANS;
  }
  for (pit = plans->first; pit != NULL; pit = pit->next) {
    const JsonValue *pcs = mem(pit, "channels");
    const JsonValue *cid;
    if (!is_kind(pit, JSON_OBJECT) ||
        !is_nonempty_str(mem(pit, "guid")) ||
        !is_nonempty_str(mem(pit, "name")) ||
        !valid_funding_plan_status(mem(pit, "status")) ||
        !valid_currency_code(mem(pit, "currency")) ||
        !valid_funding_plan_freq(mem(pit, "frequency")) ||
        !is_kind(mem(pit, "amount"), JSON_NUMBER) ||
        !is_kind(pcs, JSON_ARRAY) || pcs->count == 0u) {
      return DISC_FUNDING_PLANS;
    }
    for (cid = pcs->first; cid != NULL; cid = cid->next) {
      if (!channel_guid_exists(channels, cid)) return DISC_FUNDING_PLANS;
    }
  }
  xplan = find_by_guid(plans, "x402-pay-per-call");
  if (xplan == NULL ||
      !str_is(mem(xplan, "status"), "inactive") ||
      !is_nonempty_str(mem(xplan, "description"))) {
    return DISC_FUNDING_PLANS;
  }
  return DISC_OK;
}

static const JsonValue *find_donate_channel(const JsonValue *d, const char *kind) {
  const JsonValue *channels = mem(d, "channels");
  const JsonValue *it;
  if (!is_kind(channels, JSON_ARRAY)) return NULL;
  for (it = channels->first; it != NULL; it = it->next) {
    if (str_is(mem(it, "kind"), kind)) return it;
  }
  return NULL;
}

static const JsonValue *find_donate_route(const JsonValue *routes, const char *path) {
  const JsonValue *it;
  if (!is_kind(routes, JSON_ARRAY)) return NULL;
  for (it = routes->first; it != NULL; it = it->next) {
    if (str_is(mem(it, "path"), path)) return it;
  }
  return NULL;
}

static DiscCode check_donate(const JsonValue *d) {
  const JsonValue *ename;
  const JsonValue *x402;
  const JsonValue *human;
  const JsonValue *routes;
  size_t i;

  if (!num_is(mem(d, "version"), "1")) return DISC_DONATE_VERSION;

  ename = at(d, "entity", "name", NULL, NULL);
  x402 = find_donate_channel(d, "x402");
  if (!is_kind(mem(d, "placeholder"), JSON_TRUE) ||
      !is_nonempty_str(ename) ||
      !contains_ci(ename->text, ename->len, "placeholder") ||
      x402 == NULL ||
      !is_kind(mem(x402, "placeholder"), JSON_TRUE)) {
    return DISC_DONATE_PLACEHOLDER;
  }

  if (!str_is(at(d, "policy", "agents", NULL, NULL), "welcome")) {
    return DISC_DONATE_POLICY;
  }

  human = find_donate_channel(d, "github-sponsors");
  routes = mem(x402, "routes");
  if (human == NULL ||
      !str_is(mem(human, "url"), "https://github.com/sponsors/MavenRain") ||
      !str_is(mem(human, "audience"), "human") ||
      !num_is(mem(x402, "x402Version"), "2") ||
      !str_is(mem(x402, "scheme"), "exact") ||
      !is_nonempty_str(mem(x402, "network")) ||
      !is_nonempty_str(mem(x402, "asset")) ||
      !is_nonempty_str(mem(x402, "payTo")) ||
      !is_nonempty_str(mem(x402, "endpoint")) ||
      !is_nonempty_str(mem(x402, "facilitator")) ||
      !is_kind(routes, JSON_ARRAY) || routes->count != 3u) {
    return DISC_DONATE_CHANNELS;
  }
  for (i = 0u; i < 3u; i++) {
    const JsonValue *rt = find_donate_route(routes, PAID_ROUTES[i].path);
    if (rt == NULL || !str_is(mem(rt, "method"), "POST") ||
        !is_nonempty_str(mem(rt, "amount")) ||
        !is_nonempty_str(mem(rt, "usd"))) {
      return DISC_DONATE_CHANNELS;
    }
  }
  return DISC_OK;
}

static DiscCode check_cross(const JsonValue *oa, const JsonValue *funding,
                            const JsonValue *donate, const JsonValue *cfg) {
  const JsonValue *prices = mem(cfg, "prices");
  const JsonValue *cfg_payto = mem(cfg, "payTo");
  const JsonValue *cfg_net = mem(cfg, "network");
  const JsonValue *cfg_asset = mem(cfg, "asset");
  const JsonValue *cfg_base = mem(cfg, "baseUrl");
  const JsonValue *cfg_fac = mem(cfg, "facilitator");
  const JsonValue *paths = mem(oa, "paths");
  const JsonValue *dx402 = find_donate_channel(donate, "x402");
  const JsonValue *droutes = mem(dx402, "routes");
  const JsonValue *fplan = find_by_guid(at(funding, "funding", "plans", NULL, NULL),
                                        "x402-pay-per-call");
  const JsonValue *fdesc = mem(fplan, "description");
  const JsonValue *fx402 = find_by_guid(at(funding, "funding", "channels", NULL, NULL),
                                        "x402-placeholder");
  const JsonValue *servers = mem(oa, "servers");
  size_t i;

  if (!is_kind(prices, JSON_OBJECT) ||
      !is_nonempty_str(cfg_payto) ||
      !is_nonempty_str(cfg_net) ||
      !is_nonempty_str(cfg_asset) ||
      !is_nonempty_str(cfg_base) ||
      !is_nonempty_str(cfg_fac)) {
    return DISC_SERVE_JSON;
  }

  /* 1. CROSS_PRICE */
  for (i = 0u; i < 3u; i++) {
    const JsonValue *want_amt = mem(prices, PAID_ROUTES[i].price_key);
    const JsonValue *oa_x = at(paths, PAID_ROUTES[i].path, "post", "x-x402", NULL);
    const JsonValue *drt = find_donate_route(droutes, PAID_ROUTES[i].path);
    char usd[32];
    char dollar[40];
    int dn;
    if (!usdc_to_usd(want_amt, usd, sizeof usd)) return DISC_SERVE_JSON;
    dn = snprintf(dollar, sizeof dollar, "$%s", usd);
    if (dn <= 0 || (size_t)dn >= sizeof dollar) return DISC_CROSS_PRICE;
    if (!str_eq_jv(mem(oa_x, "amount"), want_amt) ||
        !str_is(mem(oa_x, "usd"), usd) ||
        !str_eq_jv(mem(drt, "amount"), want_amt) ||
        !str_is(mem(drt, "usd"), usd) ||
        !contains_price_token(fdesc->text, fdesc->len, dollar)) {
      return DISC_CROSS_PRICE;
    }
  }

  /* 2. CROSS_PAYTO */
  for (i = 0u; i < 3u; i++) {
    const JsonValue *oa_x = at(paths, PAID_ROUTES[i].path, "post", "x-x402", NULL);
    if (!str_eq_jv(mem(oa_x, "payTo"), cfg_payto)) return DISC_CROSS_PAYTO;
  }
  if (!str_eq_jv(mem(dx402, "payTo"), cfg_payto)) return DISC_CROSS_PAYTO;

  /* 3. CROSS_NETWORK */
  for (i = 0u; i < 3u; i++) {
    const JsonValue *oa_x = at(paths, PAID_ROUTES[i].path, "post", "x-x402", NULL);
    if (!str_eq_jv(mem(oa_x, "network"), cfg_net)) return DISC_CROSS_NETWORK;
  }
  if (!str_eq_jv(mem(dx402, "network"), cfg_net)) return DISC_CROSS_NETWORK;

  /* 4. CROSS_ASSET */
  for (i = 0u; i < 3u; i++) {
    const JsonValue *oa_x = at(paths, PAID_ROUTES[i].path, "post", "x-x402", NULL);
    if (!str_eq_jv(mem(oa_x, "asset"), cfg_asset)) return DISC_CROSS_ASSET;
  }
  if (!str_eq_jv(mem(dx402, "asset"), cfg_asset)) return DISC_CROSS_ASSET;

  /* 5. CROSS_URL */
  if (!is_kind(servers, JSON_ARRAY) || servers->first == NULL ||
      !str_eq_jv(mem(servers->first, "url"), cfg_base) ||
      !str_eq_jv(mem(fx402, "address"), cfg_base) ||
      !str_eq_jv(mem(dx402, "endpoint"), cfg_base) ||
      !str_eq_jv(mem(dx402, "facilitator"), cfg_fac)) {
    return DISC_CROSS_URL;
  }

  return DISC_OK;
}

static DiscCode disc_validate(const DiscSet *set) {
  Arena arena;
  const JsonValue *srv;
  const JsonValue *oa;
  const JsonValue *funding;
  const JsonValue *donate;
  const JsonValue *cfg;
  DiscCode rc;

  arena_init(&arena, DISC_ARENA_BYTES);

  srv = parse_obj(&arena, &set->server);
  if (srv == NULL) {
    arena_release(&arena);
    return DISC_SERVER_JSON;
  }
  rc = check_server(srv, set->version);
  if (rc != DISC_OK) {
    arena_release(&arena);
    return rc;
  }

  oa = parse_obj(&arena, &set->openapi);
  if (oa == NULL) {
    arena_release(&arena);
    return DISC_OPENAPI_JSON;
  }
  rc = check_openapi(oa, set->version);
  if (rc != DISC_OK) {
    arena_release(&arena);
    return rc;
  }

  rc = check_llms(set->root, &set->llms);
  if (rc != DISC_OK) {
    arena_release(&arena);
    return rc;
  }

  funding = parse_obj(&arena, &set->funding);
  if (funding == NULL) {
    arena_release(&arena);
    return DISC_FUNDING_JSON;
  }
  rc = check_funding(funding);
  if (rc != DISC_OK) {
    arena_release(&arena);
    return rc;
  }

  donate = parse_obj(&arena, &set->donate);
  if (donate == NULL) {
    arena_release(&arena);
    return DISC_DONATE_JSON;
  }
  rc = check_donate(donate);
  if (rc != DISC_OK) {
    arena_release(&arena);
    return rc;
  }

  cfg = parse_obj(&arena, &set->serve_cfg);
  if (cfg == NULL) {
    arena_release(&arena);
    return DISC_SERVE_JSON;
  }

  rc = check_cross(oa, funding, donate, cfg);
  arena_release(&arena);
  return rc;
}

static void set_slot(DiscSet *set, DiscSlot slot, Blob b) {
  switch (slot) {
    case SLOT_SERVER: set->server = b; break;
    case SLOT_OPENAPI: set->openapi = b; break;
    case SLOT_LLMS: set->llms = b; break;
    case SLOT_FUNDING: set->funding = b; break;
    case SLOT_DONATE: set->donate = b; break;
  }
}

static int load_rel(const char *root, const char *rel, Blob *out) {
  char path[DISC_PATH_MAX];
  if (!join_path(path, sizeof path, root, rel)) return 0;
  return read_blob(path, out);
}

int main(int argc, char **argv) {
  const char *root;
  const char *baddir;
  char ver[64];
  char funding_yml[DISC_PATH_MAX];
  DiscSet good;
  DiscCode got;
  size_t i;
  size_t neg_count = sizeof NEG_CASES / sizeof NEG_CASES[0];
  size_t neg_pass = 0u;
  int failed = 0;

  if (argc != 3) {
    fputs("usage: disctool ROOT BADDIR\n", stderr);
    return 2;
  }
  root = argv[1];
  baddir = argv[2];
  memset(&good, 0, sizeof good);
  good.root = root;
  good.version = ver;

  if (!mcp_version(root, ver, sizeof ver)) {
    fprintf(stderr, "FAIL discovery: cannot read MCP serverInfo version from %s/src/mcp.c\n", root);
    return 1;
  }

  if (!load_rel(root, "server.json", &good.server) ||
      !load_rel(root, "docs/openapi.yaml", &good.openapi) ||
      !load_rel(root, "llms.txt", &good.llms) ||
      !load_rel(root, "funding.json", &good.funding) ||
      !load_rel(root, ".well-known/ai-donate.json", &good.donate) ||
      !load_rel(root, "docs/serve.example.json", &good.serve_cfg)) {
    fprintf(stderr, "FAIL discovery: missing required repository discovery file under %s\n", root);
    failed = 1;
    goto cleanup;
  }

  if (!join_path(funding_yml, sizeof funding_yml, root, ".github/FUNDING.yml")) {
    fprintf(stderr, "FAIL discovery: root path too long for .github/FUNDING.yml check\n");
    failed = 1;
  } else if (file_exists(funding_yml)) {
    fprintf(stderr, "FAIL discovery: %s must not exist (Q-S11-3)\n", funding_yml);
    failed = 1;
  }

  got = disc_validate(&good);
  if (got != DISC_OK) {
    fprintf(stderr, "FAIL discovery positive: got %s\n", disc_code_name(got));
    failed = 1;
  }

  for (i = 0u; i < neg_count; i++) {
    char fpath[DISC_PATH_MAX];
    Blob bad;
    DiscSet mut = good;
    if (!join_path(fpath, sizeof fpath, baddir, NEG_CASES[i].fixture) ||
        !read_blob(fpath, &bad)) {
      fprintf(stderr, "FAIL discovery negative %s: cannot read fixture\n", NEG_CASES[i].fixture);
      failed = 1;
      continue;
    }
    set_slot(&mut, NEG_CASES[i].slot, bad);
    got = disc_validate(&mut);
    free(bad.bytes);
    if (got != NEG_CASES[i].want) {
      fprintf(stderr, "FAIL discovery negative %s: want %s, got %s\n",
              NEG_CASES[i].fixture,
              disc_code_name(NEG_CASES[i].want),
              disc_code_name(got));
      failed = 1;
    } else {
      neg_pass++;
    }
  }

cleanup:
  free(good.server.bytes);
  free(good.openapi.bytes);
  free(good.llms.bytes);
  free(good.funding.bytes);
  free(good.donate.bytes);
  free(good.serve_cfg.bytes);

  if (failed) return 1;
  printf("discovery files: 5 valid / %lu bad refused\n", (unsigned long)neg_pass);
  return 0;
}

/* Offline + loopback verification tool for langc serve and x402 v2 (notary-lang S11 U2).
 * C99 and TinyCC safe: no fork, no threads, no curl, no external network. */
#define _POSIX_C_SOURCE 200809L

#include <arpa/inet.h>
#include <errno.h>
#include <netinet/in.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

#include "base/merkle.h"
#include "db/poseidon2.h"
#include "front/base.h"
#include "jsonin.h"
#include "serve.h"
#include "x402.h"

#define LOOPBACK_IPV4 ((in_addr_t)0x7f000001UL)
#define TEST_ARENA_BYTES ((size_t)4 << 20)

static int g_fails = 0;

static void failf(const char *tag, const char *detail) {
  fprintf(stderr, "FAIL %s: %s\n", tag, detail);
  g_fails++;
}

/* ---- Response parser helper ---- */

typedef struct {
  int status;
  char *raw;
  size_t raw_len;
  const char *head;
  size_t head_len;
  const char *body;
  size_t body_len;
  int has_cl;
  size_t cl_val;
  int has_close;
  char content_type[128];
  char allow[64];
  char pay_req[4096];
  int has_pay_req;
} ParsedResp;

static void parsed_free(ParsedResp *r) {
  free(r->raw);
  memset(r, 0, sizeof *r);
}

static int ci_eq_n(const char *a, size_t alen, const char *b) {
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

static int parse_http_resp(char *raw, size_t len, ParsedResp *r) {
  size_t i;
  size_t sep = len;
  size_t pos;

  memset(r, 0, sizeof *r);
  r->raw = raw;
  r->raw_len = len;

  for (i = 0u; i + 3u < len; i++) {
    if (raw[i] == '\r' && raw[i + 1u] == '\n' && raw[i + 2u] == '\r' && raw[i + 3u] == '\n') {
      sep = i;
      break;
    }
  }
  if (sep == len) return 0;
  r->head = raw;
  r->head_len = sep;
  r->body = raw + sep + 4u;
  r->body_len = len - (sep + 4u);

  if (sep < 12u || memcmp(raw, "HTTP/1.1 ", 9u) != 0) return 0;
  if (raw[9] < '0' || raw[9] > '9' || raw[10] < '0' || raw[10] > '9' || raw[11] < '0' || raw[11] > '9') {
    return 0;
  }
  r->status = (raw[9] - '0') * 100 + (raw[10] - '0') * 10 + (raw[11] - '0');

  pos = 0u;
  while (pos + 1u < sep && !(raw[pos] == '\r' && raw[pos + 1u] == '\n')) pos++;
  if (pos + 2u > sep) return 0;
  pos += 2u;

  while (pos < sep) {
    size_t start = pos;
    size_t end = pos;
    size_t colon;
    size_t vs;
    size_t ve;
    while (end + 1u < sep && !(raw[end] == '\r' && raw[end + 1u] == '\n')) end++;
    if (end + 1u >= sep) {
      end = sep;
      pos = sep;
    } else {
      pos = end + 2u;
    }
    colon = start;
    while (colon < end && raw[colon] != ':') colon++;
    if (colon == end) return 0;
    vs = colon + 1u;
    while (vs < end && (raw[vs] == ' ' || raw[vs] == '\t')) vs++;
    ve = end;
    while (ve > vs && (raw[ve - 1u] == ' ' || raw[ve - 1u] == '\t')) ve--;

    if (ci_eq_n(raw + start, colon - start, "content-length")) {
      size_t k;
      size_t acc = 0u;
      if (ve == vs || ve - vs > 19u) return 0;
      for (k = vs; k < ve; k++) {
        if (raw[k] < '0' || raw[k] > '9') return 0;
        acc = acc * 10u + (size_t)(raw[k] - '0');
      }
      r->has_cl = 1;
      r->cl_val = acc;
    } else if (ci_eq_n(raw + start, colon - start, "connection")) {
      if (ci_eq_n(raw + vs, ve - vs, "close")) r->has_close = 1;
    } else if (ci_eq_n(raw + start, colon - start, "content-type")) {
      size_t n = ve - vs;
      if (n >= sizeof r->content_type) n = sizeof r->content_type - 1u;
      memcpy(r->content_type, raw + vs, n);
      r->content_type[n] = '\0';
    } else if (ci_eq_n(raw + start, colon - start, "allow")) {
      size_t n = ve - vs;
      if (n >= sizeof r->allow) n = sizeof r->allow - 1u;
      memcpy(r->allow, raw + vs, n);
      r->allow[n] = '\0';
    } else if (ci_eq_n(raw + start, colon - start, "payment-required")) {
      size_t n = ve - vs;
      if (n >= sizeof r->pay_req) return 0;
      memcpy(r->pay_req, raw + vs, n);
      r->pay_req[n] = '\0';
      r->has_pay_req = 1;
    }
  }
  return 1;
}

static int run_stdio_req(const ServeEnv *env, const char *req, size_t req_len, ParsedResp *out) {
  FILE *fin;
  FILE *fout;
  Diag diag;
  long fsz;
  char *buf;
  size_t len;

  memset(out, 0, sizeof *out);
  fin = tmpfile();
  fout = tmpfile();

  if (fin == NULL || fout == NULL) {
    if (fin != NULL) fclose(fin);
    if (fout != NULL) fclose(fout);
    return 0;
  }
  if (req_len > 0u && fwrite(req, 1u, req_len, fin) != req_len) {
    fclose(fin);
    fclose(fout);
    return 0;
  }
  rewind(fin);
  diag_init(&diag);
  if (!serve_stdio(env, fin, fout, &diag)) {
    fclose(fin);
    fclose(fout);
    return 0;
  }
  fclose(fin);
  if (fflush(fout) != 0) {
    fclose(fout);
    return 0;
  }
  fsz = ftell(fout);
  if (fsz < 0) {
    fclose(fout);
    return 0;
  }
  len = (size_t)fsz;
  rewind(fout);
  buf = malloc(len + 1u);
  if (buf == NULL) {
    fclose(fout);
    return 0;
  }
  if (len > 0u && fread(buf, 1u, len, fout) != len) {
    free(buf);
    fclose(fout);
    return 0;
  }
  buf[len] = '\0';
  fclose(fout);
  if (!parse_http_resp(buf, len, out)) {
    free(buf);
    return 0;
  }
  return 1;
}

static int resp_ok_framing(const ParsedResp *r) {
  return r->has_close && r->has_cl && r->cl_val == r->body_len;
}

static int body_has(const ParsedResp *r, const char *needle) {
  size_t nlen = strlen(needle);
  size_t i;
  if (nlen == 0u) return 1;
  if (r->body_len < nlen) return 0;
  for (i = 0u; i + nlen <= r->body_len; i++) {
    if (memcmp(r->body + i, needle, nlen) == 0) return 1;
  }
  return 0;
}

/* ---- 1. HTTP tests ---- */

static void test_http(const ServeEnv *env, int *out_free, int *out_paid, int *out_lim) {
  int n_free = 0;
  int n_paid = 0;
  int n_lim = 0;
  ParsedResp r;

  /* 3 free routes */
  {
    static const struct {
      const char *req;
      const char *ctype;
      const char *needle;
      const char *tag;
    } FREE_CASES[3] = {
      {"GET /openapi.yaml HTTP/1.1\r\nHost: 127.0.0.1\r\n\r\n", "application/yaml", "\"openapi\": \"3.1.0\"", "free-openapi"},
      {"GET /llms.txt HTTP/1.1\r\nHost: 127.0.0.1\r\n\r\n", "text/plain; charset=utf-8", "# notary-lang", "free-llms"},
      {"GET /.well-known/ai-donate.json HTTP/1.1\r\nHost: 127.0.0.1\r\n\r\n", "application/json", "\"placeholder\": true", "free-aidonate"},
    };
    size_t i;
    for (i = 0u; i < 3u; i++) {
      if (run_stdio_req(env, FREE_CASES[i].req, strlen(FREE_CASES[i].req), &r) &&
          r.status == 200 && resp_ok_framing(&r) &&
          strcmp(r.content_type, FREE_CASES[i].ctype) == 0 &&
          body_has(&r, FREE_CASES[i].needle)) {
        n_free++;
      } else {
        failf(FREE_CASES[i].tag, "expected 200 with framing, content-type, and body");
      }
      parsed_free(&r);
    }
  }

  /* 3 paid routes (no payment header -> 402) */
  {
    static const struct {
      const char *req;
      const char *amt;
      const char *tag;
    } PAID_CASES[3] = {
      {"POST /v1/check-circuit HTTP/1.1\r\nContent-Length: 2\r\n\r\n{}", "\"amount\":\"50000\"", "paid-circuit"},
      {"POST /v1/query-laws HTTP/1.1\r\nContent-Length: 2\r\n\r\n{}", "\"amount\":\"10000\"", "paid-query"},
      {"POST /v1/verify-record-proof HTTP/1.1\r\nContent-Length: 2\r\n\r\n{}", "\"amount\":\"20000\"", "paid-proof"},
    };
    size_t i;
    for (i = 0u; i < 3u; i++) {
      if (run_stdio_req(env, PAID_CASES[i].req, strlen(PAID_CASES[i].req), &r) &&
          r.status == 402 && resp_ok_framing(&r) && r.has_pay_req &&
          strcmp(r.content_type, "application/json") == 0 &&
          body_has(&r, PAID_CASES[i].amt) &&
          body_has(&r, "PAYMENT-SIGNATURE header is required")) {
        n_paid++;
      } else {
        failf(PAID_CASES[i].tag, "expected 402 with PAYMENT-REQUIRED and amount");
      }
      parsed_free(&r);
    }
  }

  /* Limit checks */
  /* 1. 405 unknown method */
  {
    const char *q = "DELETE /llms.txt HTTP/1.1\r\n\r\n";
    if (run_stdio_req(env, q, strlen(q), &r) && r.status == 405 && resp_ok_framing(&r) &&
        strcmp(r.allow, "GET, POST") == 0) n_lim++;
    else failf("lim-405-method", "expected 405 Allow: GET, POST");
    parsed_free(&r);
  }
  /* 2. 405 POST on free route */
  {
    const char *q = "POST /llms.txt HTTP/1.1\r\nContent-Length: 0\r\n\r\n";
    if (run_stdio_req(env, q, strlen(q), &r) && r.status == 405 && resp_ok_framing(&r) &&
        strcmp(r.allow, "GET") == 0) n_lim++;
    else failf("lim-405-free", "expected 405 Allow: GET");
    parsed_free(&r);
  }
  /* 3. 405 GET on paid route */
  {
    const char *q = "GET /v1/check-circuit HTTP/1.1\r\n\r\n";
    if (run_stdio_req(env, q, strlen(q), &r) && r.status == 405 && resp_ok_framing(&r) &&
        strcmp(r.allow, "POST") == 0) n_lim++;
    else failf("lim-405-paid", "expected 405 Allow: POST");
    parsed_free(&r);
  }
  /* 4. 505 unsupported HTTP version */
  {
    const char *q = "GET /llms.txt HTTP/2.0\r\n\r\n";
    if (run_stdio_req(env, q, strlen(q), &r) && r.status == 505 && resp_ok_framing(&r)) n_lim++;
    else failf("lim-505", "expected 505");
    parsed_free(&r);
  }
  /* 5. 414 request line > 2048 B */
  {
    char big[2200];
    size_t off = 0u;
    memcpy(big + off, "GET /", 5u); off += 5u;
    memset(big + off, 'a', 2045u); off += 2045u;
    memcpy(big + off, " HTTP/1.1\r\n\r\n", 13u); off += 13u;
    if (run_stdio_req(env, big, off, &r) && r.status == 414 && resp_ok_framing(&r)) n_lim++;
    else failf("lim-414", "expected 414");
    parsed_free(&r);
  }
  /* 6. 431 header count > 32 (33 headers) */
  {
    char req[2048];
    size_t off = 0u;
    int h;
    off += (size_t)snprintf(req + off, sizeof req - off, "GET /llms.txt HTTP/1.1\r\n");
    for (h = 1; h <= 33; h++) {
      off += (size_t)snprintf(req + off, sizeof req - off, "X-H%d: 1\r\n", h);
    }
    off += (size_t)snprintf(req + off, sizeof req - off, "\r\n");
    if (run_stdio_req(env, req, off, &r) && r.status == 431 && resp_ok_framing(&r)) n_lim++;
    else failf("lim-431-count", "expected 431 on 33 headers");
    parsed_free(&r);
  }
  /* 7. 431 header block > 8192 B */
  {
    char *req = malloc(10000u);
    if (req == NULL) {
      failf("lim-431-block", "out of memory");
    } else {
      size_t off = 0u;
      int h;
      off += (size_t)snprintf(req + off, 10000u - off, "GET /llms.txt HTTP/1.1\r\n");
      for (h = 0; h < 10; h++) {
        off += (size_t)snprintf(req + off, 10000u - off, "X-Pad%d: ", h);
        memset(req + off, 'z', 830u); off += 830u;
        memcpy(req + off, "\r\n", 2u); off += 2u;
      }
      memcpy(req + off, "\r\n", 2u); off += 2u;
      if (run_stdio_req(env, req, off, &r) && r.status == 431 && resp_ok_framing(&r)) n_lim++;
      else failf("lim-431-block", "expected 431 on >8192 B header block");
      parsed_free(&r);
      free(req);
    }
  }
  /* 8. 400 malformed request line */
  {
    const char *q = "GET relative HTTP/1.1\r\n\r\n";
    if (run_stdio_req(env, q, strlen(q), &r) && r.status == 400 && resp_ok_framing(&r)) n_lim++;
    else failf("lim-400-line", "expected 400");
    parsed_free(&r);
  }
  /* 9. 400 obs-fold */
  {
    const char *q = "GET /llms.txt HTTP/1.1\r\nHost: x\r\n folded\r\n\r\n";
    if (run_stdio_req(env, q, strlen(q), &r) && r.status == 400 && resp_ok_framing(&r)) n_lim++;
    else failf("lim-400-obsfold", "expected 400");
    parsed_free(&r);
  }
  /* 10. 400 NUL in header */
  {
    const char q[] = "GET /llms.txt HTTP/1.1\r\nX-A: a\0b\r\n\r\n";
    if (run_stdio_req(env, q, sizeof q - 1u, &r) && r.status == 400 && resp_ok_framing(&r)) n_lim++;
    else failf("lim-400-nul", "expected 400");
    parsed_free(&r);
  }
  /* 11. 400 bare LF in header */
  {
    const char *q = "GET /llms.txt HTTP/1.1\r\nHost: x\n\r\n";
    if (run_stdio_req(env, q, strlen(q), &r) && r.status == 400 && resp_ok_framing(&r)) n_lim++;
    else failf("lim-400-barelf", "expected 400");
    parsed_free(&r);
  }
  /* 12. 400 Transfer-Encoding */
  {
    const char *q = "POST /v1/check-circuit HTTP/1.1\r\nTransfer-Encoding: chunked\r\nContent-Length: 0\r\n\r\n";
    if (run_stdio_req(env, q, strlen(q), &r) && r.status == 400 && resp_ok_framing(&r)) n_lim++;
    else failf("lim-400-te", "expected 400");
    parsed_free(&r);
  }
  /* 13. 400 POST missing Content-Length */
  {
    const char *q = "POST /v1/check-circuit HTTP/1.1\r\n\r\n";
    if (run_stdio_req(env, q, strlen(q), &r) && r.status == 400 && resp_ok_framing(&r)) n_lim++;
    else failf("lim-400-nocl", "expected 400");
    parsed_free(&r);
  }
  /* 14. 400 POST duplicate Content-Length */
  {
    const char *q = "POST /v1/check-circuit HTTP/1.1\r\nContent-Length: 0\r\nContent-Length: 0\r\n\r\n";
    if (run_stdio_req(env, q, strlen(q), &r) && r.status == 400 && resp_ok_framing(&r)) n_lim++;
    else failf("lim-400-dupcl", "expected 400");
    parsed_free(&r);
  }
  /* 15. 400 POST bad Content-Length */
  {
    const char *q = "POST /v1/check-circuit HTTP/1.1\r\nContent-Length: 12x\r\n\r\n";
    if (run_stdio_req(env, q, strlen(q), &r) && r.status == 400 && resp_ok_framing(&r)) n_lim++;
    else failf("lim-400-badcl", "expected 400");
    parsed_free(&r);
  }
  /* 16. 400 GET non-zero Content-Length */
  {
    const char *q = "GET /llms.txt HTTP/1.1\r\nContent-Length: 1\r\n\r\na";
    if (run_stdio_req(env, q, strlen(q), &r) && r.status == 400 && resp_ok_framing(&r)) n_lim++;
    else failf("lim-400-getcl", "expected 400");
    parsed_free(&r);
  }
  /* 17. 400 short body EOF */
  {
    const char *q = "POST /v1/check-circuit HTTP/1.1\r\nContent-Length: 10\r\n\r\nhi";
    if (run_stdio_req(env, q, strlen(q), &r) && r.status == 400 && resp_ok_framing(&r)) n_lim++;
    else failf("lim-400-shorteof", "expected 400");
    parsed_free(&r);
  }
  /* 18. 413 body > 1 MiB */
  {
    const char *q = "POST /v1/check-circuit HTTP/1.1\r\nContent-Length: 1048577\r\n\r\n";
    if (run_stdio_req(env, q, strlen(q), &r) && r.status == 413 && resp_ok_framing(&r)) n_lim++;
    else failf("lim-413", "expected 413");
    parsed_free(&r);
  }
  /* 19. 404 unknown path */
  {
    const char *q = "GET /does-not-exist HTTP/1.1\r\n\r\n";
    if (run_stdio_req(env, q, strlen(q), &r) && r.status == 404 && resp_ok_framing(&r)) n_lim++;
    else failf("lim-404-path", "expected 404");
    parsed_free(&r);
  }
  /* 20. 404 query string on known path */
  {
    const char *q = "GET /llms.txt?x=1 HTTP/1.1\r\n\r\n";
    if (run_stdio_req(env, q, strlen(q), &r) && r.status == 404 && resp_ok_framing(&r)) n_lim++;
    else failf("lim-404-query", "expected 404 on query string");
    parsed_free(&r);
  }

  *out_free = n_free;
  *out_paid = n_paid;
  *out_lim = n_lim;
}

/* ---- 2. x402 wire + config tests ---- */

static volatile sig_atomic_t stdio_alarm_fired = 0;
static volatile sig_atomic_t stdio_pipe_writer = -1;

static void stdio_alarm(int sig) {
  int saved_errno = errno;
  (void)sig;
  stdio_alarm_fired = 1;
  if (stdio_pipe_writer >= 0) close((int)stdio_pipe_writer);
  stdio_pipe_writer = -1;
  errno = saved_errno;
}

/* A complete request must produce a response while the client's pipe stays open. */
static void test_stdio_open_pipe(const ServeEnv *env) {
  static const char *const REQS[] = {
    "GET /llms.txt HTTP/1.1\r\n\r\n",
    "POST /v1/check-circuit HTTP/1.1\r\nContent-Length: 2\r\n\r\n{}"
  };
  struct sigaction action;
  struct sigaction previous;
  size_t i;
  memset(&action, 0, sizeof action);
  action.sa_handler = stdio_alarm;
  sigemptyset(&action.sa_mask);
  if (sigaction(SIGALRM, &action, &previous) != 0) {
    failf("stdio-open-pipe", "cannot install timeout handler");
    return;
  }
  for (i = 0u; i < sizeof REQS / sizeof REQS[0]; i++) {
    int fds[2];
    FILE *in;
    FILE *out;
    Diag diag;
    int ok;
    char status[80];
    const char *want = i == 0u ? "HTTP/1.1 200 OK\r\n" : "HTTP/1.1 402 Payment Required\r\n";
    size_t len = strlen(REQS[i]);
    if (pipe(fds) != 0) {
      failf("stdio-open-pipe", "cannot create pipe");
      continue;
    }
    in = fdopen(fds[0], "rb");
    out = tmpfile();
    if (in == NULL || out == NULL || write(fds[1], REQS[i], len) != (ssize_t)len) {
      if (in != NULL) fclose(in);
      else close(fds[0]);
      if (out != NULL) fclose(out);
      close(fds[1]);
      failf("stdio-open-pipe", "cannot prepare request streams");
      continue;
    }
    diag_init(&diag);
    stdio_alarm_fired = 0;
    stdio_pipe_writer = fds[1];
    alarm(1u);
    ok = serve_stdio(env, in, out, &diag);
    alarm(0u);
    if (stdio_pipe_writer >= 0) close((int)stdio_pipe_writer);
    stdio_pipe_writer = -1;
    ok = ok && fseek(out, 0L, SEEK_SET) == 0 &&
         fgets(status, sizeof status, out) != NULL && strcmp(status, want) == 0;
    fclose(in);
    fclose(out);
    if (!ok || stdio_alarm_fired) {
      failf("stdio-open-pipe", "complete request waited for EOF");
    }
  }
  if (sigaction(SIGALRM, &previous, NULL) != 0) {
    failf("stdio-open-pipe", "cannot restore timeout handler");
  }
}

static int write_temp_file(char *path_buf, size_t cap, const char *suffix, const char *content) {
  FILE *f;
  int n = snprintf(path_buf, cap, "/tmp/notary_servetool_%lu_%s", (unsigned long)getpid(), suffix);
  if (n < 0 || (size_t)n >= cap) return 0;
  f = fopen(path_buf, "wb");
  if (f == NULL) return 0;
  if (fwrite(content, 1u, strlen(content), f) != strlen(content)) {
    fclose(f);
    remove(path_buf);
    return 0;
  }
  return fclose(f) == 0;
}

static void test_x402_wire(const ServeEnv *env, const char *example_cfg_path, int *out_wire) {
  int n_wire = 0;

  /* 7 RFC 4648 encode + 7 decode vectors */
  {
    static const struct {
      const char *raw;
      const char *b64;
    } VECS[7] = {
      {"", ""},
      {"f", "Zg=="},
      {"fo", "Zm8="},
      {"foo", "Zm9v"},
      {"foob", "Zm9vYg=="},
      {"fooba", "Zm9vYmE="},
      {"foobar", "Zm9vYmFy"},
    };
    size_t i;
    for (i = 0u; i < 7u; i++) {
      char enc[32];
      size_t elen = 0u;
      unsigned char dec[32];
      size_t dlen = 0u;
      size_t rlen = strlen(VECS[i].raw);
      size_t blen = strlen(VECS[i].b64);
      if (x402_b64_encode((const unsigned char *)VECS[i].raw, rlen, enc, sizeof enc, &elen) &&
          elen == blen && strcmp(enc, VECS[i].b64) == 0) {
        n_wire++;
      } else {
        failf("b64-enc", VECS[i].raw);
      }
      if (x402_b64_decode(VECS[i].b64, blen, dec, sizeof dec, &dlen) &&
          dlen == rlen && (rlen == 0u || memcmp(dec, VECS[i].raw, rlen) == 0)) {
        n_wire++;
      } else {
        failf("b64-dec", VECS[i].b64);
      }
    }
  }

  /* 6 strict base64 refusals */
  {
    static const char *BAD_B64[6] = {
      "abc",      /* bad length % 4 */
      "Zm9$",     /* bad alphabet */
      "Zm 9",     /* whitespace */
      "Zm=v",     /* inner '=' */
      "Zh==",     /* non-zero unused 4 bits */
      "Zm9=",     /* non-zero unused 2 bits */
    };
    size_t i;
    for (i = 0u; i < 6u; i++) {
      unsigned char dec[16];
      size_t dlen = 0u;
      if (!x402_b64_decode(BAD_B64[i], strlen(BAD_B64[i]), dec, sizeof dec, &dlen)) {
        n_wire++;
      } else {
        failf("b64-refuse", BAD_B64[i]);
      }
    }
  }

  /* Header = base64(body) and field checks on all 3 paid routes */
  {
    static const struct {
      const char *path;
      const char *amt;
    } ROUTES[3] = {
      {"/v1/check-circuit", "50000"},
      {"/v1/query-laws", "10000"},
      {"/v1/verify-record-proof", "20000"},
    };
    size_t i;
    for (i = 0u; i < 3u; i++) {
      char req[256];
      ParsedResp r;
      unsigned char dec[4096];
      size_t dlen = 0u;
      Arena a;
      const JsonValue *root = NULL;
      const JsonValue *acc_arr;
      const JsonValue *acc0;
      const JsonValue *res;
      const JsonValue *ext;
      int ok = 0;

      snprintf(req, sizeof req, "POST %s HTTP/1.1\r\nContent-Length: 2\r\n\r\n{}", ROUTES[i].path);
      arena_init(&a, TEST_ARENA_BYTES);
      if (run_stdio_req(env, req, strlen(req), &r) && r.status == 402 && r.has_pay_req &&
          x402_b64_decode(r.pay_req, strlen(r.pay_req), dec, sizeof dec, &dlen) &&
          dlen == r.body_len && memcmp(dec, r.body, r.body_len) == 0 &&
          jsonin_parse(&a, r.body, r.body_len, &root) == JSONIN_OK &&
          root != NULL && root->kind == JSON_OBJECT) {
        const JsonValue *ver = jsonin_get(root, "x402Version");
        res = jsonin_get(root, "resource");
        acc_arr = jsonin_get(root, "accepts");
        acc0 = (acc_arr != NULL && acc_arr->kind == JSON_ARRAY) ? acc_arr->first : NULL;
        ext = acc0 != NULL ? jsonin_get(acc0, "extra") : NULL;
        if (ver != NULL && ver->kind == JSON_NUMBER && ver->len == 1u && ver->text[0] == '2' &&
            res != NULL && res->kind == JSON_OBJECT &&
            acc0 != NULL && acc0->kind == JSON_OBJECT &&
            ext != NULL && ext->kind == JSON_OBJECT &&
            jsonin_get(ext, "placeholder") != NULL &&
            jsonin_get(ext, "placeholder")->kind == JSON_TRUE) {
          const JsonValue *amt = jsonin_get(acc0, "amount");
          const JsonValue *net = jsonin_get(acc0, "network");
          const JsonValue *ast = jsonin_get(acc0, "asset");
          const JsonValue *pay = jsonin_get(acc0, "payTo");
          const JsonValue *sch = jsonin_get(acc0, "scheme");
          const JsonValue *tmo = jsonin_get(acc0, "maxTimeoutSeconds");
          const JsonValue *rurl = jsonin_get(res, "url");
          const JsonValue *rmime = jsonin_get(res, "mimeType");
          char want_url[128];
          snprintf(want_url, sizeof want_url, "https://example.invalid%s", ROUTES[i].path);
          if (amt != NULL && amt->kind == JSON_STRING && amt->len == strlen(ROUTES[i].amt) &&
              memcmp(amt->text, ROUTES[i].amt, amt->len) == 0 &&
              net != NULL && net->kind == JSON_STRING && net->len == 12u &&
              memcmp(net->text, "eip155:84532", 12u) == 0 &&
              ast != NULL && ast->kind == JSON_STRING && ast->len == 42u &&
              memcmp(ast->text, "0x036CbD53842c5426634e7929541eC2318f3dCF7e", 42u) == 0 &&
              pay != NULL && pay->kind == JSON_STRING && pay->len == 42u &&
              memcmp(pay->text, "0x0000000000000000000000000000000000000000", 42u) == 0 &&
              sch != NULL && sch->kind == JSON_STRING && sch->len == 5u &&
              memcmp(sch->text, "exact", 5u) == 0 &&
              tmo != NULL && tmo->kind == JSON_NUMBER && tmo->len == 2u &&
              memcmp(tmo->text, "60", 2u) == 0 &&
              rurl != NULL && rurl->kind == JSON_STRING && rurl->len == strlen(want_url) &&
              memcmp(rurl->text, want_url, rurl->len) == 0 &&
              rmime != NULL && rmime->kind == JSON_STRING && rmime->len == 16u &&
              memcmp(rmime->text, "application/json", 16u) == 0) {
            ok = 1;
          }
        }
      }
      if (ok) n_wire++;
      else failf("x402-hdr-eq-body", ROUTES[i].path);
      parsed_free(&r);
      arena_release(&a);
    }
  }

  /* 8-status ladder + per-field accepted mismatch checks on POST /v1/check-circuit */
  {
    static const char *JSON_CASES[11] = {
      NULL, /* BAD_BASE64: raw header "!!!" */
      "not-json",
      "{\"x402Version\":1,\"accepted\":{},\"payload\":{}}",
      "{\"x402Version\":2,\"accepted\":{\"scheme\":\"exact\",\"network\":\"eip155:84532\",\"amount\":\"99999\",\"asset\":\"0x036CbD53842c5426634e7929541eC2318f3dCF7e\",\"payTo\":\"0x0000000000000000000000000000000000000000\",\"maxTimeoutSeconds\":60},\"payload\":{}}",
      "{\"x402Version\":2,\"accepted\":{\"scheme\":\"exact\",\"network\":\"eip155:84532\",\"amount\":\"50000\",\"asset\":\"0x036CbD53842c5426634e7929541eC2318f3dCF7e\",\"payTo\":\"0x0000000000000000000000000000000000000000\",\"maxTimeoutSeconds\":60},\"payload\":\"bad\"}",
      "{\"x402Version\":2,\"accepted\":{\"scheme\":\"exact\",\"network\":\"eip155:84532\",\"amount\":\"50000\",\"asset\":\"0x036CbD53842c5426634e7929541eC2318f3dCF7e\",\"payTo\":\"0x0000000000000000000000000000000000000000\",\"maxTimeoutSeconds\":60},\"payload\":{\"sig\":\"0x00\"}}",
      "{\"x402Version\":2,\"accepted\":{\"scheme\":\"other\",\"network\":\"eip155:84532\",\"amount\":\"50000\",\"asset\":\"0x036CbD53842c5426634e7929541eC2318f3dCF7e\",\"payTo\":\"0x0000000000000000000000000000000000000000\",\"maxTimeoutSeconds\":60},\"payload\":{}}",
      "{\"x402Version\":2,\"accepted\":{\"scheme\":\"exact\",\"network\":\"eip155:1\",\"amount\":\"50000\",\"asset\":\"0x036CbD53842c5426634e7929541eC2318f3dCF7e\",\"payTo\":\"0x0000000000000000000000000000000000000000\",\"maxTimeoutSeconds\":60},\"payload\":{}}",
      "{\"x402Version\":2,\"accepted\":{\"scheme\":\"exact\",\"network\":\"eip155:84532\",\"amount\":\"50000\",\"asset\":\"0x1111111111111111111111111111111111111111\",\"payTo\":\"0x0000000000000000000000000000000000000000\",\"maxTimeoutSeconds\":60},\"payload\":{}}",
      "{\"x402Version\":2,\"accepted\":{\"scheme\":\"exact\",\"network\":\"eip155:84532\",\"amount\":\"50000\",\"asset\":\"0x036CbD53842c5426634e7929541eC2318f3dCF7e\",\"payTo\":\"0x1111111111111111111111111111111111111111\",\"maxTimeoutSeconds\":60},\"payload\":{}}",
      "{\"x402Version\":2,\"accepted\":{\"scheme\":\"exact\",\"network\":\"eip155:84532\",\"amount\":\"50000\",\"asset\":\"0x036CbD53842c5426634e7929541eC2318f3dCF7e\",\"payTo\":\"0x0000000000000000000000000000000000000000\",\"maxTimeoutSeconds\":30},\"payload\":{}}",
    };
    static const X402PayStatus WANT_ST[11] = {
      X402_PAY_BAD_BASE64,
      X402_PAY_BAD_JSON,
      X402_PAY_BAD_VERSION,
      X402_PAY_MISMATCH,
      X402_PAY_BAD_PAYLOAD,
      X402_PAY_WELL_FORMED,
      X402_PAY_MISMATCH,
      X402_PAY_MISMATCH,
      X402_PAY_MISMATCH,
      X402_PAY_MISMATCH,
      X402_PAY_MISMATCH,
    };
    ParsedResp r;
    size_t i;

    /* 1. ABSENT */
    {
      const char *q = "POST /v1/check-circuit HTTP/1.1\r\nContent-Length: 2\r\n\r\n{}";
      if (run_stdio_req(env, q, strlen(q), &r) && r.status == 402 &&
          body_has(&r, x402_pay_error(X402_PAY_ABSENT))) n_wire++;
      else failf("ladder-absent", "expected absent error");
      parsed_free(&r);
    }
    /* 2. V1 X-PAYMENT */
    {
      const char *q = "POST /v1/check-circuit HTTP/1.1\r\nX-PAYMENT: e30=\r\nContent-Length: 2\r\n\r\n{}";
      if (run_stdio_req(env, q, strlen(q), &r) && r.status == 402 &&
          body_has(&r, x402_pay_error(X402_PAY_V1))) n_wire++;
      else failf("ladder-v1", "expected v1 hint error");
      parsed_free(&r);
    }
    /* 3..13. PAYMENT-SIGNATURE ladder + accepted field mismatches */
    for (i = 0u; i < 11u; i++) {
      char b64[1024];
      char req[1536];
      size_t blen = 0u;
      if (JSON_CASES[i] == NULL) {
        strcpy(b64, "!!!");
      } else {
        x402_b64_encode((const unsigned char *)JSON_CASES[i], strlen(JSON_CASES[i]), b64, sizeof b64, &blen);
      }
      snprintf(req, sizeof req,
               "POST /v1/check-circuit HTTP/1.1\r\nPAYMENT-SIGNATURE: %s\r\nContent-Length: 2\r\n\r\n{}",
               b64);
      if (run_stdio_req(env, req, strlen(req), &r) && r.status == 402 &&
          body_has(&r, x402_pay_error(WANT_ST[i]))) {
        n_wire++;
      } else {
        failf("ladder-sig", x402_pay_error(WANT_ST[i]));
      }
      parsed_free(&r);
    }
  }

  /* 2 PAYMENT-SIGNATURE headers -> 400 */
  {
    ParsedResp r;
    const char *q = "POST /v1/check-circuit HTTP/1.1\r\nPAYMENT-SIGNATURE: e30=\r\nPAYMENT-SIGNATURE: e30=\r\nContent-Length: 2\r\n\r\n{}";
    if (run_stdio_req(env, q, strlen(q), &r) && r.status == 400 && resp_ok_framing(&r)) n_wire++;
    else failf("dup-pay-sig", "expected 400");
    parsed_free(&r);
  }

  /* Config: example file loads; 1 override changes amount; 8 bad configs refused */
  {
    Arena a;
    ServeConfig cfg;
    Diag diag;
    char tmp_path[256];

    arena_init(&a, TEST_ARENA_BYTES);
    diag_init(&diag);
    if (serve_config_load(&a, example_cfg_path, &cfg, &diag) &&
        cfg.placeholder == 1 &&
        strcmp(cfg.network, "eip155:84532") == 0 &&
        strcmp(cfg.asset, "0x036CbD53842c5426634e7929541eC2318f3dCF7e") == 0 &&
        strcmp(cfg.pay_to, "0x0000000000000000000000000000000000000000") == 0 &&
        strcmp(cfg.price_check_circuit, "50000") == 0 &&
        strcmp(cfg.price_query_laws, "10000") == 0 &&
        strcmp(cfg.price_verify_record_proof, "20000") == 0) {
      n_wire++;
    } else {
      failf("cfg-example", diag.set ? diag.msg : "example config mismatch");
    }
    arena_release(&a);

    /* 1 override changes amount */
    if (write_temp_file(tmp_path, sizeof tmp_path, "ov.json",
                        "{\"schema\":\"notary-serve-v1\",\"prices\":{\"check-circuit\":\"75000\"}}")) {
      ServeEnv oenv = *env;
      ParsedResp r;
      const char *q = "POST /v1/check-circuit HTTP/1.1\r\nContent-Length: 2\r\n\r\n{}";
      arena_init(&a, TEST_ARENA_BYTES);
      diag_init(&diag);
      if (serve_config_load(&a, tmp_path, &cfg, &diag)) {
        oenv.cfg = &cfg;
        if (run_stdio_req(&oenv, q, strlen(q), &r) && r.status == 402 &&
            body_has(&r, "\"amount\":\"75000\"")) {
          n_wire++;
        } else {
          failf("cfg-override", "402 did not reflect override price 75000");
        }
        parsed_free(&r);
      } else {
        failf("cfg-override", diag.msg);
      }
      arena_release(&a);
      remove(tmp_path);
    } else {
      failf("cfg-override", "cannot write temp file");
    }

    /* 8 bad configs refused with SERVE_CONFIG */
    {
      static const char *BAD_CFGS[8] = {
        "{\"schema\":\"notary-serve-v1\",\"extraKey\":1}",
        "{\"schema\":\"wrong-v1\"}",
        "{\"schema\":\"notary-serve-v1\",\"payTo\":\"0x1234\"}",
        "{\"schema\":\"notary-serve-v1\",\"network\":\"solana:1\"}",
        "{\"schema\":\"notary-serve-v1\",\"prices\":{\"check-circuit\":\"050000\"}}",
        "{\"schema\":\"notary-serve-v1\",\"placeholder\":true,\"placeholder\":false}",
        "{\"schema\":\"notary-serve-v1\",\"facilitator\":\"\"}",
        "{}",
      };
      size_t i;
      for (i = 0u; i < 8u; i++) {
        if (write_temp_file(tmp_path, sizeof tmp_path, "bad.json", BAD_CFGS[i])) {
          arena_init(&a, TEST_ARENA_BYTES);
          diag_init(&diag);
          if (!serve_config_load(&a, tmp_path, &cfg, &diag) && diag.set &&
              diag.code != NULL && strcmp(diag.code, "SERVE_CONFIG") == 0) {
            n_wire++;
          } else {
            failf("cfg-bad", BAD_CFGS[i]);
          }
          arena_release(&a);
          remove(tmp_path);
        } else {
          failf("cfg-bad", "cannot write temp file");
        }
      }
    }

    /* Fail-closed 402 even when config sets placeholder:false + well-formed PAYMENT-SIGNATURE */
    if (write_temp_file(tmp_path, sizeof tmp_path, "nonph.json",
                        "{\"schema\":\"notary-serve-v1\",\"placeholder\":false}")) {
      ServeEnv fenv = *env;
      ParsedResp r;
      const char *wf =
        "{\"x402Version\":2,\"accepted\":{\"scheme\":\"exact\",\"network\":\"eip155:84532\","
        "\"amount\":\"50000\",\"asset\":\"0x036CbD53842c5426634e7929541eC2318f3dCF7e\","
        "\"payTo\":\"0x0000000000000000000000000000000000000000\",\"maxTimeoutSeconds\":60},"
        "\"payload\":{\"sig\":\"0x00\"}}";
      char b64[1024];
      char req[1536];
      size_t blen = 0u;
      arena_init(&a, TEST_ARENA_BYTES);
      diag_init(&diag);
      if (serve_config_load(&a, tmp_path, &cfg, &diag) && cfg.placeholder == 0 &&
          x402_b64_encode((const unsigned char *)wf, strlen(wf), b64, sizeof b64, &blen)) {
        fenv.cfg = &cfg;
        snprintf(req, sizeof req,
                 "POST /v1/check-circuit HTTP/1.1\r\nPAYMENT-SIGNATURE: %s\r\nContent-Length: 2\r\n\r\n{}",
                 b64);
        if (run_stdio_req(&fenv, req, strlen(req), &r) && r.status == 402 && resp_ok_framing(&r) &&
            body_has(&r, x402_pay_error(X402_PAY_WELL_FORMED))) {
          n_wire++;
        } else {
          failf("cfg-placeholder-false-402", "expected fail-closed 402 with no_facilitator_configured");
        }
        parsed_free(&r);
      } else {
        failf("cfg-placeholder-false-402", diag.set ? diag.msg : "load failed");
      }
      arena_release(&a);
      remove(tmp_path);
    } else {
      failf("cfg-placeholder-false-402", "cannot write temp file");
    }
  }

  *out_wire = n_wire;
}

/* ---- 3. Independent RFC 9162 proof generator & tool handler tests ---- */

static size_t largest_pow2_lt(size_t n) {
  size_t k = 1u;
  while (k * 2u < n) k *= 2u;
  return k;
}

static void rfc_mth(const MHasher *h, const MDigest *leaves, size_t n, MDigest *out) {
  size_t k;
  MDigest l;
  MDigest r;
  if (n == 0u) {
    merkle_empty(h, out);
    return;
  }
  if (n == 1u) {
    *out = leaves[0];
    return;
  }
  k = largest_pow2_lt(n);
  rfc_mth(h, leaves, k, &l);
  rfc_mth(h, leaves + k, n - k, &r);
  merkle_node(h, &l, &r, out);
}

static void rfc_inc_path(const MHasher *h, size_t m, const MDigest *leaves, size_t n,
                         MDigest *path, size_t *pn) {
  size_t k;
  if (n <= 1u) return;
  k = largest_pow2_lt(n);
  if (m < k) {
    rfc_inc_path(h, m, leaves, k, path, pn);
    rfc_mth(h, leaves + k, n - k, &path[(*pn)++]);
  } else {
    rfc_inc_path(h, m - k, leaves + k, n - k, path, pn);
    rfc_mth(h, leaves, k, &path[(*pn)++]);
  }
}

static void rfc_subproof(const MHasher *h, size_t m, const MDigest *leaves, size_t n,
                         int b, MDigest *path, size_t *pn) {
  size_t k;
  if (m == n) {
    if (!b) rfc_mth(h, leaves, n, &path[(*pn)++]);
    return;
  }
  k = largest_pow2_lt(n);
  if (m <= k) {
    rfc_subproof(h, m, leaves, k, b, path, pn);
    rfc_mth(h, leaves + k, n - k, &path[(*pn)++]);
  } else {
    rfc_subproof(h, m - k, leaves + k, n - k, 0, path, pn);
    rfc_mth(h, leaves, k, &path[(*pn)++]);
  }
}

static void digest_to_hex(const MDigest *d, char out[65]) {
  static const char H[] = "0123456789abcdef";
  size_t i;
  for (i = 0u; i < MERKLE_DIGEST; i++) {
    out[2u * i] = H[(d->b[i] >> 4) & 0x0Fu];
    out[2u * i + 1u] = H[d->b[i] & 0x0Fu];
  }
  out[64] = '\0';
}

static int run_tool(int (*fn)(const ServeToolEnv *, const char *, size_t, FILE *),
                    const ServeToolEnv *env, const char *body, char *out_buf, size_t out_cap) {
  FILE *f = tmpfile();
  int rc;
  long sz;
  size_t n;
  if (f == NULL) return -1;
  rc = fn(env, body, strlen(body), f);
  fflush(f);
  sz = ftell(f);
  if (sz < 0) sz = 0;
  n = (size_t)sz;
  if (n >= out_cap) n = out_cap - 1u;
  rewind(f);
  if (n > 0u) n = fread(out_buf, 1u, n, f);
  out_buf[n] = '\0';
  fclose(f);
  return rc;
}

static void build_inc_json(char *buf, size_t cap, const char *hash_name,
                           size_t idx, size_t sz, const MDigest *leaf,
                           const MDigest *path, size_t pn, const MDigest *root) {
  char lh[65];
  char rh[65];
  size_t off = 0u;
  size_t i;
  digest_to_hex(leaf, lh);
  digest_to_hex(root, rh);
  off += (size_t)snprintf(buf + off, cap - off,
                          "{\"hash\":\"%s\",\"kind\":\"inclusion\",\"index\":\"%zu\",\"size\":\"%zu\",\"leaf\":\"%s\",\"root\":\"%s\",\"path\":[",
                          hash_name, idx, sz, lh, rh);
  for (i = 0u; i < pn; i++) {
    char ph[65];
    digest_to_hex(&path[i], ph);
    off += (size_t)snprintf(buf + off, cap - off, "%s\"%s\"", i == 0u ? "" : ",", ph);
  }
  snprintf(buf + off, cap - off, "]}");
}

static void build_con_json(char *buf, size_t cap, const char *hash_name,
                           size_t old_sz, size_t new_sz, const MDigest *r1,
                           const MDigest *r2, const MDigest *path, size_t pn) {
  char h1[65];
  char h2[65];
  size_t off = 0u;
  size_t i;
  digest_to_hex(r1, h1);
  digest_to_hex(r2, h2);
  off += (size_t)snprintf(buf + off, cap - off,
                          "{\"hash\":\"%s\",\"kind\":\"consistency\",\"old\":\"%zu\",\"new\":\"%zu\",\"root1\":\"%s\",\"root2\":\"%s\",\"path\":[",
                          hash_name, old_sz, new_sz, h1, h2);
  for (i = 0u; i < pn; i++) {
    char ph[65];
    digest_to_hex(&path[i], ph);
    off += (size_t)snprintf(buf + off, cap - off, "%s\"%s\"", i == 0u ? "" : ",", ph);
  }
  snprintf(buf + off, cap - off, "]}");
}

static void test_tool_handlers(const ServeToolEnv *tenv, int *out_tools) {
  int n_tools = 0;
  char out[8192];
  int rc;

  /* --- check-circuit (10 checks) --- */
  /* 1. sat PLONKish */
  {
    const char *req =
      "{\"mode\":\"plonkish\",\"source\":"
      "\"def r : F BN254 -> F BN254 -> Type 0 := fun (p : F BN254) => fun (w : F BN254) => Path (F BN254) (fMul BN254 w w) p\\n"
      "def z : Proof := zkProve (F BN254) (F BN254) r (mkStmt (F BN254) 9) (mkWitness (F BN254) 3) refl\\n\"}";
    rc = run_tool(serve_tool_check_circuit, tenv, req, out, sizeof out);
    if (rc == 200 && strcmp(out, "{\"ok\":true,\"mode\":\"plonkish\",\"circuits\":1}") == 0) n_tools++;
    else failf("tool-cir-plonkish", out);
  }
  /* 2. sat AIR */
  {
    const char *req =
      "{\"mode\":\"air\",\"source\":"
      "\"def r : F Goldilocks -> F Goldilocks -> Type 0 := fun (p : F Goldilocks) => fun (w : F Goldilocks) => Path (F Goldilocks) (fMul Goldilocks w w) p\\n"
      "def z : Proof := zkProve (F Goldilocks) (F Goldilocks) r (mkStmt (F Goldilocks) 9) (mkWitness (F Goldilocks) 3) refl\\n\"}";
    rc = run_tool(serve_tool_check_circuit, tenv, req, out, sizeof out);
    if (rc == 200 && strcmp(out, "{\"ok\":true,\"mode\":\"air\",\"circuits\":1}") == 0) n_tools++;
    else failf("tool-cir-air", out);
  }
  /* 3. unconstrained witness refusal */
  {
    const char *req =
      "{\"mode\":\"plonkish\",\"source\":"
      "\"def r : F BN254 -> F BN254 -> Type 0 := fun (p : F BN254) => fun (w : F BN254) => Path (F BN254) p p\\n"
      "def z : Proof := zkProve (F BN254) (F BN254) r (mkStmt (F BN254) 9) (mkWitness (F BN254) 3) refl\\n\"}";
    rc = run_tool(serve_tool_check_circuit, tenv, req, out, sizeof out);
    if (rc == 200 && strstr(out, "\"ok\":false") != NULL &&
        strstr(out, "\"code\":\"CIRCUIT_UNCONSTRAINED\"") != NULL) n_tools++;
    else failf("tool-cir-uncon", out);
  }
  /* 4. wrong field refusal */
  {
    const char *req =
      "{\"mode\":\"air\",\"source\":"
      "\"def r : F BN254 -> F BN254 -> Type 0 := fun (p : F BN254) => fun (w : F BN254) => Path (F BN254) (fMul BN254 w w) p\\n"
      "def z : Proof := zkProve (F BN254) (F BN254) r (mkStmt (F BN254) 9) (mkWitness (F BN254) 3) refl\\n\"}";
    rc = run_tool(serve_tool_check_circuit, tenv, req, out, sizeof out);
    if (rc == 200 && strstr(out, "\"ok\":false") != NULL &&
        strstr(out, "\"code\":\"CIRCUIT_FIELD\"") != NULL) n_tools++;
    else failf("tool-cir-field", out);
  }
  /* 5. wrong witness/statement (type refusal) */
  {
    const char *req =
      "{\"mode\":\"plonkish\",\"source\":"
      "\"def r : F BN254 -> F BN254 -> Type 0 := fun (p : F BN254) => fun (w : F BN254) => Path (F BN254) (fMul BN254 w w) p\\n"
      "def z : Proof := zkProve (F BN254) (F BN254) r (mkStmt (F BN254) 10) (mkWitness (F BN254) 3) refl\\n\"}";
    rc = run_tool(serve_tool_check_circuit, tenv, req, out, sizeof out);
    if (rc == 200 && strstr(out, "\"ok\":false") != NULL) n_tools++;
    else failf("tool-cir-unsat", out);
  }
  /* 6..9. 4 input faults */
  {
    static const char *BAD_CIR[4] = {
      "{bad json",
      "{\"mode\":\"plonkish\",\"source\":\"\",\"extra\":1}",
      "{\"mode\":\"groth16\",\"source\":\"\"}",
      "{\"mode\":\"plonkish\"}",
    };
    size_t i;
    for (i = 0u; i < 4u; i++) {
      rc = run_tool(serve_tool_check_circuit, tenv, BAD_CIR[i], out, sizeof out);
      if (rc == 400 && strstr(out, "\"error\":") != NULL) n_tools++;
      else failf("tool-cir-400", out);
    }
  }
  /* 10. depth 33 JSON nesting */
  {
    char deep[128];
    size_t i;
    for (i = 0u; i < 33u; i++) deep[i] = '[';
    for (i = 0u; i < 33u; i++) deep[33u + i] = ']';
    deep[66] = '\0';
    rc = run_tool(serve_tool_check_circuit, tenv, deep, out, sizeof out);
    if (rc == 400 && strstr(out, "nesting") != NULL) n_tools++;
    else failf("tool-cir-depth33", out);
  }

  /* --- query-laws (5 checks) --- */
  /* 11. query name from fixture db, and extract hash for check 12 */
  {
    char found_hash[65];
    found_hash[0] = '\0';
    rc = run_tool(serve_tool_query_laws, tenv, "{\"form\":\"name\",\"arg\":\"serveId\"}", out, sizeof out);
    if (rc == 200 && strstr(out, "\"ok\":true") != NULL &&
        strstr(out, "\"form\":\"name\"") != NULL && strstr(out, "serveId") != NULL) {
      const char *hp = strstr(out, "\\\"hash\\\":\\\"");
      if (hp != NULL) {
        hp += 11;
        if (strlen(hp) >= 64u) {
          memcpy(found_hash, hp, 64u);
          found_hash[64] = '\0';
        }
      }
      n_tools++;
    } else {
      failf("tool-query-name", out);
    }

    /* 12. query type (exercises domain join) */
    if (found_hash[0] != '\0') {
      char qreq[256];
      snprintf(qreq, sizeof qreq, "{\"form\":\"type\",\"arg\":\"%s\"}", found_hash);
      rc = run_tool(serve_tool_query_laws, tenv, qreq, out, sizeof out);
      if (rc == 200 && strstr(out, "\"ok\":true") != NULL &&
          strstr(out, "\"form\":\"type\"") != NULL && strstr(out, "U64") != NULL) {
        n_tools++;
      } else {
        failf("tool-query-type", out);
      }
    } else {
      failf("tool-query-type", "could not extract hash from name query");
    }
  }
  /* 13. unknown query form -> 400 */
  rc = run_tool(serve_tool_query_laws, tenv, "{\"form\":\"bogus\",\"arg\":\"x\"}", out, sizeof out);
  if (rc == 400 && strstr(out, "\"error\":") != NULL) n_tools++;
  else failf("tool-query-badform", out);
  /* 14. no db -> 200 ok:false DB_OPEN */
  {
    ServeToolEnv nodb;
    nodb.db_path = "/tmp/notary_no_such_db_file_12345.db";
    nodb.mode = CHECK_GUEST;
    rc = run_tool(serve_tool_query_laws, &nodb, "{\"form\":\"name\",\"arg\":\"x\"}", out, sizeof out);
    if (rc == 200 && strstr(out, "\"ok\":false") != NULL &&
        strstr(out, "\"code\":\"DB_OPEN\"") != NULL) n_tools++;
    else failf("tool-query-nodb", out);
  }
  /* 15. unknown key -> 400 */
  rc = run_tool(serve_tool_query_laws, tenv, "{\"form\":\"name\",\"arg\":\"x\",\"z\":1}", out, sizeof out);
  if (rc == 400 && strstr(out, "\"error\":") != NULL) n_tools++;
  else failf("tool-query-unkkey", out);

  /* --- verify-record-proof (11 checks) --- */
  {
    P2Params p2;
    MHasher h_sha;
    MHasher h_p2;
    MDigest leaves_sha[7];
    MDigest leaves_p2[7];
    MDigest root7_sha;
    MDigest root3_sha;
    MDigest root7_p2;
    MDigest root4_p2;
    MDigest path[64];
    size_t pn;
    char req[8192];
    size_t i;

    p2_params(&p2);
    h_sha.kind = HASH_SHA256;
    h_sha.p2 = NULL;
    h_p2.kind = HASH_POSEIDON2;
    h_p2.p2 = &p2;

    for (i = 0u; i < 7u; i++) {
      unsigned char msg[8];
      msg[0] = (unsigned char)('a' + i);
      msg[1] = (unsigned char)('0' + i);
      merkle_leaf(&h_sha, msg, 2u, &leaves_sha[i]);
      merkle_leaf(&h_p2, msg, 2u, &leaves_p2[i]);
    }
    rfc_mth(&h_sha, leaves_sha, 7u, &root7_sha);
    rfc_mth(&h_sha, leaves_sha, 3u, &root3_sha);
    rfc_mth(&h_p2, leaves_p2, 7u, &root7_p2);
    rfc_mth(&h_p2, leaves_p2, 4u, &root4_p2);

    /* 16. SHA-256 inclusion valid (leaf 3 of 7) */
    pn = 0u;
    rfc_inc_path(&h_sha, 3u, leaves_sha, 7u, path, &pn);
    build_inc_json(req, sizeof req, "sha256", 3u, 7u, &leaves_sha[3], path, pn, &root7_sha);
    rc = run_tool(serve_tool_verify_record_proof, tenv, req, out, sizeof out);
    if (rc == 200 && strcmp(out, "{\"ok\":true,\"kind\":\"inclusion\",\"hash\":\"sha256\",\"valid\":true}") == 0) {
      n_tools++;
    } else failf("tool-proof-sha-inc", out);

    /* 17. SHA-256 consistency valid (3 -> 7) */
    pn = 0u;
    rfc_subproof(&h_sha, 3u, leaves_sha, 7u, 1, path, &pn);
    build_con_json(req, sizeof req, "sha256", 3u, 7u, &root3_sha, &root7_sha, path, pn);
    rc = run_tool(serve_tool_verify_record_proof, tenv, req, out, sizeof out);
    if (rc == 200 && strcmp(out, "{\"ok\":true,\"kind\":\"consistency\",\"hash\":\"sha256\",\"valid\":true}") == 0) {
      n_tools++;
    } else failf("tool-proof-sha-con", out);

    /* 18. Poseidon2 inclusion valid (leaf 5 of 7) */
    pn = 0u;
    rfc_inc_path(&h_p2, 5u, leaves_p2, 7u, path, &pn);
    build_inc_json(req, sizeof req, "poseidon2", 5u, 7u, &leaves_p2[5], path, pn, &root7_p2);
    rc = run_tool(serve_tool_verify_record_proof, tenv, req, out, sizeof out);
    if (rc == 200 && strcmp(out, "{\"ok\":true,\"kind\":\"inclusion\",\"hash\":\"poseidon2\",\"valid\":true}") == 0) {
      n_tools++;
    } else failf("tool-proof-p2-inc", out);

    /* 19. Poseidon2 consistency valid (4 -> 7) */
    pn = 0u;
    rfc_subproof(&h_p2, 4u, leaves_p2, 7u, 1, path, &pn);
    build_con_json(req, sizeof req, "poseidon2", 4u, 7u, &root4_p2, &root7_p2, path, pn);
    rc = run_tool(serve_tool_verify_record_proof, tenv, req, out, sizeof out);
    if (rc == 200 && strcmp(out, "{\"ok\":true,\"kind\":\"consistency\",\"hash\":\"poseidon2\",\"valid\":true}") == 0) {
      n_tools++;
    } else failf("tool-proof-p2-con", out);

    /* Prepare SHA-256 leaf 3 of 7 path for tamper checks */
    pn = 0u;
    rfc_inc_path(&h_sha, 3u, leaves_sha, 7u, path, &pn);

    /* 20. tampered leaf */
    {
      MDigest bad = leaves_sha[3];
      bad.b[0] ^= 0x01u;
      build_inc_json(req, sizeof req, "sha256", 3u, 7u, &bad, path, pn, &root7_sha);
      rc = run_tool(serve_tool_verify_record_proof, tenv, req, out, sizeof out);
      if (rc == 200 && strstr(out, "\"valid\":false") != NULL) n_tools++;
      else failf("tool-proof-badleaf", out);
    }
    /* 21. tampered index */
    build_inc_json(req, sizeof req, "sha256", 2u, 7u, &leaves_sha[3], path, pn, &root7_sha);
    rc = run_tool(serve_tool_verify_record_proof, tenv, req, out, sizeof out);
    if (rc == 200 && strstr(out, "\"valid\":false") != NULL) n_tools++;
    else failf("tool-proof-badidx", out);
    /* 22. tampered size (tree of 4 leaves has different proof shape than 7) */
    build_inc_json(req, sizeof req, "sha256", 3u, 4u, &leaves_sha[3], path, pn, &root7_sha);
    rc = run_tool(serve_tool_verify_record_proof, tenv, req, out, sizeof out);
    if (rc == 200 && strstr(out, "\"valid\":false") != NULL) n_tools++;
    else failf("tool-proof-badsz", out);
    /* 23. tampered root */
    {
      MDigest bad = root7_sha;
      bad.b[31] ^= 0x80u;
      build_inc_json(req, sizeof req, "sha256", 3u, 7u, &leaves_sha[3], path, pn, &bad);
      rc = run_tool(serve_tool_verify_record_proof, tenv, req, out, sizeof out);
      if (rc == 200 && strstr(out, "\"valid\":false") != NULL) n_tools++;
      else failf("tool-proof-badroot", out);
    }
    /* 24. bad hex (uppercase refused -> 400) */
    {
      const char *badhex =
        "{\"hash\":\"sha256\",\"kind\":\"inclusion\",\"index\":\"0\",\"size\":\"1\","
        "\"leaf\":\"AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA\","
        "\"root\":\"0000000000000000000000000000000000000000000000000000000000000000\",\"path\":[]}";
      rc = run_tool(serve_tool_verify_record_proof, tenv, badhex, out, sizeof out);
      if (rc == 400 && strstr(out, "\"error\":") != NULL) n_tools++;
      else failf("tool-proof-badhex", out);
    }
    /* 25. path too long (65 entries -> 400) */
    {
      size_t off = 0u;
      off += (size_t)snprintf(req + off, sizeof req - off,
                              "{\"hash\":\"sha256\",\"kind\":\"inclusion\",\"index\":\"0\",\"size\":\"1\","
                              "\"leaf\":\"0000000000000000000000000000000000000000000000000000000000000000\","
                              "\"root\":\"0000000000000000000000000000000000000000000000000000000000000000\",\"path\":[");
      for (i = 0u; i < 65u; i++) {
        off += (size_t)snprintf(req + off, sizeof req - off,
                                "%s\"0000000000000000000000000000000000000000000000000000000000000000\"",
                                i == 0u ? "" : ",");
      }
      snprintf(req + off, sizeof req - off, "]}");
      rc = run_tool(serve_tool_verify_record_proof, tenv, req, out, sizeof out);
      if (rc == 400 && strstr(out, "\"error\":") != NULL) n_tools++;
      else failf("tool-proof-longpath", out);
    }
    /* 26. uint64 overflow -> 400 */
    {
      const char *ovf =
        "{\"hash\":\"sha256\",\"kind\":\"inclusion\",\"index\":\"0\",\"size\":\"18446744073709551616\","
        "\"leaf\":\"0000000000000000000000000000000000000000000000000000000000000000\","
        "\"root\":\"0000000000000000000000000000000000000000000000000000000000000000\",\"path\":[]}";
      rc = run_tool(serve_tool_verify_record_proof, tenv, ovf, out, sizeof out);
      if (rc == 400 && strstr(out, "\"error\":") != NULL) n_tools++;
      else failf("tool-proof-u64ovf", out);
    }
  }

  *out_tools = n_tools;
}

/* ---- 4. Loopback socket tests (127.0.0.1 ephemeral port, no fork, no threads) ---- */

static int connect_loopback(uint16_t port) {
  int fd = socket(AF_INET, SOCK_STREAM, 0);
  struct sockaddr_in addr;
  if (fd < 0) return -1;
  memset(&addr, 0, sizeof addr);
  addr.sin_family = AF_INET;
  addr.sin_addr.s_addr = htonl(LOOPBACK_IPV4);
  addr.sin_port = htons(port);
  if (connect(fd, (const struct sockaddr *)&addr, (socklen_t)sizeof addr) != 0) {
    close(fd);
    return -1;
  }
  return fd;
}

static int send_all(int fd, const char *buf, size_t len) {
  size_t off = 0u;
  while (off < len) {
    ssize_t w = send(fd, buf + off, len - off, 0);
    if (w < 0) {
      if (errno == EINTR) continue;
      return 0;
    }
    if (w == 0) return 0;
    off += (size_t)w;
  }
  return 1;
}

static int read_to_eof_parse(int fd, ParsedResp *out) {
  size_t cap = 4096u;
  size_t len = 0u;
  char *buf;
  memset(out, 0, sizeof *out);
  buf = malloc(cap);
  if (buf == NULL) return 0;
  for (;;) {
    ssize_t r;
    if (len + 1024u > cap) {
      char *nb;
      cap *= 2u;
      nb = realloc(buf, cap);
      if (nb == NULL) {
        free(buf);
        return 0;
      }
      buf = nb;
    }
    r = recv(fd, buf + len, cap - len - 1u, 0);
    if (r < 0) {
      if (errno == EINTR) continue;
      free(buf);
      return 0;
    }
    if (r == 0) break;
    len += (size_t)r;
  }
  buf[len] = '\0';
  if (!parse_http_resp(buf, len, out)) {
    free(buf);
    return 0;
  }
  return 1;
}

static void test_loopback(const ServeEnv *env, int *out_sock) {
  int n_sock = 0;
  int lfd = -1;
  uint16_t bound = 0u;
  Diag diag;
  struct sockaddr_in sa;
  socklen_t salen = (socklen_t)sizeof sa;

  diag_init(&diag);
  if (!serve_listen(0u, &lfd, &bound, &diag)) {
    failf("loop-listen", diag.msg);
    *out_sock = 0;
    return;
  }

  /* 1. getsockname = 127.0.0.1 and port != 0 */
  memset(&sa, 0, sizeof sa);
  if (getsockname(lfd, (struct sockaddr *)&sa, &salen) == 0 &&
      sa.sin_family == AF_INET &&
      ntohl(sa.sin_addr.s_addr) == (uint32_t)LOOPBACK_IPV4 &&
      bound != 0u && ntohs(sa.sin_port) == bound) {
    n_sock++;
  } else {
    failf("loop-getsockname", "expected 127.0.0.1 and nonzero port");
  }

  /* 2. GET /llms.txt -> 200 */
  {
    int cfd = connect_loopback(bound);
    const char *q = "GET /llms.txt HTTP/1.1\r\nHost: 127.0.0.1\r\n\r\n";
    ParsedResp r;
    memset(&r, 0, sizeof r);
    diag_init(&diag);
    if (cfd >= 0 && send_all(cfd, q, strlen(q)) && serve_accept_one(env, lfd, &diag) &&
        read_to_eof_parse(cfd, &r) && r.status == 200 && resp_ok_framing(&r) &&
        body_has(&r, "# notary-lang")) {
      n_sock++;
    } else {
      failf("loop-get-llms", "expected 200 on loopback");
    }
    parsed_free(&r);
    if (cfd >= 0) close(cfd);
  }

  /* 3. paid POST -> 402 with PAYMENT-REQUIRED, no shutdown needed */
  {
    int cfd = connect_loopback(bound);
    const char *q = "POST /v1/check-circuit HTTP/1.1\r\nContent-Length: 2\r\n\r\n{}";
    ParsedResp r;
    memset(&r, 0, sizeof r);
    diag_init(&diag);
    if (cfd >= 0 && send_all(cfd, q, strlen(q)) && serve_accept_one(env, lfd, &diag) &&
        read_to_eof_parse(cfd, &r) && r.status == 402 && resp_ok_framing(&r) &&
        r.has_pay_req && body_has(&r, "\"amount\":\"50000\"")) {
      n_sock++;
    } else {
      failf("loop-paid-402", "expected 402 on loopback");
    }
    parsed_free(&r);
    if (cfd >= 0) close(cfd);
  }

  /* 4. EOF right after Content-Length bytes */
  {
    int cfd = connect_loopback(bound);
    const char *q = "GET /openapi.yaml HTTP/1.1\r\n\r\n";
    ParsedResp r;
    memset(&r, 0, sizeof r);
    diag_init(&diag);
    if (cfd >= 0 && send_all(cfd, q, strlen(q)) && serve_accept_one(env, lfd, &diag) &&
        read_to_eof_parse(cfd, &r) && r.status == 200 &&
        r.has_cl && r.cl_val == r.body_len && r.has_close) {
      n_sock++;
    } else {
      failf("loop-eof-after-cl", "expected exact EOF after Content-Length");
    }
    parsed_free(&r);
    if (cfd >= 0) close(cfd);
  }

  /* 5. 408 for a silent client (deadline 200 ms) */
  {
    int cfd = connect_loopback(bound);
    ParsedResp r;
    memset(&r, 0, sizeof r);
    diag_init(&diag);
    if (cfd >= 0 && serve_accept_one(env, lfd, &diag) &&
        read_to_eof_parse(cfd, &r) && r.status == 408 && resp_ok_framing(&r)) {
      n_sock++;
    } else {
      failf("loop-408-silent", "expected 408 on silent client");
    }
    parsed_free(&r);
    if (cfd >= 0) close(cfd);
  }

  /* 6. 413 with no body sent */
  {
    int cfd = connect_loopback(bound);
    const char *q = "POST /v1/check-circuit HTTP/1.1\r\nContent-Length: 2000000\r\n\r\n";
    ParsedResp r;
    memset(&r, 0, sizeof r);
    diag_init(&diag);
    if (cfd >= 0 && send_all(cfd, q, strlen(q)) && serve_accept_one(env, lfd, &diag) &&
        read_to_eof_parse(cfd, &r) && r.status == 413 && resp_ok_framing(&r)) {
      n_sock++;
    } else {
      failf("loop-413-nobody", "expected immediate 413 without body");
    }
    parsed_free(&r);
    if (cfd >= 0) close(cfd);
  }

  /* 7. 2 connections in sequence */
  {
    int c1 = connect_loopback(bound);
    int c2 = -1;
    const char *q1 = "GET /llms.txt HTTP/1.1\r\n\r\n";
    const char *q2 = "GET /.well-known/ai-donate.json HTTP/1.1\r\n\r\n";
    ParsedResp r1;
    ParsedResp r2;
    int ok1 = 0;
    int ok2 = 0;
    memset(&r1, 0, sizeof r1);
    memset(&r2, 0, sizeof r2);
    diag_init(&diag);
    if (c1 >= 0 && send_all(c1, q1, strlen(q1)) && serve_accept_one(env, lfd, &diag) &&
        read_to_eof_parse(c1, &r1) && r1.status == 200) {
      ok1 = 1;
    }
    if (c1 >= 0) close(c1);
    c2 = connect_loopback(bound);
    diag_init(&diag);
    if (c2 >= 0 && send_all(c2, q2, strlen(q2)) && serve_accept_one(env, lfd, &diag) &&
        read_to_eof_parse(c2, &r2) && r2.status == 200 && body_has(&r2, "\"placeholder\": true")) {
      ok2 = 1;
    }
    if (c2 >= 0) close(c2);
    parsed_free(&r1);
    parsed_free(&r2);
    if (ok1 && ok2) n_sock++;
    else failf("loop-2seq", "expected 2 sequential 200 responses");
  }

  close(lfd);
  *out_sock = n_sock;
}

int main(int argc, char **argv) {
  ServeConfig cfg;
  ServeEnv env;
  const char *db_path;
  const char *cfg_path;
  int n_free = 0;
  int n_paid = 0;
  int n_lim = 0;
  int n_wire = 0;
  int n_tools = 0;
  int n_sock = 0;

  if (argc < 2 || argc > 3) {
    fprintf(stderr, "usage: servetool DB_PATH [EXAMPLE_CONFIG]\n");
    return 2;
  }
  db_path = argv[1];
  cfg_path = argc == 3 ? argv[2] : "docs/serve.example.json";

  signal(SIGPIPE, SIG_IGN);
  serve_config_default(&cfg);
  memset(&env, 0, sizeof env);
  env.tool.db_path = db_path;
  env.tool.mode = CHECK_GUEST;
  env.cfg = &cfg;
  env.deadline_ms = 200u;

  test_http(&env, &n_free, &n_paid, &n_lim);
  test_stdio_open_pipe(&env);
  test_x402_wire(&env, cfg_path, &n_wire);
  test_tool_handlers(&env.tool, &n_tools);
  test_loopback(&env, &n_sock);

  printf("serve http: %d free / %d paid-402 / %d limit checks\n", n_free, n_paid, n_lim);
  printf("serve x402: %d wire checks / %d tool handler checks\n", n_wire, n_tools);
  printf("serve loopback: %d socket checks\n", n_sock);
  return g_fails == 0 ? 0 : 1;
}

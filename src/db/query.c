/* The read verb of langc (S3 U4). See query.h. */
#include <string.h>

#include "db/query.h"
#include "db/store.h"

/* The name ?1 in namespace ?2 with its hash and kind. */
#define QUERY_NAME_SQL \
  "SELECT n.name, n.hash, d.kind FROM names n JOIN defs d ON d.hash = n.hash WHERE n.name = ?1 AND n.namespace = ?2"
/* The defs row ?1 and its names in namespace ?2, sorted, as one row. */
#define QUERY_HASH_SQL \
  "SELECT d.hash, d.kind, d.type_hash, (SELECT json_group_array(n.name ORDER BY n.name) FROM names n" \
  " WHERE n.hash = d.hash AND n.namespace = ?2) FROM defs d WHERE d.hash = ?1"
/* The refs from ?1, each target with its name in namespace ?2 ('' for none). */
#define QUERY_REFS_SQL \
  "SELECT coalesce(n.name, ''), r.to_hash FROM refs r LEFT JOIN names n ON n.hash = r.to_hash AND n.namespace = ?2" \
  " WHERE r.from_hash = ?1 ORDER BY 1, 2"
/* Ruling Q-S3-10 (a): the transitive named dependents of ?1. */
#define QUERY_DEPENDENTS_SQL STORE_DEPENDENTS_SQL " ORDER BY n.name, n.hash"
/* The txlog rows whose names array holds ?1, oldest first. */
#define QUERY_HISTORY_SQL \
  "SELECT t.id, t.verb, t.names, t.counts FROM txlog t" \
  " WHERE EXISTS (SELECT 1 FROM json_each(t.names) j WHERE j.value = ?1) ORDER BY t.id"

/* One bound value: a 32-byte blob when HASH is not NULL, else TEXT. */
typedef struct {
  const unsigned char *hash;
  const char *text;
} QueryArg;

/* Prints one result row of ST on OUT. */
typedef void (*QueryRow)(sqlite3_stmt *st, FILE *out);

/* One form: prints the lines of ARG on OUT; gives the exit code 0 or 1. */
typedef int (*QueryForm)(sqlite3 *db, const char *arg, FILE *out);

/* Column COL of ST as a JSON string of lowercase hex ("" for NULL). */
static void query_hex(FILE *out, sqlite3_stmt *st, int col) {
  const unsigned char *b = sqlite3_column_blob(st, col);
  int n = b != NULL ? sqlite3_column_bytes(st, col) : 0;
  int i;
  fputc('"', out);
  for (i = 0; i < n; i++)
    fprintf(out, "%02x", b[i]);
  fputc('"', out);
}

/* Column COL of ST as a JSON string ("" for NULL). */
static void query_text(FILE *out, sqlite3_stmt *st, int col) {
  const unsigned char *t = sqlite3_column_text(st, col);
  store_json(out, t != NULL ? (const char *)t : "");
}

/* Column COL of ST (JSON text as stored) as is ("null" for NULL). */
static void query_raw(FILE *out, sqlite3_stmt *st, int col) {
  const unsigned char *t = sqlite3_column_text(st, col);
  fputs(t != NULL ? (const char *)t : "null", out);
}

/* {"name":..,"hash":..,"kind":..} from the columns name, hash, kind. */
static void query_name_row(sqlite3_stmt *st, FILE *out) {
  fputs("{\"name\":", out);
  query_text(out, st, 0);
  fputs(",\"hash\":", out);
  query_hex(out, st, 1);
  fputs(",\"kind\":", out);
  query_text(out, st, 2);
  fputs("}\n", out);
}

/* {"hash":..,"kind":..,"type":..,"names":[..]} from the columns hash,
   kind, type_hash, names (a JSON array). */
static void query_def_row(sqlite3_stmt *st, FILE *out) {
  fputs("{\"hash\":", out);
  query_hex(out, st, 0);
  fputs(",\"kind\":", out);
  query_text(out, st, 1);
  fputs(",\"type\":", out);
  query_hex(out, st, 2);
  fputs(",\"names\":", out);
  query_raw(out, st, 3);
  fputs("}\n", out);
}

/* {"name":..,"hash":..} from the columns name, hash (refs, dependents). */
static void query_pair_row(sqlite3_stmt *st, FILE *out) {
  fputs("{\"name\":", out);
  query_text(out, st, 0);
  fputs(",\"hash\":", out);
  query_hex(out, st, 1);
  fputs("}\n", out);
}

/* {"id":N,"verb":..,"names":[..],"counts":{..}} (names, counts as stored). */
static void query_tx_row(sqlite3_stmt *st, FILE *out) {
  fprintf(out, "{\"id\":%lld,\"verb\":", (long long)sqlite3_column_int64(st, 0));
  query_text(out, st, 1);
  fputs(",\"names\":", out);
  query_raw(out, st, 2);
  fputs(",\"counts\":", out);
  query_raw(out, st, 3);
  fputs("}\n", out);
}

/* Prepares SQL, binds the N values of ARGS as ?1.., and calls ROW (when not
   NULL) for each result row. Gives the row count, or -1 after one fault
   line on OUT. */
static int query_rows(sqlite3 *db, const char *sql, const QueryArg *args, int n, QueryRow row, FILE *out) {
  sqlite3_stmt *st = NULL;
  int rc = sqlite3_prepare_v2(db, sql, -1, &st, NULL);
  int count = 0;
  int k;
  for (k = 0; k < n && rc == SQLITE_OK; k++)
    rc = args[k].hash != NULL ? sqlite3_bind_blob(st, k + 1, args[k].hash, DB_HASH_BYTES, SQLITE_STATIC)
                              : sqlite3_bind_text(st, k + 1, args[k].text, -1, SQLITE_STATIC);
  for (rc = rc == SQLITE_OK ? sqlite3_step(st) : rc; rc == SQLITE_ROW; rc = sqlite3_step(st)) {
    if (row != NULL) row(st, out);
    count++;
  }
  if (rc != SQLITE_DONE)
    store_fault_line(out, "query", NULL, "", (sqlite3_errcode(db) & 0xff) == SQLITE_BUSY ? "busy" : sqlite3_errmsg(db));
  sqlite3_finalize(st);
  return rc == SQLITE_DONE ? count : -1;
}

/* HASH gets the 32 bytes of TEXT (64 hex chars, either case), and the defs
   row of HASH must exist. Gives 1, or 0 after one fault line on OUT. */
static int query_hash_arg(sqlite3 *db, const char *text, unsigned char hash[DB_HASH_BYTES], FILE *out) {
  static const char digits[] = "0123456789abcdef0123456789ABCDEF";
  QueryArg arg = {hash, NULL};
  size_t i;
  int ok = strlen(text) == 2u * DB_HASH_BYTES;
  int rows;
  memset(hash, 0, DB_HASH_BYTES);
  for (i = 0; ok && i < 2u * DB_HASH_BYTES; i++) {
    const char *d = strchr(digits, text[i]);
    ok = text[i] != '\0' && d != NULL;
    if (ok) hash[i / 2u] = (unsigned char)((hash[i / 2u] << 4) | ((d - digits) % 16));
  }
  if (!ok) {
    store_fault_line(out, "query", NULL, "", "bad hash");
    return 0;
  }
  rows = query_rows(db, "SELECT 1 FROM defs WHERE hash = ?1", &arg, 1, NULL, out);
  if (rows == 0) store_fault_line(out, "query", hash, "", "no def");
  return rows > 0;
}

/* A form on a HASH arg: the hash check, then SQL with ?1 = the hash and
   ?2 = the namespace, ROW for each row. */
static int query_on_hash(sqlite3 *db, const char *arg, const char *sql, QueryRow row, FILE *out) {
  unsigned char hash[DB_HASH_BYTES];
  QueryArg args[2] = {{hash, NULL}, {NULL, STORE_NAMESPACE}};
  return query_hash_arg(db, arg, hash, out) && query_rows(db, sql, args, 2, row, out) >= 0 ? 0 : 1;
}

static int query_name(sqlite3 *db, const char *arg, FILE *out) {
  QueryArg args[2] = {{NULL, arg}, {NULL, STORE_NAMESPACE}};
  int rows = query_rows(db, QUERY_NAME_SQL, args, 2, query_name_row, out);
  if (rows == 0) store_fault_line(out, "query", NULL, arg, "no name");
  return rows > 0 ? 0 : 1;
}

static int query_hash(sqlite3 *db, const char *arg, FILE *out) {
  return query_on_hash(db, arg, QUERY_HASH_SQL, query_def_row, out);
}

static int query_refs(sqlite3 *db, const char *arg, FILE *out) {
  return query_on_hash(db, arg, QUERY_REFS_SQL, query_pair_row, out);
}

static int query_dependents(sqlite3 *db, const char *arg, FILE *out) {
  return query_on_hash(db, arg, QUERY_DEPENDENTS_SQL, query_pair_row, out);
}

static int query_history(sqlite3 *db, const char *arg, FILE *out) {
  QueryArg args[1] = {{NULL, arg}};
  return query_rows(db, QUERY_HISTORY_SQL, args, 1, query_tx_row, out) >= 0 ? 0 : 1;
}

static const struct {
  const char *word;
  QueryForm form;
} QUERY_FORMS[] = {
  {"name", query_name},
  {"hash", query_hash},
  {"refs", query_refs},
  {"dependents", query_dependents},
  {"history", query_history},
};

static QueryForm query_find(const char *word) {
  size_t i;
  for (i = 0; i < sizeof QUERY_FORMS / sizeof QUERY_FORMS[0]; i++)
    if (strcmp(QUERY_FORMS[i].word, word) == 0) return QUERY_FORMS[i].form;
  return NULL;
}

int query_form_known(const char *form) {
  return query_find(form) != NULL;
}

int query_run(sqlite3 *db, const char *form, const char *arg, FILE *out) {
  QueryForm run = query_find(form);
  return run != NULL ? run(db, arg, out) : 2;
}

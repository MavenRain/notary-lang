/* The read verb of langc (S3 U4, design u4-design `## query`, S10 U3):
 * `langc [--kit] [--db PATH] query FORM ARG` on a database opened read-only.
 * Forms: name NAME, hash HASH, refs HASH, dependents HASH, history NAME,
 * callers HASH, type HASH, find-by-signature ARG.
 * HASH is 64 hex chars in either case. Output (ruling Q-S3-8 (a)): one JSON
 * object per line, lowercase hex, lists sorted by name then hash; an empty
 * list prints no line and exits 0. */
#ifndef NOTARY_DB_QUERY_H
#define NOTARY_DB_QUERY_H

#include <stdio.h>

#include "db/db.h"
#include "front/check.h"

/* Environment for forms that decode types or check a text signature (S10 U3).
   OUT_LIMIT > 0 stops emitting rows once ftell(out) exceeds OUT_LIMIT (S10 U5). */
typedef struct {
  Arena *arena;
  const Machine *domain;
  CheckMode mode;
  Diag *diag;
  size_t out_limit;
} QueryEnv;

/* 1 when FORM is one of the 8 known query forms, else 0. */
int query_form_known(const char *form);

/* Runs FORM with ARG on DB using ENV (may be NULL for forms that do not need
   the domain) and prints the lines on OUT. Gives 0 (ok, also for an empty
   list), 1 (one JSON fault line {"fault":"query",..} on OUT) or 2 (FORM is
   not known; no line). */
int query_run_env(sqlite3 *db, const QueryEnv *env, const char *form, const char *arg, FILE *out);

/* S3 API: query_run_env with ENV NULL. Forms that need a domain give the
   fault "no domain" and exit 1. */
int query_run(sqlite3 *db, const char *form, const char *arg, FILE *out);

#endif

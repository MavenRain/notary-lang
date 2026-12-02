/* The read verb of langc (S3 U4, design u4-design `## query`):
 * `langc [--db PATH] query FORM ARG` on a database opened read-only. The
 * forms: name NAME, hash HASH, refs HASH, dependents HASH, history NAME.
 * HASH is 64 hex chars in either case. Output (ruling Q-S3-8 (a)): one JSON
 * object per line, lowercase hex, lists sorted by name then hash; an empty
 * list prints no line and exits 0. */
#ifndef NOTARY_DB_QUERY_H
#define NOTARY_DB_QUERY_H

#include <stdio.h>

#include "db/db.h"

/* 1 when FORM is one of name, hash, refs, dependents, history, else 0. */
int query_form_known(const char *form);

/* Runs FORM with ARG on DB and prints the lines on OUT. Gives 0 (ok, also
   for an empty list), 1 (one JSON fault line {"fault":"query",..} on OUT:
   "bad hash", "no def", "no name", or the SQLite error text, "busy" for a
   lock held past DB_BUSY_MS) or 2 (FORM is not known; no line). */
int query_run(sqlite3 *db, const char *form, const char *arg, FILE *out);

#endif

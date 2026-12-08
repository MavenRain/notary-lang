/* The export printer of langc (S3 U3, gate row (5)). `export DIR` reads the
 * named program definitions of the codebase database, decodes their tree
 * bytes (the inverse of tree_encode) and prints guest surface text to
 * DIR/program.lang: one `def NAME : TYPE := BODY` line for each name, in
 * hash-dependency order (rule R3). The binder names are fresh. A shape with
 * no guest surface form gives a JSON fault line and no file. The db holds no
 * domain decls: the domain is the embedded domain file. */
#ifndef NOTARY_DB_EXPORT_H
#define NOTARY_DB_EXPORT_H

#include <stdint.h>
#include <stdio.h>

#include "db/db.h"
#include "front/core.h"

/* Exports the program definitions of DB to DIR/program.lang. M is the
   checked domain with no program: its names are taken. Success: one JSON
   counts line on OUT, gives 0. A shape with no surface form or a bad row:
   one JSON fault line {"fault":"export","hash","name","constraint"} on OUT,
   gives 1. No memory or a write failure: gives 2. */
int export_program(sqlite3 *db, const Machine *m, Arena *arena, const char *dir, FILE *out);

/* notary-lang S3 U3 (Q-S3-6 (a)): export_program on the defs whose hash is
   one of the KEEP_COUNT hashes at KEEP (32 bytes each), into a malloc buffer
   TEXT of LEN bytes (the caller frees it). A ref to a def that is not kept
   prints its stored name. Gives 0, 1 (one export fault line on OUT, TEXT
   NULL) or 2 (no memory, TEXT NULL). */
int export_text(sqlite3 *db, const Machine *m, Arena *arena, const unsigned char *keep, uint32_t keep_count, char **text, size_t *len, FILE *out);

/* notary-lang S10 U3: decodes the 'type' row of TYPE_HASH in DB and prints
   its guest surface text into ARENA. Gives 0 (*TEXT set), 1 (bad row or
   refused shape; *SHAPE names it) or 2 (no memory). */
int export_type_text(sqlite3 *db, const Machine *m, Arena *arena, const unsigned char type_hash[32], const char **text, const char **shape);

#endif

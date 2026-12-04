/* The native back end of slice S5: src/native.c. `langc build PROG --native
   OUT`. */
#ifndef LANG_NATIVE_H
#define LANG_NATIVE_H

#include <stdio.h>

#include "ir.h"

/* Writes the C99 source of PROG (src/c99.c) to a memory buffer, compiles it
   with libtcc in process and writes the executable OUT_PATH. Returns 1, or 0
   after a message on ERR (BUILD_TCC for a libtcc fault). */
int native_write(const IrProgram *prog, const char *out_path, FILE *err);

#endif

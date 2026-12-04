/* The ES module back end of slice S5: src/esm.c. `langc build PROG --esm OUT`. */
#ifndef LANG_ESM_H
#define LANG_ESM_H

#include <stdio.h>

#include "ir.h"

/* Writes the standalone ES module source of PROG on OUT. Returns 1, or 0
   after a message on ERR. */
int esm_write(const IrProgram *prog, FILE *out, FILE *err);

#endif

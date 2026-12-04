/* The C99 back end of slice S5: src/c99.c. `langc build PROG --c99 OUT`. */
#ifndef LANG_C99_H
#define LANG_C99_H

#include <stdio.h>

#include "ir.h"

/* Writes the C99 source of PROG on OUT. Returns 1, or 0 after a message on
   ERR. */
int c99_write(const IrProgram *prog, FILE *out, FILE *err);

#endif

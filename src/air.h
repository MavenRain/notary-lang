/* AIR JSON printer (notary-air v1, Goldilocks F_p), S6 U4.
 * `langc build PROG --air OUT`. */
#ifndef NOTARY_AIR_H
#define NOTARY_AIR_H

#include <stdio.h>

#include "cir.h"

/* Writes every circuit and witness of PROG in notary-air v1 JSON format to
 * OUT. Returns 1 on success, or 0 after recording a diagnostic in DIAG. */
int air_write(const CirProgram *prog, FILE *out, Diag *diag);

#endif

/* PLONKish JSON printer (notary-plonkish v1, BN254 Fr), S6 U3.
 * `langc build PROG --plonkish OUT`. */
#ifndef NOTARY_PLONKISH_H
#define NOTARY_PLONKISH_H

#include <stdio.h>

#include "cir.h"

/* Writes every circuit and witness of PROG in notary-plonkish v1 JSON format
 * to OUT. Returns 1 on success, or 0 after recording a diagnostic in DIAG. */
int plonkish_write(const CirProgram *prog, FILE *out, Diag *diag);

#endif

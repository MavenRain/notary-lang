/* The native back end (S5 U4, Q-S5-3). The C99 text of src/c99.c goes to a
   memory stream (open_memstream, POSIX 2008), then libtcc compiles it in
   process and writes the executable (agent-lang src/build.c, D5). No C file
   goes to the disk. The executable has the driver of src/c99.c: one
   `NAME ARGS` line on stdin for each call. */
#define _POSIX_C_SOURCE 200809L
#include <stdio.h>
#include <stdlib.h>

#include <libtcc.h>

#include "c99.h"
#include "native.h"

#ifndef TCC_LIB_DIR
#error "the Makefile gives TCC_LIB_DIR, the directory of libtcc1.a and include/"
#endif

typedef struct {
  FILE *err;
  int set;
} NativeErr;

/* The first libtcc message is the BUILD_TCC line; later ones add nothing. */
static void native_tcc_error(void *opaque, const char *msg) {
  NativeErr *e = opaque;
  if (!e->set) fprintf(e->err, "langc: BUILD_TCC: -: %s\n", msg);
  e->set = 1;
}

static int native_compile(const char *text, const char *out_path, NativeErr *e) {
  TCCState *s = tcc_new();
  int ok = s != NULL;
  if (s == NULL) native_tcc_error(e, "tcc_new failed");
  if (ok) {
    tcc_set_error_func(s, e, native_tcc_error);
    tcc_set_lib_path(s, TCC_LIB_DIR);
    ok = tcc_set_options(s, "-w") == 0 && tcc_set_output_type(s, TCC_OUTPUT_EXE) == 0 &&
         tcc_compile_string(s, text) == 0 && tcc_output_file(s, out_path) == 0;
    tcc_delete(s);
  }
  if (!ok) native_tcc_error(e, "libtcc failed");
  return ok;
}

int native_write(const IrProgram *prog, const char *out_path, FILE *err) {
  char *text = NULL;
  size_t len = 0;
  NativeErr e = {err, 0};
  FILE *mem = open_memstream(&text, &len);
  int ok = mem != NULL && c99_write(prog, mem, err);
  int closed = mem == NULL || fclose(mem) == 0;
  if (mem == NULL || !closed) fputs("langc: IO: -: no memory stream for the C99 source\n", err);
  ok = ok && closed && text != NULL && native_compile(text, out_path, &e);
  free(text);
  return ok;
}

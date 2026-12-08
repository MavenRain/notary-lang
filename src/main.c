/* The langc command line. SHARED by the tcc kits.
   Exit 0: ok. Exit 1: the program is refused. Exit 2: usage or IO. */
#define _POSIX_C_SOURCE 200809L
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "c99.h"
#include "check_json.h"
#include "cir.h"
#include "db/store.h"
#include "db/export.h"
#include "db/query.h"
#include "esm.h"
#include "fmt.h"
#include "front/check.h"
#include "front/front.h"
#include "front/gov.h"
#include "front/lower.h"
#include "mcp.h"
#include "native.h"
#include "plonkish.h"
#include "air.h"
#include "fhe.h"
#include "mpc.h"
#include "riscv.h"
#include "serve.h"
#include "target.h"

#define ARENA_LIMIT_BYTES ((size_t)1 << 30)

typedef enum {
  CMD_CHECK,
  CMD_EVAL,
  CMD_IR,
  CMD_ABI,
  CMD_BUILD,
  CMD_ADD, /* notary-lang S3 U3 */
  CMD_EXPORT, /* notary-lang S3 U3 */
  CMD_RENAME, /* notary-lang S3 U4 */
  CMD_QUERY, /* notary-lang S3 U4 */
  CMD_AMEND, /* notary-lang S9 U3 */
  CMD_FMT, /* notary-lang S10 U2 */
  CMD_MCP, /* notary-lang S10 U3 */
  CMD_SERVE, /* notary-lang S11 U2 */
} Command;

typedef enum {
  BUILD_NONE,
  BUILD_WASM,
  BUILD_C99,
  BUILD_ESM,
  BUILD_NATIVE,
  BUILD_PLONKISH,
  BUILD_AIR,
  BUILD_FHE,
  BUILD_MPC,
  BUILD_RISCV,
  BUILD_GOV,
} BuildTarget;

typedef struct {
  Command command;
  const char *prog_path;
  const char *entry;
  char **args;
  int arg_count;
  BuildTarget target;
  const char *out_path;
  int runtime;
  CheckMode mode; /* orbit-lang S3: --kit selects the kit mode */
  const char *db_path; /* notary-lang S3 U3: --db PATH, default notary.db */
  const char *model_path; /* notary-lang S9 U3: --model PATH */
  const char *scorer_path; /* notary-lang S9 U3: --scorer PATH */
  int json; /* notary-lang S10 U2: check --json */
  int fmt_check; /* notary-lang S10 U2: fmt --check */
  int serve_stdio; /* notary-lang S11 U2: serve --stdio */
  long serve_port; /* notary-lang S11 U2: serve --port N (-1 if unset) */
  const char *serve_config; /* notary-lang S11 U2: serve --config FILE */
} Options;

static const struct {
  const char *word;
  Command command;
} COMMANDS[] = {
  {"check", CMD_CHECK},
  {"eval", CMD_EVAL},
  {"ir", CMD_IR},
  {"abi", CMD_ABI},
  {"build", CMD_BUILD},
  {"add", CMD_ADD},
  {"export", CMD_EXPORT},
  {"rename", CMD_RENAME},
  {"query", CMD_QUERY},
  {"amend", CMD_AMEND},
  {"fmt", CMD_FMT},
  {"mcp", CMD_MCP},
  {"serve", CMD_SERVE},
};

static const struct {
  const char *flag;
  BuildTarget target;
} BUILD_TARGETS[] = {
  {"-o", BUILD_WASM},
  {"--c99", BUILD_C99},
  {"--esm", BUILD_ESM},
  {"--native", BUILD_NATIVE},
  {"--plonkish", BUILD_PLONKISH},
  {"--air", BUILD_AIR},
  {"--fhe", BUILD_FHE},
  {"--mpc", BUILD_MPC},
  {"--riscv", BUILD_RISCV},
  {"--gov", BUILD_GOV},
};

static int usage(FILE *err) {
  fputs("usage: langc [--kit] check [--json] PROG\n"
        "       langc [--kit] eval PROG NAME [ARGS...]\n"
        "       langc [--kit] ir PROG\n"
        "       langc [--kit] abi PROG\n"
        "       langc [--kit] [--model PATH --scorer PATH] build PROG {-o OUT [--runtime] | --c99 OUT | --esm OUT | --native OUT | --plonkish OUT | --air OUT | --fhe OUT | --mpc OUT | --riscv OUT | --gov OUT}\n"
        "       langc [--kit] [--db PATH] add PROG\n"
        "       langc [--db PATH] export DIR\n"
        "       langc [--db PATH] rename OLD NEW\n"
        "       langc [--kit] [--db PATH] query FORM ARG\n"
        "       langc [--kit] [--db PATH] --model PATH --scorer PATH amend PROG\n"
        "       langc fmt [--check] PROG\n"
        "       langc [--kit] [--db PATH] mcp\n"
        "       langc [--kit] [--db PATH] serve (--stdio | --port N) [--config FILE]\n"
        "--kit: the kit mode, the trusted test scope of the kit gate\n"
        "--db: the codebase database (default notary.db in the cwd)\n"
        "--model: NMOD v1 model file (build --gov and amend only)\n"
        "--scorer: SCORER v1 scorer file (build --gov and amend only)\n", err);
  return 2;
}

static int find_command(const char *word, Command *out) {
  for (size_t i = 0; i < sizeof COMMANDS / sizeof COMMANDS[0]; i++) {
    if (strcmp(COMMANDS[i].word, word) == 0) {
      *out = COMMANDS[i].command;
      return 1;
    }
  }
  return 0;
}

static int find_build_target(const char *flag, BuildTarget *out) {
  for (size_t i = 0; i < sizeof BUILD_TARGETS / sizeof BUILD_TARGETS[0]; i++) {
    if (strcmp(BUILD_TARGETS[i].flag, flag) == 0) {
      *out = BUILD_TARGETS[i].target;
      return 1;
    }
  }
  return 0;
}

static int parse_build_options(int argc, char **argv, Options *opt, Diag *diag) {
  for (int i = 3; i < argc; i++) {
    BuildTarget target;
    if (find_build_target(argv[i], &target)) {
      if (opt->target != BUILD_NONE) {
        return diag_fail(diag, "USAGE", NULL, "build takes one target");
      }
      BuildTarget next_target;
      if (i + 1 >= argc || find_build_target(argv[i + 1], &next_target) || strcmp(argv[i + 1], "--runtime") == 0) {
        return diag_fail(diag, "USAGE", NULL, "build flag '%s' needs an output path", argv[i]);
      }
      opt->target = target;
      opt->out_path = argv[++i];
      continue;
    }
    if (strcmp(argv[i], "--runtime") == 0) {
      opt->runtime = 1;
      continue;
    }
    return diag_fail(diag, "USAGE", NULL, "unknown build argument '%s'", argv[i]);
  }
  if (opt->target == BUILD_NONE) {
    return diag_fail(diag, "USAGE", NULL, "build takes one of -o OUT, --c99 OUT, --esm OUT, --native OUT, --plonkish OUT, --air OUT, --fhe OUT, --mpc OUT, --riscv OUT and --gov OUT");
  }
  if (opt->runtime && opt->target != BUILD_WASM) {
    return diag_fail(diag, "USAGE", NULL, "--runtime is valid only with -o OUT");
  }
  return 1;
}

static int is_serve_flag(const char *arg) {
  return strcmp(arg, "--stdio") == 0 ||
         strcmp(arg, "--port") == 0 ||
         strcmp(arg, "--config") == 0;
}

static int parse_serve_port(const char *s, long *out) {
  size_t len = strlen(s);
  long val = 0;
  size_t i;
  if (len < 1u || len > 5u) return 0;
  for (i = 0u; i < len; i++) {
    if (s[i] < '0' || s[i] > '9') return 0;
    val = val * 10L + (long)(s[i] - '0');
  }
  if (val > 65535L) return 0;
  *out = val;
  return 1;
}

static int parse_serve_options(int argc, char **argv, Options *opt, Diag *diag) {
  for (int i = 2; i < argc; i++) {
    if (strcmp(argv[i], "--stdio") == 0) {
      if (opt->serve_stdio) return diag_fail(diag, "USAGE", NULL, "duplicate --stdio");
      opt->serve_stdio = 1;
      continue;
    }
    if (strcmp(argv[i], "--port") == 0) {
      long port = -1;
      if (opt->serve_port >= 0) return diag_fail(diag, "USAGE", NULL, "duplicate --port");
      if (i + 1 >= argc || is_serve_flag(argv[i + 1])) {
        return diag_fail(diag, "USAGE", NULL, "serve --port needs a port number");
      }
      if (!parse_serve_port(argv[++i], &port)) {
        return diag_fail(diag, "USAGE", NULL, "serve --port must be 0..65535");
      }
      opt->serve_port = port;
      continue;
    }
    if (strcmp(argv[i], "--config") == 0) {
      if (opt->serve_config != NULL) return diag_fail(diag, "USAGE", NULL, "duplicate --config");
      if (i + 1 >= argc || is_serve_flag(argv[i + 1])) {
        return diag_fail(diag, "USAGE", NULL, "serve --config needs a path");
      }
      opt->serve_config = argv[++i];
      continue;
    }
    return diag_fail(diag, "USAGE", NULL, "unknown serve argument '%s'", argv[i]);
  }
  if (opt->serve_stdio && opt->serve_port >= 0) {
    return diag_fail(diag, "USAGE", NULL, "serve takes either --stdio or --port, not both");
  }
  if (!opt->serve_stdio && opt->serve_port < 0) {
    return diag_fail(diag, "USAGE", NULL, "serve requires --stdio or --port N");
  }
  return 1;
}

static int is_global_flag(const char *arg) {
  return strcmp(arg, "--kit") == 0 ||
         strcmp(arg, "--db") == 0 ||
         strcmp(arg, "--model") == 0 ||
         strcmp(arg, "--scorer") == 0;
}

static int parse_options(int argc, char **argv, Options *opt, Diag *diag) {
  int pos = 1;
  int has_kit = 0;
  int has_db = 0;
  int ok = 0;
  int wants_gov;

  memset(opt, 0, sizeof *opt);
  opt->mode = CHECK_GUEST;
  opt->db_path = "notary.db";
  opt->serve_port = -1;

  while (pos < argc && is_global_flag(argv[pos])) {
    if (strcmp(argv[pos], "--kit") == 0) {
      if (has_kit) return diag_fail(diag, "USAGE", NULL, "duplicate --kit");
      has_kit = 1;
      opt->mode = CHECK_KIT;
      pos++;
      continue;
    }
    if (strcmp(argv[pos], "--db") == 0) {
      if (has_db) return diag_fail(diag, "USAGE", NULL, "duplicate --db");
      if (pos + 1 >= argc || is_global_flag(argv[pos + 1])) {
        return diag_fail(diag, "USAGE", NULL, "--db needs a path");
      }
      has_db = 1;
      opt->db_path = argv[pos + 1];
      pos += 2;
      continue;
    }
    if (strcmp(argv[pos], "--model") == 0) {
      if (opt->model_path != NULL) return diag_fail(diag, "USAGE", NULL, "duplicate --model");
      if (pos + 1 >= argc || is_global_flag(argv[pos + 1])) {
        return diag_fail(diag, "USAGE", NULL, "--model needs a path");
      }
      opt->model_path = argv[pos + 1];
      pos += 2;
      continue;
    }
    if (strcmp(argv[pos], "--scorer") == 0) {
      if (opt->scorer_path != NULL) return diag_fail(diag, "USAGE", NULL, "duplicate --scorer");
      if (pos + 1 >= argc || is_global_flag(argv[pos + 1])) {
        return diag_fail(diag, "USAGE", NULL, "--scorer needs a path");
      }
      opt->scorer_path = argv[pos + 1];
      pos += 2;
      continue;
    }
  }

  argc -= pos - 1;
  argv += pos - 1;
  if (argc < 2 || !find_command(argv[1], &opt->command)) {
    return diag_fail(diag, "USAGE", NULL, "expected a command and a program path");
  }
  if (opt->command != CMD_MCP && argc < 3) {
    return diag_fail(diag, "USAGE", NULL, "expected a command and a program path");
  }
  for (int i = 2; i < argc; i++) {
    if (opt->command != CMD_CHECK && strcmp(argv[i], "--json") == 0) {
      return diag_fail(diag, "USAGE", NULL, "--json is valid only with check");
    }
    if (opt->command != CMD_FMT && strcmp(argv[i], "--check") == 0) {
      return diag_fail(diag, "USAGE", NULL, "--check is valid only with fmt");
    }
  }
  opt->prog_path = argc >= 3 ? argv[2] : NULL;
  switch (opt->command) {
    case CMD_CHECK:
      if (strcmp(argv[2], "--json") == 0) {
        for (int i = 3; i < argc; i++) {
          if (strcmp(argv[i], "--json") == 0) {
            return diag_fail(diag, "USAGE", NULL, "duplicate --json");
          }
        }
        if (argc < 4) return diag_fail(diag, "USAGE", NULL, "check --json needs a program path");
        if (argc > 4) return diag_fail(diag, "USAGE", NULL, "too many arguments");
        opt->json = 1;
        opt->prog_path = argv[3];
        ok = 1;
      } else {
        ok = argc == 3 ? 1 : diag_fail(diag, "USAGE", NULL, "too many arguments");
      }
      break;
    case CMD_FMT:
      if (strcmp(argv[2], "--check") == 0) {
        for (int i = 3; i < argc; i++) {
          if (strcmp(argv[i], "--check") == 0) {
            return diag_fail(diag, "USAGE", NULL, "duplicate --check");
          }
        }
        if (argc < 4) return diag_fail(diag, "USAGE", NULL, "fmt --check needs a program path");
        if (argc > 4) return diag_fail(diag, "USAGE", NULL, "too many arguments");
        opt->fmt_check = 1;
        opt->prog_path = argv[3];
        ok = 1;
      } else {
        ok = argc == 3 ? 1 : diag_fail(diag, "USAGE", NULL, "too many arguments");
      }
      break;
    case CMD_IR:
    case CMD_ABI:
    case CMD_ADD:
    case CMD_EXPORT:
    case CMD_AMEND:
      /* abi has one form: the name of each entry, one for each line. */
      ok = argc == 3 ? 1 : diag_fail(diag, "USAGE", NULL, "too many arguments");
      break;
    case CMD_EVAL:
      if (argc < 4) return diag_fail(diag, "USAGE", NULL, "eval needs a definition name");
      opt->entry = argv[3];
      opt->args = argv + 4;
      opt->arg_count = argc - 4;
      ok = 1;
      break;
    case CMD_BUILD:
      ok = parse_build_options(argc, argv, opt, diag);
      break;
    case CMD_RENAME:
    case CMD_QUERY:
      /* rename OLD NEW and query FORM ARG: OLD or FORM is prog_path, NEW or
         ARG is entry. A FORM that query does not know is a usage fault. */
      opt->entry = argc == 4 ? argv[3] : NULL;
      if (argc != 4) return diag_fail(diag, "USAGE", NULL, "%s", opt->command == CMD_QUERY ? "query needs FORM and ARG" : "rename needs OLD and NEW");
      ok = opt->command != CMD_QUERY || query_form_known(opt->prog_path) ? 1 : diag_fail(diag, "USAGE", NULL, "unknown query form '%s'", opt->prog_path);
      break;
    case CMD_MCP:
      ok = argc == 2 ? 1 : diag_fail(diag, "USAGE", NULL, "mcp takes no arguments");
      break;
    case CMD_SERVE:
      ok = parse_serve_options(argc, argv, opt, diag);
      break;
  }
  if (!ok) return 0;
  wants_gov = (opt->command == CMD_BUILD && opt->target == BUILD_GOV) || opt->command == CMD_AMEND;
  if (wants_gov) {
    if (opt->model_path == NULL || opt->scorer_path == NULL) {
      return diag_fail(diag, "USAGE", NULL, "%s needs --model PATH and --scorer PATH",
                       opt->command == CMD_AMEND ? "amend" : "build --gov");
    }
  } else if (opt->model_path != NULL || opt->scorer_path != NULL) {
    return diag_fail(diag, "USAGE", NULL, "--model and --scorer are valid only with build --gov and amend");
  }
  return 1;
}

static int read_source(Arena *arena, const char *path, char **out, size_t *len, Diag *diag) {
  FILE *file = fopen(path, "rb");
  if (file == NULL) return diag_fail(diag, "IO", NULL, "cannot open %s", path);
  char *buf = arena_alloc(arena, SOURCE_MAX_BYTES + 1);
  size_t count = buf == NULL ? 0 : fread(buf, 1, SOURCE_MAX_BYTES + 1, file);
  int read_error = ferror(file);
  fclose(file);
  if (buf == NULL) return diag_fail(diag, "OOM", NULL, "no memory for %s", path);
  if (read_error) return diag_fail(diag, "IO", NULL, "cannot read %s", path);
  if (count > SOURCE_MAX_BYTES) return diag_fail(diag, "IO_SIZE", NULL, "%s is larger than %zu bytes", path, SOURCE_MAX_BYTES);
  *out = buf;
  *len = count;
  return 1;
}

/* Lowers the entries, then runs the ir, abi or build command. */
static int build_riscv(const IrProgram *prog, const char *path, Diag *diag) {
  static const char suffix[] = ".notary-riscv.XXXXXX";
  const char *slash = strrchr(path, '/');
  size_t dir_len = slash == NULL ? 0u : (size_t)(slash - path) + 1u;
  char *temp = malloc(dir_len + sizeof suffix);
  FILE *out;
  int fd;
  int ok;

  if (temp == NULL) return diag_fail(diag, "OOM", NULL, "out of memory") + 1;
  memcpy(temp, path, dir_len);
  memcpy(temp + dir_len, suffix, sizeof suffix);
  fd = mkstemp(temp);
  if (fd < 0) {
    free(temp);
    return diag_fail(diag, "IO", NULL, "cannot write '%s'", path) + 1;
  }
  out = fdopen(fd, "wb");
  if (out == NULL) {
    close(fd);
    ok = diag_fail(diag, "IO", NULL, "cannot write '%s'", path);
  } else {
    ok = riscv_write(prog, out, stderr);
    if (fclose(out) != 0 && ok) {
      ok = diag_fail(diag, "IO", NULL, "cannot close '%s'", path);
    }
  }
  if (ok && rename(temp, path) != 0) {
    ok = diag_fail(diag, "IO", NULL, "cannot replace '%s'", path);
  }
  if (!ok) unlink(temp);
  free(temp);
  return ok ? 0 : 1;
}

static int build_gov(Machine *machine, const Options *opt, Diag *diag) {
  static const char suffix[] = ".notary-gov.XXXXXX";
  GovConfig cfg;
  GovEmitPlan plan;
  const char *slash;
  size_t dir_len;
  char *temp;
  FILE *out;
  int fd;
  int rc;

  cfg.model_path = opt->model_path;
  cfg.scorer_path = opt->scorer_path;
  cfg.mode = opt->mode;
  rc = gov_plan_emit(machine, &cfg, &plan, diag);
  if (rc != 0) return rc;

  slash = strrchr(opt->out_path, '/');
  dir_len = slash == NULL ? 0u : (size_t)(slash - opt->out_path) + 1u;
  temp = malloc(dir_len + sizeof suffix);
  if (temp == NULL) {
    gov_emit_plan_free(&plan);
    return diag_fail(diag, "OOM", NULL, "out of memory") + 1;
  }
  memcpy(temp, opt->out_path, dir_len);
  memcpy(temp + dir_len, suffix, sizeof suffix);
  fd = mkstemp(temp);
  if (fd < 0) {
    free(temp);
    gov_emit_plan_free(&plan);
    return diag_fail(diag, "IO", NULL, "cannot write '%s'", opt->out_path) + 2;
  }
  out = fdopen(fd, "wb");
  if (out == NULL) {
    close(fd);
    rc = diag_fail(diag, "IO", NULL, "cannot write '%s'", opt->out_path) + 2;
  } else {
    rc = gov_write_emit(&plan, out, diag);
    if (fclose(out) != 0 && rc == 0) {
      rc = diag_fail(diag, "IO", NULL, "cannot close '%s'", opt->out_path) + 2;
    }
  }
  if (rc == 0 && rename(temp, opt->out_path) != 0) {
    rc = diag_fail(diag, "IO", NULL, "cannot replace '%s'", opt->out_path) + 2;
  }
  if (rc != 0) unlink(temp);
  free(temp);
  gov_emit_plan_free(&plan);
  return rc;
}

static int run_target(const Options *opt, Machine *machine, Diag *diag) {
  IrProgram prog;
  FILE *out;
  size_t i;
  int ok = 1;
  if (opt->command == CMD_BUILD && (opt->target == BUILD_PLONKISH || opt->target == BUILD_AIR)) {
    CirProgram cprog;
    CirMode mode = opt->target == BUILD_PLONKISH ? CIR_MODE_PLONKISH : CIR_MODE_AIR;
    if (!circuit_lower_program(machine, mode, &cprog)) return 1;
    out = fopen(opt->out_path, "wb");
    if (out == NULL) return diag_fail(diag, "IO", NULL, "cannot write '%s'", opt->out_path) + 1;
    ok = opt->target == BUILD_PLONKISH ? plonkish_write(&cprog, out, diag) : air_write(&cprog, out, diag);
    ok = fclose(out) == 0 && ok;
    /* A writer or close failure leaves a partial document. Do not keep it. */
    if (!ok) remove(opt->out_path);
    return ok ? 0 : 1;
  }
  if (opt->command == CMD_BUILD && opt->target == BUILD_FHE) {
    FheProgram fprog;
    if (!fhe_lower_program(machine, &fprog)) return 1;
    out = fopen(opt->out_path, "wb");
    if (out == NULL) return diag_fail(diag, "IO", NULL, "cannot write '%s'", opt->out_path) + 1;
    ok = fhe_write(&fprog, out, diag);
    ok = fclose(out) == 0 && ok;
    /* A writer or close failure leaves a partial document. Do not keep it. */
    if (!ok) remove(opt->out_path);
    return ok ? 0 : 1;
  }
  if (opt->command == CMD_BUILD && opt->target == BUILD_MPC) {
    MpcProgram mprog;
    if (!mpc_lower_program(machine, &mprog)) return 1;
    out = fopen(opt->out_path, "wb");
    if (out == NULL) return diag_fail(diag, "IO", NULL, "cannot write '%s'", opt->out_path) + 1;
    ok = mpc_write(&mprog, out, diag);
    ok = fclose(out) == 0 && ok;
    /* A writer or close failure leaves a partial document. Do not keep it. */
    if (!ok) remove(opt->out_path);
    return ok ? 0 : 1;
  }
  if (opt->command == CMD_BUILD && opt->target == BUILD_GOV) {
    return build_gov(machine, opt, diag);
  }
  if (!lower_program(machine, &prog)) return 1;
  switch (opt->command) {
    case CMD_IR:
      ir_print(&prog, stdout);
      return 0;
    case CMD_ABI:
      for (i = 0; i < prog.func_count && ok; i++) ok = target_abi_line(&prog.funcs[i], stdout, stderr);
      return ok ? 0 : 1;
    case CMD_RENAME:
    case CMD_QUERY:
    case CMD_CHECK:
    case CMD_EVAL:
    case CMD_BUILD:
    case CMD_ADD:
    case CMD_EXPORT:
    case CMD_AMEND:
    case CMD_FMT:
    case CMD_MCP:
    case CMD_SERVE:
      break;
  }
  switch (opt->target) {
    case BUILD_WASM:
      out = fopen(opt->out_path, "wb");
      if (out == NULL) return diag_fail(diag, "IO", NULL, "cannot write '%s'", opt->out_path) + 1;
      ok = target_write(&prog, opt->runtime ? TARGET_PART_RUNTIME : TARGET_PART_MAIN, out, stderr);
      return fclose(out) == 0 && ok ? 0 : 1;
    case BUILD_C99:
      out = fopen(opt->out_path, "wb");
      if (out == NULL) return diag_fail(diag, "IO", NULL, "cannot write '%s'", opt->out_path) + 1;
      ok = c99_write(&prog, out, stderr);
      return fclose(out) == 0 && ok ? 0 : 1;
    case BUILD_ESM:
      out = fopen(opt->out_path, "wb");
      if (out == NULL) return diag_fail(diag, "IO", NULL, "cannot write '%s'", opt->out_path) + 1;
      ok = esm_write(&prog, out, stderr);
      return fclose(out) == 0 && ok ? 0 : 1;
    case BUILD_NATIVE:
      return native_write(&prog, opt->out_path, stderr) ? 0 : 1;
    case BUILD_RISCV:
      return build_riscv(&prog, opt->out_path, diag);
    case BUILD_PLONKISH:
    case BUILD_AIR:
    case BUILD_FHE:
    case BUILD_MPC:
    case BUILD_GOV:
    case BUILD_NONE:
      return 1;
  }
  return 1;
}

/* notary-lang S3 U3 (Q-S3-6 (a)): the re-check context of add. */
typedef struct {
  Arena *arena;
  const char *path;
  const char *text;
  size_t len;
  CheckMode mode;
  Machine m2;
  Diag *diag;
} AddCtx;

/* The re-check hook of store_add: the file text, a newline, then the export
   print of KEEP, checked again into CTX->m2. A failure prints one fault line
   and keeps the diag for stderr. */
static Machine *add_recheck(void *ctx, sqlite3 *db, const Machine *m, const unsigned char *keep, uint32_t keep_count, FILE *out) {
  AddCtx *c = ctx;
  char *printed = NULL;
  size_t printed_len = 0;
  char constraint[96];
  DeclList decls;
  int rc = export_text(db, m, c->arena, keep, keep_count, &printed, &printed_len, out);
  if (rc == 1) return NULL;
  char *joined = rc == 0 ? arena_alloc(c->arena, c->len + printed_len + 2u) : NULL;
  if (joined == NULL) {
    free(printed);
    store_fault_line(out, "add", NULL, "", "re-check: no memory");
    return NULL;
  }
  size_t joined_len = c->len + 1u + printed_len;
  memcpy(joined, c->text, c->len);
  joined[c->len] = '\n';
  if (printed_len != 0) memcpy(joined + c->len + 1u, printed, printed_len);
  joined[joined_len] = '\0';
  free(printed);
  if (front_load(c->arena, c->path, joined, joined_len, &decls, c->diag) && check_program(c->arena, &decls, &c->m2, c->diag, c->mode)) return &c->m2;
  snprintf(constraint, sizeof constraint, "re-check: %s", c->diag->code == NULL ? "?" : c->diag->code);
  store_fault_line(out, "add", NULL, c->diag->def, constraint);
  return NULL;
}

/* notary-lang S3 U3: stores the checked program in the database at
   OPT->db_path. db_open closes the handle itself on a failure. */
static int add_command(const Options *opt, Arena *arena, const char *text, size_t len, Machine *machine, Diag *diag) {
  sqlite3 *db = NULL;
  AddCtx ctx;
  DbStatus status = db_open(&db, opt->db_path, DB_OPEN_WRITE);
  if (status != DB_OK) return diag_fail(diag, "DB", NULL, "%s: %s", opt->db_path, db_status_text(status)) + 2;
  memset(&ctx, 0, sizeof ctx);
  ctx.arena = arena;
  ctx.path = opt->prog_path;
  ctx.text = text;
  ctx.len = len;
  ctx.mode = opt->mode;
  ctx.diag = diag;
  int rc = store_add(db, machine, add_recheck, &ctx, stdout);
  db_close(db);
  return rc;
}

/* notary-lang S9 U3: runs GA + GovProof (steps 1-3 without DB), then commits
   or atomically rolls back the winning amendment via store_add (step 4). */
static int amend_command(const Options *opt, Arena *arena, Machine *machine, Diag *diag) {
  GovConfig cfg;
  GovAmendOut aout;
  char *win_src;
  DeclList win_decls;
  Machine win_machine;
  Diag win_diag;
  Diag recheck_diag;
  sqlite3 *db = NULL;
  AddCtx ctx;
  DbStatus status;
  int rc;

  cfg.model_path = opt->model_path;
  cfg.scorer_path = opt->scorer_path;
  cfg.mode = opt->mode;
  rc = gov_amend_run(machine, &cfg, &aout, diag);
  if (rc != 0) {
    if (aout.refused) {
      store_fault_line(stdout, "amend", NULL, aout.target_name, aout.cause);
    }
    return rc;
  }

  win_src = arena_alloc(arena, aout.winner_src_len + 1u);
  if (win_src == NULL) {
    store_fault_line(stdout, "amend", NULL, aout.target_name, "no memory");
    diag_fail(diag, "GOV_AMEND", aout.entry_name, "amend refused: out of memory");
    return 1;
  }
  if (aout.winner_src_len > 0u) memcpy(win_src, aout.winner_src, aout.winner_src_len);
  win_src[aout.winner_src_len] = '\0';

  diag_init(&win_diag);
  if (!front_load(arena, "<amend>", win_src, aout.winner_src_len, &win_decls, &win_diag) ||
      !check_program(arena, &win_decls, &win_machine, &win_diag, opt->mode)) {
    store_fault_line(stdout, "amend", NULL, aout.target_name,
                     win_diag.set && win_diag.code != NULL ? win_diag.code : "winner check failed");
    diag_fail(diag, "GOV_AMEND", aout.entry_name, "amend refused: winner check failed");
    return 1;
  }

  status = db_open(&db, opt->db_path, DB_OPEN_WRITE);
  if (status != DB_OK) return diag_fail(diag, "DB", NULL, "%s: %s", opt->db_path, db_status_text(status)) + 2;

  diag_init(&recheck_diag);
  memset(&ctx, 0, sizeof ctx);
  ctx.arena = arena;
  ctx.path = "<amend>";
  ctx.text = win_src;
  ctx.len = aout.winner_src_len;
  ctx.mode = opt->mode;
  ctx.diag = &recheck_diag;
  rc = store_add(db, &win_machine, add_recheck, &ctx, stdout);
  db_close(db);
  if (rc != 0) {
    const char *cause = recheck_diag.set && recheck_diag.code != NULL ? recheck_diag.code : "store_add refused";
    store_fault_line(stdout, "amend", NULL, aout.target_name, cause);
    diag_fail(diag, "GOV_AMEND", aout.entry_name, "amend refused: database transaction rolled back");
    return 1;
  }
  if (!gov_write_amend_line(&aout, stdout, diag)) return 2;
  return 0;
}

/* notary-lang S3 U3: prints the program definitions of the database at PATH
   to DIR/program.lang (DIR must exist). MACHINE holds the domain only. */
static int export_command(const char *path, const char *dir, const Machine *machine, Arena *arena, Diag *diag) {
  sqlite3 *db = NULL;
  DbStatus status = db_open(&db, path, DB_OPEN_WRITE);
  if (status != DB_OK) return diag_fail(diag, "DB", NULL, "%s: %s", path, db_status_text(status)) + 2;
  int rc = export_program(db, machine, arena, dir, stdout);
  db_close(db);
  if (rc == 2) diag_fail(diag, "IO", NULL, "cannot write %s/program.lang (no memory or no such dir)", dir);
  return rc;
}

/* notary-lang S3 U4 (Q-S3-12 (a)): the check context of rename. */
typedef struct {
  Arena *arena;
  const char *path;
  const Machine *m;
  CheckMode mode;
  Machine m2;
  Diag *diag;
} RenameCtx;

/* The check hook of store_rename: the export print of all program names
   (after the UPDATE), checked into CTX->m2. Gives 1 (accepted), 0 (refused:
   the diag stays for stderr) or -1 (one fault line printed on OUT). */
static int rename_check(void *ctx, sqlite3 *db, FILE *out) {
  RenameCtx *c = ctx;
  char *printed = NULL;
  size_t printed_len = 0;
  DeclList decls;
  int rc = export_text(db, c->m, c->arena, NULL, 0, &printed, &printed_len, out);
  char *text = rc == 0 ? arena_alloc(c->arena, printed_len + 1u) : NULL;
  if (text != NULL && printed_len != 0) memcpy(text, printed, printed_len);
  if (text != NULL) text[printed_len] = '\0';
  free(printed);
  if (rc == 1) return -1;
  if (text == NULL) {
    store_fault_line(out, "rename", NULL, "", "re-check: no memory");
    return -1;
  }
  return front_load(c->arena, c->path, text, printed_len, &decls, c->diag) && check_program(c->arena, &decls, &c->m2, c->diag, c->mode) ? 1 : 0;
}

/* notary-lang S3 U4: renames the program name OPT->prog_path to OPT->entry
   in the database at OPT->db_path. MACHINE holds the domain only. */
static int rename_command(const Options *opt, Arena *arena, const Machine *machine, Diag *diag) {
  sqlite3 *db = NULL;
  RenameCtx ctx;
  DbStatus status = db_open(&db, opt->db_path, DB_OPEN_WRITE);
  if (status != DB_OK) return diag_fail(diag, "DB", NULL, "%s: %s", opt->db_path, db_status_text(status)) + 2;
  memset(&ctx, 0, sizeof ctx);
  ctx.arena = arena;
  ctx.path = opt->db_path;
  ctx.m = machine;
  ctx.mode = opt->mode;
  ctx.diag = diag;
  int rc = store_rename(db, opt->prog_path, opt->entry, rename_check, &ctx, stdout);
  db_close(db);
  return rc;
}

/* notary-lang S3 U4, S10 U3: query OPT->prog_path (the FORM) OPT->entry
   (the ARG) on the database at OPT->db_path, opened read-only: a missing file
   is a diag and exit 2, and no file is made. */
static int query_command(const Options *opt, Arena *arena, const Machine *domain, Diag *diag) {
  sqlite3 *db = NULL;
  DbStatus status = db_open(&db, opt->db_path, DB_OPEN_READ);
  if (status != DB_OK) return diag_fail(diag, "DB", NULL, "%s: %s", opt->db_path, db_status_text(status)) + 2;
  QueryEnv env = {arena, domain, opt->mode, diag, 0u};
  int rc = query_run_env(db, &env, opt->prog_path, opt->entry, stdout);
  db_close(db);
  return rc;
}

static int run(const Options *opt, Arena *arena, Diag *diag) {
  char *text = NULL;
  size_t len = 0;
  if (opt->command == CMD_MCP) {
    McpConfig cfg;
    cfg.db_path = opt->db_path;
    cfg.mode = opt->mode;
    signal(SIGPIPE, SIG_IGN);
    return mcp_serve(&cfg, stdin, stdout);
  }
  if (opt->command == CMD_SERVE) {
    ServeConfig cfg;
    ServeEnv senv;
    serve_config_default(&cfg);
    if (opt->serve_config != NULL && !serve_config_load(arena, opt->serve_config, &cfg, diag)) {
      return 2;
    }
    memset(&senv, 0, sizeof senv);
    senv.tool.db_path = opt->db_path;
    senv.tool.mode = opt->mode;
    senv.cfg = &cfg;
    senv.deadline_ms = SERVE_DEADLINE_MS;
    signal(SIGPIPE, SIG_IGN);
    if (opt->serve_stdio) {
      return serve_stdio(&senv, stdin, stdout, diag) ? 0 : 2;
    }
    return serve_port(&senv, (uint16_t)opt->serve_port, stdout, diag) ? 0 : 2;
  }
  if (opt->command == CMD_FMT) {
    FmtBuf out;
    if (!read_source(arena, opt->prog_path, &text, &len, diag)) return 2;
    if (!fmt_source(arena, opt->prog_path, text, len, &out, diag)) return 1;
    if (opt->fmt_check) {
      if (out.len == len && (len == 0u || memcmp(out.data, text, len) == 0)) return 0;
      diag_fail(diag, "FMT_DIFF", NULL, "%s is not in the canonical form", opt->prog_path);
      return 1;
    }
    if ((out.len > 0u && fwrite(out.data, 1u, out.len, stdout) != out.len) || fflush(stdout) != 0) {
      return diag_fail(diag, "IO", NULL, "cannot write formatted output") + 2;
    }
    return 0;
  }
  if (opt->command == CMD_CHECK && opt->json) {
    FmtBuf out;
    int rc;
    if (!read_source(arena, opt->prog_path, &text, &len, diag)) {
      CheckCounts zero = {0u, 0u, 0u};
      fmt_buf_init(&out, arena);
      check_json_line(&out, 0, &zero, diag);
      if (!out.failed && ((out.len > 0u && fwrite(out.data, 1u, out.len, stdout) != out.len) || fflush(stdout) != 0)) return 2;
      return 2;
    }
    rc = check_json_run(arena, opt->mode, opt->prog_path, text, len, &out, diag);
    if (out.failed) {
      diag_fail(diag, "OOM", NULL, "out of memory");
      return 1;
    }
    if ((out.len > 0u && fwrite(out.data, 1u, out.len, stdout) != out.len) || fflush(stdout) != 0) {
      return diag_fail(diag, "IO", NULL, "cannot write check json") + 2;
    }
    return rc;
  }
  /* export, rename and query read no file: the Machine holds the domain only. */
  int no_source = opt->command == CMD_EXPORT || opt->command == CMD_RENAME || opt->command == CMD_QUERY;
  if (!no_source && !read_source(arena, opt->prog_path, &text, &len, diag)) return 2;
  DeclList decls;
  if (!front_load(arena, opt->prog_path, no_source ? "" : text, len, &decls, diag)) return 1;
  Machine machine;
  if (!check_program(arena, &decls, &machine, diag, opt->mode)) return 1;
  switch (opt->command) {
    case CMD_CHECK:
      puts("ok");
      return 0;
    case CMD_FMT:
    case CMD_MCP:
    case CMD_SERVE:
      return 0;
    case CMD_EVAL:
      return eval_command(&machine, opt->entry, opt->args, opt->arg_count, stdout, stderr);
    case CMD_ADD:
      return add_command(opt, arena, text, len, &machine, diag);
    case CMD_EXPORT:
      return export_command(opt->db_path, opt->prog_path, &machine, arena, diag);
    case CMD_RENAME:
      return rename_command(opt, arena, &machine, diag);
    case CMD_QUERY:
      return query_command(opt, arena, &machine, diag);
    case CMD_AMEND:
      return amend_command(opt, arena, &machine, diag);
    case CMD_IR:
    case CMD_ABI:
    case CMD_BUILD:
      break;
  }
  return run_target(opt, &machine, diag);
}

int main(int argc, char **argv) {
  Diag diag;
  diag_init(&diag);
  Options opt;
  if (!parse_options(argc, argv, &opt, &diag)) {
    diag_print(&diag, stderr);
    return usage(stderr);
  }
  Arena arena;
  arena_init(&arena, ARENA_LIMIT_BYTES);
  int status = run(&opt, &arena, &diag);
  arena_release(&arena);
  if (status != 0 && diag.set) diag_print(&diag, stderr);
  return status;
}

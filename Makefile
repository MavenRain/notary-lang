# Builds the notary-lang kernel on the tcc-wasm host with TinyCC. S2 ports
# the kernel of rampart-lang b935f1a (which is pontoon-lang a82331d).
# See README.md.
TCC ?= tcc
# Only the independent syntax checks use CC.
CC ?= cc
CFLAGS = -std=c99 -Wall -Werror -Isrc
CLANG_FLAGS = -std=c99 -Wall -Wextra -Wswitch-enum -Werror -fsyntax-only -Isrc
# TinyCC links ELF objects into a native executable on Darwin.
TCC_HOME ?= $(HOME)/.local
TCC_LIB ?= $(TCC_HOME)/lib/libtcc-tiny.a
TCC_INPUTS = $(TCC_LIB) $(TCC_HOME)/include/libtcc.h Makefile
TCC_FLAGS = -I"$(TCC_HOME)/include" -DTCC_LIB_DIR='"$(TCC_HOME)/lib/tcc"'
BASE = src/db/fr.c src/db/poseidon2.c src/db/tree.c src/base/field.c src/base/sha256.c src/base/merkle.c
FRONT = src/front/base.c src/front/lexer.c src/front/parser.c src/front/front.c src/front/eval.c src/front/check.c src/front/lower.c
TARGET = src/wasm.c src/c99.c src/esm.c src/native.c src/plonkish.c src/air.c src/fhe.c src/mpc.c src/riscv.c
CIRCUIT = src/front/circuit.c
FHE = src/front/fhe.c
MPC = src/front/mpc.c
GOV = src/gov/model.c src/gov/ga.c src/gov/proof.c src/front/gov.c
SRC = src/main.c $(FRONT) $(BASE) $(TARGET) $(CIRCUIT) $(FHE) $(MPC) $(GOV) src/fmt.c src/check_json.c src/jsonin.c src/mcp.c src/serve.c src/x402.c
FRONT_TOOL = test/fronttool.c $(filter-out src/front/front.c src/front/lower.c,$(FRONT)) $(BASE)
PATH_TOOL = test/pathtool.c $(filter-out src/front/front.c src/front/lower.c,$(FRONT)) $(BASE)
NOTRAP_TOOL = test/notraptool.c
UB_TOOL = test/ubtool.c
ESM_TOOL = test/esmtool.c
SAT_TOOL = test/sattool.c src/db/fr.c src/base/field.c src/front/base.c
CIR_TOOL = test/cirtool.c $(CIRCUIT) $(filter-out src/front/lower.c,$(FRONT)) $(BASE)
FHE_TOOL = test/fhetool.c
MPC_TOOL = test/mpctool.c
S7CHECK_TOOL = test/s7checktool.c $(FHE) $(MPC) $(filter-out src/front/lower.c,$(FRONT)) $(BASE)
RV_TOOL = test/rvtool.c src/base/sha256.c
RVCHECK_TOOL = test/rvchecktool.c src/riscv.c
GOVCHECK_TOOL = test/govchecktool.c $(GOV) src/plonkish.c $(CIRCUIT) $(filter-out src/front/lower.c,$(FRONT)) $(BASE)
GOV_TOOL = test/govtool.c src/base/sha256.c src/db/fr.c src/base/field.c src/front/base.c
# The codebase database of slice S3.
DB = src/db/db.c src/db/store.c src/db/export.c src/db/query.c
DB_TOOL = test/dbtool.c $(DB) $(BASE) $(filter-out src/front/lower.c,$(FRONT))
FMT_TOOL = test/fmttool.c src/fmt.c src/check_json.c $(filter-out src/front/lower.c,$(FRONT)) $(BASE)
MCP_TOOL = test/mcptool.c src/jsonin.c src/front/base.c
SKILL_TOOL = test/skilltool.c
TOK_TOOL = test/toktool.c
SERVE_TOOL = test/servetool.c src/serve.c src/x402.c src/jsonin.c $(CIRCUIT) $(DB) $(filter-out src/front/lower.c,$(FRONT)) $(BASE)
DISC_TOOL = test/disctool.c src/jsonin.c src/front/base.c
HEADERS = $(wildcard src/*.h src/front/*.h src/base/*.h src/db/*.h src/gov/*.h)
# The SQLite amalgamation probe of slice S1. PIN gives the SQLite version.
SQLITE_FLAGS = -DSQLITE_THREADSAFE=0 -DSQLITE_OMIT_LOAD_EXTENSION -DSQLITE_DQS=0 -DSQLITE_DEFAULT_MEMSTATUS=0 -DSQLITE_DISABLE_INTRINSIC

.PHONY: build check check-required check-clang clean probe-sqlite

build: build/langc build/fronttool build/pathtool build/notraptool build/ubtool build/esmtool build/dbtool build/sattool build/cirtool build/fhetool build/mpctool build/s7checktool build/rvtool build/rvchecktool build/govchecktool build/govtool build/fmttool build/mcptool build/skilltool build/toktool build/servetool build/disctool

build/domain.c: domain/domain.lang gen/embed.c
	mkdir -p build
	$(TCC) -run gen/embed.c domain/domain.lang build/domain.c

build/serve_assets.c: docs/openapi.yaml llms.txt .well-known/ai-donate.json gen/embed_assets.c
	mkdir -p build
	$(TCC) -run gen/embed_assets.c build/serve_assets.c docs/openapi.yaml llms.txt .well-known/ai-donate.json

ifeq ($(wildcard $(TCC_LIB)),)
$(TCC_LIB):
	$(error Missing $@. See README.md for the TinyCC archive build or set TCC_LIB)
endif

build/langc: $(SRC) $(DB) $(HEADERS) build/domain.c build/serve_assets.c build/probe/sqlite3.o $(TCC_INPUTS)
	$(TCC) $(CFLAGS) $(TCC_FLAGS) -Ivendor/sqlite -o build/langc $(SRC) $(DB) build/domain.c build/serve_assets.c build/probe/sqlite3.o "$(TCC_LIB)"

build/fronttool: $(FRONT_TOOL) $(HEADERS)
	mkdir -p build
	$(TCC) $(CFLAGS) -o build/fronttool $(FRONT_TOOL)

build/pathtool: $(PATH_TOOL) $(HEADERS)
	mkdir -p build
	$(TCC) $(CFLAGS) -o build/pathtool $(PATH_TOOL)

build/notraptool: $(NOTRAP_TOOL) $(HEADERS)
	mkdir -p build
	$(TCC) $(CFLAGS) -o build/notraptool $(NOTRAP_TOOL)

build/ubtool: $(UB_TOOL)
	mkdir -p build
	$(TCC) $(CFLAGS) -o build/ubtool $(UB_TOOL)

build/esmtool: $(ESM_TOOL)
	mkdir -p build
	$(TCC) $(CFLAGS) -o build/esmtool $(ESM_TOOL)

build/sattool: $(SAT_TOOL) $(HEADERS)
	mkdir -p build
	$(TCC) $(CFLAGS) -o build/sattool $(SAT_TOOL)

build/cirtool: $(CIR_TOOL) $(HEADERS) build/domain.c
	mkdir -p build
	$(TCC) $(CFLAGS) -o build/cirtool $(CIR_TOOL) build/domain.c

build/fhetool: $(FHE_TOOL)
	mkdir -p build
	$(TCC) $(CFLAGS) -o build/fhetool $(FHE_TOOL)

build/mpctool: $(MPC_TOOL)
	mkdir -p build
	$(TCC) $(CFLAGS) -o build/mpctool $(MPC_TOOL)

build/s7checktool: $(S7CHECK_TOOL) $(HEADERS) build/domain.c
	mkdir -p build
	$(TCC) $(CFLAGS) -o build/s7checktool $(S7CHECK_TOOL) build/domain.c

build/rvtool: $(RV_TOOL) $(HEADERS)
	mkdir -p build
	$(TCC) $(CFLAGS) -o build/rvtool $(RV_TOOL)

build/rvchecktool: $(RVCHECK_TOOL) $(HEADERS)
	mkdir -p build
	$(TCC) $(CFLAGS) -o build/rvchecktool $(RVCHECK_TOOL)

build/govchecktool: $(GOVCHECK_TOOL) $(HEADERS) build/domain.c
	mkdir -p build
	$(TCC) $(CFLAGS) -o build/govchecktool $(GOVCHECK_TOOL) build/domain.c

build/govtool: $(GOV_TOOL) $(HEADERS)
	mkdir -p build
	$(TCC) $(CFLAGS) -o build/govtool $(GOV_TOOL)

build/dbtool: $(DB_TOOL) $(HEADERS) build/domain.c build/probe/sqlite3.o
	mkdir -p build
	$(TCC) $(CFLAGS) -Ivendor/sqlite -o build/dbtool $(DB_TOOL) build/domain.c build/probe/sqlite3.o

build/fmttool: $(FMT_TOOL) $(HEADERS) build/domain.c
	mkdir -p build
	$(TCC) $(CFLAGS) -o build/fmttool $(FMT_TOOL) build/domain.c

build/mcptool: $(MCP_TOOL) $(HEADERS)
	mkdir -p build
	$(TCC) $(CFLAGS) -o build/mcptool $(MCP_TOOL)

build/skilltool: $(SKILL_TOOL)
	mkdir -p build
	$(TCC) $(CFLAGS) -o build/skilltool $(SKILL_TOOL)

build/toktool: $(TOK_TOOL)
	mkdir -p build
	$(TCC) $(CFLAGS) -o build/toktool $(TOK_TOOL)

build/servetool: $(SERVE_TOOL) $(HEADERS) build/domain.c build/serve_assets.c build/probe/sqlite3.o
	mkdir -p build
	$(TCC) $(CFLAGS) -Ivendor/sqlite -o build/servetool $(SERVE_TOOL) build/domain.c build/serve_assets.c build/probe/sqlite3.o

build/disctool: $(DISC_TOOL) $(HEADERS)
	mkdir -p build
	$(TCC) $(CFLAGS) -o build/disctool $(DISC_TOOL)

build/probe/sqlite3.o: vendor/sqlite/sqlite3.c vendor/sqlite/sqlite3.h
	mkdir -p build/probe
	$(TCC) $(SQLITE_FLAGS) -c -o build/probe/sqlite3.o vendor/sqlite/sqlite3.c

build/probe/sqlite-probe: probe/sqlite-probe.c build/probe/sqlite3.o
	$(TCC) $(CFLAGS) -Ivendor/sqlite -o build/probe/sqlite-probe probe/sqlite-probe.c build/probe/sqlite3.o

probe-sqlite: build/probe/sqlite-probe
	@tmp=$$(mktemp -d "$${TMPDIR:-/tmp}/notary-sqlite.XXXXXXXX") || exit; \
	trap 'rm -rf "$$tmp"' EXIT; \
	build/probe/sqlite-probe "$$tmp/notary.db"

# Expand every build recipe, including up-to-date targets, with CC forbidden.
.PHONY: check-tcc
check-tcc:
	@$(MAKE) -nB 'CC=$$(error CC is reserved for validation)' build build/probe/sqlite-probe >/dev/null

check: check-tcc

check-clang: build/domain.c build/serve_assets.c
	$(CC) $(CLANG_FLAGS) $(TCC_FLAGS) -Ivendor/sqlite $(SRC) $(DB) build/domain.c build/serve_assets.c
	$(CC) $(CLANG_FLAGS) $(FRONT_TOOL)
	$(CC) $(CLANG_FLAGS) $(PATH_TOOL)
	$(CC) $(CLANG_FLAGS) $(NOTRAP_TOOL)
	$(CC) $(CLANG_FLAGS) $(UB_TOOL)
	$(CC) $(CLANG_FLAGS) $(ESM_TOOL)
	$(CC) $(CLANG_FLAGS) $(SAT_TOOL)
	$(CC) $(CLANG_FLAGS) $(CIR_TOOL) build/domain.c
	$(CC) $(CLANG_FLAGS) $(FHE_TOOL)
	$(CC) $(CLANG_FLAGS) $(MPC_TOOL)
	$(CC) $(CLANG_FLAGS) $(S7CHECK_TOOL) build/domain.c
	$(CC) $(CLANG_FLAGS) $(RV_TOOL)
	$(CC) $(CLANG_FLAGS) $(RVCHECK_TOOL)
	$(CC) $(CLANG_FLAGS) $(GOVCHECK_TOOL) build/domain.c
	$(CC) $(CLANG_FLAGS) $(GOV_TOOL)
	$(CC) $(CLANG_FLAGS) -Ivendor/sqlite $(DB_TOOL) build/domain.c
	$(CC) $(CLANG_FLAGS) -Ivendor/sqlite probe/sqlite-probe.c
	$(CC) $(CLANG_FLAGS) $(FMT_TOOL) build/domain.c
	$(CC) $(CLANG_FLAGS) $(MCP_TOOL)
	$(CC) $(CLANG_FLAGS) $(SKILL_TOOL)
	$(CC) $(CLANG_FLAGS) $(TOK_TOOL)
	$(CC) $(CLANG_FLAGS) -Ivendor/sqlite $(SERVE_TOOL) build/domain.c build/serve_assets.c
	$(CC) $(CLANG_FLAGS) $(DISC_TOOL)

check: build/langc build/fronttool build/pathtool build/notraptool build/ubtool build/esmtool build/dbtool build/sattool build/cirtool build/fhetool build/mpctool build/s7checktool build/rvtool build/rvchecktool build/govchecktool build/govtool build/fmttool build/mcptool build/skilltool build/toktool build/servetool build/disctool build/probe/sqlite-probe check-clang
	sh test/gate.sh
	sh test/review.sh
	build/fronttool
	build/pathtool
	@-$(if $(shell /usr/bin/which ../warrant-gate/build/warrant-advisory),\
		../warrant-gate/build/warrant-advisory notary,\
		echo 'WARNING Warrant notary advisory UNAVAILABLE (build ../warrant-gate first).')

check-required: check
	@../errand-lang/build/langc run ../warrant-gate/required.lang enforce notary

clean:
	rm -rf build

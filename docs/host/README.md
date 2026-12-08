# TinyCC Wasm host kit

This kit compiles a small typed language to a WebAssembly 1.0 module
that uses multi-value results, to a C99 source file, to a native
executable, to an ES module (S5) or to a static RV64IM ELF64 image for
SP1 `v6.3.1` (S8).
One C99 program, `build/langc`, holds the parser, the checker, the
evaluator, the lowering to a first-order IR, the 5 run target writers,
the circuit, FHE and MPC printers, and the Governance bundle target and
R4 `amend` driver (S9). It also holds the canonical formatter, the JSON
diagnostic writer, the JSON reader and the stdio MCP server (S10), and
the HTTP/1.1 `serve` server with x402 v2 placeholder mode (S11).
`$(CC)` links it with libtcc; TinyCC builds the other tools.

## Files

These files make the language, its 5 run targets, its 2 circuit
targets, its FHE and MPC targets, and its Governance target:

- the front end: `src/front/`, `src/ir.h`, `src/target.h` and
  `src/main.c`
- the S4 base core: `src/base/` (`field.h`, `field.c`, `sha256.h`,
  `sha256.c`, `merkle.h`, `merkle.c`); the `BASE` group of the `Makefile`
  also links `src/db/fr.c`, `src/db/poseidon2.c` and `src/db/tree.c`
- the codebase database: `src/db/` (schema, Poseidon2, tree bytes,
  `add`, `export`, `rename`, `query`), its tests `test/db/` (including
  the S4 round-trip and export-order files `type-order.lang`,
  `bytes-order.lang`, `field-roundtrip.lang`, `record-roundtrip.lang` and
  `s4-full-roundtrip.lang`) and its test tool `test/dbtool.c`
- the target files: `src/wasm.c` and its opcode list `src/wasmop.h`,
  `src/c99.h` and `src/c99.c`, `src/native.h` and `src/native.c`,
  `src/esm.h` and `src/esm.c`, and `src/riscv.h` and `src/riscv.c`
- the domain and its embed tool: `domain/` and `gen/`
- the examples: `examples/` (including the 4 S4 examples `words.lang`,
  `field.lang`, `record.lang` and `zk.lang`)
- the tests: `test/parse/`, `test/check/`, `test/eval/`, `test/ir/`,
  `test/notrap/`, `test/review.sh`, `test/fronttool.c`,
  `test/pathtool.c` and `test/notraptool.c`
- the S5 target scanners and fixtures: `test/ubtool.c` and
  `test/ub/bad/`, `test/esmtool.c` and `test/esm/bad/`, and
  `test/ir/s4-op.lang`
- the S6 circuit files: the constraint IR `src/cir.h`, the lowering and
  the E-4 check `src/front/circuit.c`, the printers `src/plonkish.h`,
  `src/plonkish.c`, `src/air.h` and `src/air.c`, and the examples
  `examples/circuit-bn254.lang` and `examples/circuit-goldilocks.lang`
- the S6 circuit tools and fixtures: `test/sattool.c` with
  `test/satcheck/` and `test/aircheck/`, `test/cirtool.c`,
  `test/circuit-bad/` and `test/circuit-grid/`
- the S7 FHE files: the op graph `src/fhe.h`, the lowering and the E-5
  check `src/front/fhe.c`, the printer `src/fhe.c`, and the examples
  `examples/fhe.lang` and `examples/fhe-graph.lang`
- the S7 MPC files: the circuit `src/mpc.h`, the lowering and the E-6
  check `src/front/mpc.c`, the printer `src/mpc.c`, and the examples
  `examples/mpc.lang` and `examples/mpc-circuit.lang`
- the S7 tools and fixtures: `test/fhetool.c` with `test/fhecheck/`,
  `test/mpctool.c` with `test/mpccheck/`, `test/s7checktool.c`,
  `test/fhe-bad/`, `test/mpc-bad/`, `test/fhe-grid/`, `test/mpc-grid/`
  and `test/db/s7-roundtrip.lang`
- the S8 RISC-V tools and fixtures: `test/rvtool.c`,
  `test/rvchecktool.c` and `test/rvcheck/expect.txt`
- the S9 Governance files, tools and fixtures: `src/gov/model.h`,
  `src/gov/model.c`, `src/gov/ga.h`, `src/gov/ga.c`, `src/gov/proof.h`,
  `src/gov/proof.c`, `src/front/gov.h`, `src/front/gov.c`, the streaming
  `Sha256Ctx` API in `src/base/sha256.h` and `src/base/sha256.c`,
  `test/govtool.c`, `test/govchecktool.c`, `test/gov/` (including
  `fixture.nmod` and `fixture.scorer`), `test/govcheck/`,
  `examples/gov.lang`, `test/db/s9-roundtrip.lang` and
  `test/ir/gov-val.lang`
- the S10 agent surface files, tools and fixtures: `src/fmt.h`,
  `src/fmt.c`, `src/check_json.h`, `src/check_json.c`, `src/jsonin.h`,
  `src/jsonin.c`, `src/mcp.h`, `src/mcp.c`, `test/fmttool.c`,
  `test/mcptool.c`, `test/skilltool.c`, `test/toktool.c`,
  `examples/skill/g1.lang` to `g5.lang`, `test/tokens/` (4 tasks, each
  as `.lang`, `.py` and `.rs`), `SKILL.md`, `AGENTS.md`,
  `docs/CHECK-JSON.md` and `docs/TOKENS.md`
- the S11 server, discovery and funding files, tools and fixtures:
  `src/serve.h`, `src/serve.c`, `src/x402.h`, `src/x402.c`,
  `gen/embed_assets.c` (`build/serve_assets.c`),
  `docs/serve.example.json`, `server.json`, `docs/openapi.yaml`,
  `llms.txt`, `funding.json`, `.well-known/ai-donate.json`,
  `test/servetool.c`, `test/disctool.c` and `test/disc-bad/` (17
  negative fixtures)
- the differential files: `test/grid.awk`, `test/run-wasm.mjs` and
  `test/run-esm.mjs`. They run in the gate (see "Gate").
- the build and gate files: `Makefile`, `test/gate.sh` and `PIN`
- the host docs: `docs/host/README.md`, `docs/host/CAPABILITY.md` and
  `formers/tcc-wasm.md`

## Build

From the root of this repository:

```sh
make build
make check
make check-clang
```

`build` runs `tcc -run gen/embed.c` to copy `domain/domain.lang` into
`build/domain.c` and `tcc -run gen/embed_assets.c` to embed
`docs/openapi.yaml`, `llms.txt` and `.well-known/ai-donate.json` into
`build/serve_assets.c`. Then it builds `build/probe/sqlite3-cc.o` with
`$(CC)` and links `build/langc` with `$(CC)` against
`build/probe/sqlite3-cc.o` and `$(TCC_HOME)/lib/libtcc.a` (with
`-DTCC_LIB_DIR` in `TCC_FLAGS`, because `libtcc.a` is Mach-O and a
TinyCC link fails). The 21 TinyCC build tools (`fronttool`, `pathtool`,
`notraptool`, `ubtool`, `esmtool`, `dbtool`, `sattool`, `cirtool`,
`fhetool`, `mpctool`, `s7checktool`, `rvtool`, `rvchecktool`,
`govchecktool`, `govtool`, `fmttool`, `mcptool`, `skilltool`, `toktool`,
`servetool` and `disctool`, giving 22 binaries in `build` with `langc`)
and `sqlite-probe` stay on `$(TCC)`. The domain and the 3 free
discovery assets are part of the executable.
`check-clang` compiles the same sources across 23 passes with
`cc -std=c99 -Wall -Wextra -Wswitch-enum -Werror -fsyntax-only`.
`check` does both steps, then runs `test/gate.sh`.
The gate needs `cc`, `clang`, `node`, `wasm-validate`, `wasm-objdump`
and `wat2wasm` on the `PATH`.
`PIN` records the tool versions of the last GREEN gate.
The build and the gate need no network access.

## Source language

A program is a sequence of `def NAME : TYPE := TERM`. A line comment
starts with `--`. Lambdas are `fun (x : A) => t`. There is no text type.

In kit mode, names include types `Nat Flag Prod Sum Option List Path PathP I`, values
`flagYes flagNo pair first second inl inr either none some option nil cons
pure map bind fold unfold filter pack witness payload refl sym trans
transport cong`, Nat operations `natAdd natMul natSub natDiv natMod natEq natLe`,
the fit types `AddFits MulFits` with the evidence `fits` and the tests
`addFits mulFits`,
the divisor type `NonZero Nat` with `nonZero` and `nonZeroValue`, and the
Flag eliminator `flagIf b yes no`. `Type 0 : Type 1` is the universe
chain. `Sigma (x : A) B` and `(x : A) * B` are dependent pairs.
`FORMERS.md` gives the status of each former.

The compiler enforces these rules:

| Rule | Code | The compiler refuses |
|---|---|---|
| R1 | `REFUSE_DATA` | a `family` declaration in a program |
| R2 | `REFUSE_AXIOM` | an `axiom` declaration |
| R3 | `REFUSE_REC` | `def rec`, or a definition that refers to itself or to a later definition |
| R4 | `REFUSE_NAME` | a core name, a domain name, a reserved name or a repeated name as a new definition |

## CLI

```sh
build/langc check PROG
build/langc eval PROG NAME [ARGS...]
build/langc ir PROG
build/langc abi PROG
build/langc [--model PATH --scorer PATH] build PROG {-o OUT [--runtime] | --c99 OUT | --esm OUT | --native OUT | --plonkish OUT | --air OUT | --fhe OUT | --mpc OUT | --riscv OUT | --gov OUT}
build/langc [--db PATH] add PROG
build/langc [--db PATH] export DIR
build/langc [--db PATH] rename OLD NEW
build/langc [--db PATH] query FORM ARG
build/langc [--db PATH] --model PATH --scorer PATH amend PROG
build/langc fmt [--check] PROG
build/langc [--kit] check --json PROG
build/langc [--kit] [--db PATH] mcp
build/langc [--kit] [--db PATH] serve (--stdio | --port N) [--config FILE]
```

`add`, `export`, `rename`, `query` and `amend` use the codebase database
(`--db PATH`, default `notary.db` in the current directory). The README
section "Codebase verbs" gives each verb and the 8 query forms (the 5
forms of S3 and the S10 forms `callers HEX`, `type HEX` and
`find-by-signature ARG`).

The S10 agent verbs:

- `fmt [--check] PROG` prints the canonical text of `PROG` on stdout.
  The exit status is 0 for a canonical file, 1 for a refusal or for
  `FMT_DIFF` with `--check`, and 2 for `IO` or `USAGE`. `langc add`
  gives the same hashes for a file and for its formatted text.
- `check --json PROG` prints one `notary-check-v1` JSON line on stdout
  (`schema`, `ok`, `counts` and `diagnostics`, with one hint for each of
  the 84 diagnostic codes). `docs/CHECK-JSON.md` gives the schema. The
  exit status does not change.
- `mcp` is a stdio MCP server: newline-delimited JSON-RPC 2.0, protocol
  version `2025-11-25` (it also negotiates `2025-06-18`, `2025-03-26`
  and `2024-11-05`). The 7 read-only tools are `check`, `fmt`, `query`,
  `callers`, `dependents`, `type` and `find_by_signature`. The limits
  are 1 MiB for each line, 16 MiB of query output and a 64 MiB arena for
  each request. The JSON reader is strict RFC 8259 with a depth limit of
  32. The server does not create a database that is missing, and a
  broken pipe gives exit 2.

The S11 server verb:

- `serve (--stdio | --port N) [--config FILE]` runs the HTTP/1.1 server
  on stdin and stdout or on `127.0.0.1:N` (`N` = 0 gives an ephemeral
  port; sequential accept, `Connection: close`, 5 s read deadline ->
  408, no TLS, no threads, no fork, `SIGPIPE` ignored). Fail-closed
  limits: `GET` and `POST` only (405 with `Allow`), `HTTP/1.1` and
  `HTTP/1.0` only (505), request line at most 2048 bytes (414), at most
  32 headers in at most 8192 bytes (431), no `Transfer-Encoding` (400),
  one valid decimal `Content-Length` on `POST` (400), body at most
  1 MiB (413), JSON depth 32, 64 MiB arena per request, and 404 on an
  unknown path or query string. `--config FILE` is parsed with
  `src/jsonin.c` (`SERVE_CONFIG`, exit 2 on invalid input); absent
  `--config` uses the placeholder defaults of `docs/serve.example.json`.
  The 3 free `GET` routes serve the embedded assets `/openapi.yaml`
  (`application/yaml`), `/llms.txt` (`text/plain; charset=utf-8`) and
  `/.well-known/ai-donate.json` (`application/json`). The 3 paid `POST`
  routes (`/v1/check-circuit`, `/v1/query-laws`,
  `/v1/verify-record-proof`) fail closed with `402 Payment Required` and
  x402 v2 placeholder headers (`PAYMENT-REQUIRED` base64 JSON and the
  same JSON body; no facilitator call and no network call in M0, also
  when the config sets `"placeholder": false`).

`--model PATH` and `--scorer PATH` are global options. `build --gov OUT`
and `amend` require both flags; omitting either gives `USAGE` (exit 2).
Passing `--model` or `--scorer` to any other command or build target
gives `USAGE` (exit 2).

- `check` prints `ok`, or refuses the program.
- `eval` prints the normal form of `NAME`. Each argument is a decimal
  number. An entry has no trap (see "No traps").
- `ir` prints the first-order IR. It has one `func` for each entry.
- `abi` prints the name of each entry, one for each line.
- `build` writes one target per call: a Wasm module (`-o OUT`), a C99
  source file (`--c99 OUT`), a native executable (`--native OUT`), an
  ES module (`--esm OUT`), a PLONKish circuit (`--plonkish OUT`, BN254
  relations only), an AIR (`--air OUT`, Goldilocks relations only), an
  FHE op graph (`--fhe OUT`), an MPC circuit (`--mpc OUT`), a static
  RV64IM ELF64 image for SP1 `v6.3.1` (commit `6a674dddf`, `--riscv OUT`)
  or a Governance bundle (`--gov OUT`, the 10th build target).
  A circuit target writes one JSON file with the circuit and the witness
  of each `zkProve` definition, after the E-4 check (`SPEC.md` section
  7). A refusal has one of the codes `CIRCUIT_ENTRY`, `CIRCUIT_FIELD`,
  `CIRCUIT_LOWER`, `CIRCUIT_UNCONSTRAINED` and `CIRCUIT_UNSAT`. `--fhe`
  writes one JSON file with the op graph and the witness rows of each
  function to `Ct`, after the E-5 check. An `--fhe` refusal has one of
  the codes `FHE_ENTRY`, `FHE_LOWER`, `FHE_NOISE` and `FHE_CHECK`.
  `--mpc` writes one JSON file with the circuit and the witness rows of
  each function to `Sum Abort (F p)`, after the E-6 check. An `--mpc`
  refusal has one of the codes `MPC_ENTRY`, `MPC_LOWER`, `MPC_PARTIES`
  and `MPC_CHECK`. `--riscv` writes an RV64IM ELF64 image from the same
  no-trap IR and unlinks `OUT` on failure; its writer refusal codes are
  `RISCV_DEPTH`, `RISCV_LIMIT` and `REFUSE_LOWER` (plus `OOM` and `IO`).
  `--gov` requires `--model PATH` and `--scorer PATH`, writes a 3-line
  `notary-gov` v1 JSON bundle for each `govProve` entry (with the
  embedded `notary-plonkish` v1 circuit on line 2) to a temporary file
  and renames it atomically to `OUT` (unlinking the temp file on
  failure). Its refusal codes are `GOV_MODEL_SIZE`, `GOV_MODEL_FMT`,
  `GOV_LIMIT`, `GOV_MEM`, `GOV_SCORER`, `GOV_PROOF`, `USAGE` and `IO`.
  On Wasm, `--runtime` gives the same bytes.
  Passing two targets or an unknown flag gives a usage error (exit 2).
- `amend` requires `--model PATH` and `--scorer PATH` and runs one
  `govAmend` entry. Steps 1 to 3 (model load, scorer load, deterministic
  GA, `GovProof` generation and `cir_check`) complete before the
  database opens. Step 4 commits the winning genome in one atomic R4
  `store_add` and `add_recheck` transaction, or rolls back with
  `GOV_AMEND` and a JSON fault line.

The exit status is 0 for success, 1 for a refused program and 2 for a
usage or IO error. A diagnostic on stderr has the form
`langc: CODE: DEF: message`.

## Entries

An entry is a top-level program definition whose declared type is `Nat`,
`Flag`, or a first-order function from `Nat` and `Flag` arguments to a
`Nat` or `Flag` result. `build` exports each entry by its name. Each
parameter is an `i64`. An entry with a `Flag` parameter has two `i64`
results, the status and the value: status 0 and the value, or status 1
and 0 (`Refused`) when a `Flag` argument is 2 or more. Other entries have
one `i64` result. Other definitions are not exported.

`Nat` is an unsigned 64-bit integer. `natAdd a b w` and
`natMul a b w` give a `Nat`. The argument `w` is the evidence
`AddFits a b` or `MulFits a b` that the result is at most 2^64 - 1.
`fits` is the evidence of two literals that fit. `addFits a b` and
`mulFits a b` give that evidence as an `Option`: `none` on an overflow. `natSub` stops at 0. The divisor of
`natDiv` and `natMod` is a `NonZero Nat`. `Flag` is 0 or 1.

## Compilation

Compilation is partial evaluation. The compiler normalizes the body of
each entry with the parameters as free variables. Types and universes erase.
Proof contents erase. A lambda stays only as the direct function argument of
`fold`, `unfold`, `map`, `bind`, `filter`, `either` or `option`. The
lowering puts its body into a loop or a branch. The lowering refuses two
programs with a HOST-LIMIT code (see `docs/CAPABILITY.md`):

- `REFUSE_RUNTIME_CLOSURE`: a function value must exist at run time.
- `REFUSE_RUNTIME_TREE`: a fold walks a tree that exists only at run time.

## No traps

No entry can trap (R1, `docs/PLAN.md` section 2). Each op of the IR is
total, and a value is one word with no trap flag. `natAdd` and
`natMul` take the evidence that the result fits, and `addFits` and
`mulFits` give `none` on an overflow. The divisor of `natDiv` and `natMod` is a
`NonZero Nat`, so the checker refuses a literal 0 with `REFUSE_PARTIAL`.
`langc eval` and all 4 targets give the same value for each entry. S4
base types are refused with `REFUSE_LOWER` during lowering before any
target writer runs.

The Wasm writer emits no trap form:

- No `unreachable`. A `SWITCH` on a constructor tag uses its last arm as
  the `br_table` default.
- No `memory.grow`. The memory minimum is equal to the maximum: the
  pages of the largest static heap bound of an entry.
- Each `div_u` and `rem_u` has a guard on its divisor.
- Each `call` has the target function 0, the allocator, and the
  allocator has no `call`. Thus the call depth of an entry is at most 2
  frames.

`test/notraptool.c` reads each built Wasm module and refuses each of
these forms.

The S5 targets enforce the same no-trap contract:

- C99 (`src/c99.c`): unsigned `uint64_t` words with `ADD` and `MUL`
  wrapping mod 2^64, guarded `DIV` and `MOD` returning 0 on a divisor of
  0, a fixed `static uint64_t nl_heap[W]` buffer, and a Flag argument
  `>= 2` returning status 1 (`Refused`) without running the body. The
  driver between `notary-c99-driver-begin` and `notary-c99-driver-end`
  reads one `NAME ARGS` line per call and prints a number, `Refused` or
  `status N`. `test/ubtool.c` (`build/ubtool`) scans the generated C99
  code for UB forms, and the gate also compiles and runs each module
  under clang UBSan.
- Native (`src/native.c`): writes the same C99 text into
  `open_memstream` and links an executable in process with libtcc
  (`TCC_OUTPUT_EXE`), with no C file on disk; a libtcc fault reports one
  `BUILD_TCC` line.
- ES module (`src/esm.c`): unsigned 64-bit `BigInt` words with
  `BigInt.asUintN(64, ...)` for `ADD` and `MUL`, the same zero guard on
  `/` and `%`, a fixed `BigUint64Array` heap, `[status, value]` exports
  where a Flag `> 1n` gives `[1n, 0n]`, and no `throw`. `test/esmtool.c`
  (`build/esmtool`) scans each generated module for `throw` and other
  banned forms.
- RISC-V zkVM ELF (`src/riscv.c`): writes a static RV64IM ELF64 image
  for SP1 `v6.3.1` (commit `6a674dddf`) with 4 program headers (`.text`,
  `.rodata`, `.bss`, `NOTARY` `PT_NOTE`), the hint page (one 4 KiB page
  above `.bss`, in no `PT_LOAD` segment) and the 6 pinned SP1 syscalls
  (`HALT`, `WRITE` on fd 13 for the 16 public-value bytes, `COMMIT`,
  `COMMIT_DEFERRED_PROOFS`, `HINT_LEN`, `HINT_READ`), with status 0 (a
  result, with its value), 1 (`Refused`, a `Flag` word above 1; the value
  is 0) or 2 (a bad host call: a bad hint length or a bad entry index;
  the value is 0). `test/rvtool.c` (`build/rvtool`) checks the SP1 ELF
  layout and an allowlist of 30 instruction forms: the 29 forms that the
  writer emits and `bltu`, plus the `ecall` prefix check, and runs the
  guest with SHA-256 `COMMIT` and `HALT(0)` verification.
  `test/rvchecktool.c` (`build/rvchecktool`) gives 28 check rows of the
  writer.
- Governance bundle (`src/front/gov.c`, `src/gov/model.c`,
  `src/gov/ga.c`, `src/gov/proof.c`): loads an `NMOD` v1 model with
  single-copy streaming I/O and chunked SHA-256 (`<= 65,536` B buffer),
  runs pure integer C99 inference (no `float`, `double`, `libm` or
  `__int128`), scores candidates with a `SCORER` v1 2-layer integer ReLU
  MLP, runs the deterministic SHA-256 counter-DRBG genetic algorithm and
  emits one BN254 `notary-plonkish` v1 `GovProof` circuit within
  `k <= 16` (`<= 65,530` rows), checked by `cir_check`. `test/govtool.c`
  (`build/govtool`) is an independent verifier linking only `sha256.c`,
  `fr.c`, `field.c` and `front/base.c`. `test/govchecktool.c`
  (`build/govchecktool`) runs 60 default model checks and 25
  `--check-rows` checks.

The differential row runs each case across `wasm`, `c99-cc`, `c99-tcc`,
`c99-ubsan`, `native`, `esm` and `riscv` and compares every result with
`langc eval`. A trap, throw, signal or non-zero exit fails the gate.

The lowering lowers a value one time in a block. The blocks in that
block use the same result, but the two arms of a branch do not share
results.

The evaluation fuel (`EVAL_FUEL`) is a host limit, not a trap.

Decision record: `docs/PLAN.md` sections 1 and 2.

## Wasm layout

- The module has one memory of a fixed size and one mutable `i64` global,
  the heap pointer. The size is the pages of the largest heap bound of an
  entry (at least 1 page). `langc` adds the words of each heap block on the
  longest path of an entry. When an entry makes heap blocks in a loop with a
  run-time count, its heap use has no static bound: `langc ir` and `langc
  build` refuse it with `REFUSE_LOWER` (`heap use has no static bound`). A
  bound larger than 1 GiB gets the same refusal.
- Function 0 is the internal allocator `alloc (bytes : i32) -> i64`. It
  increases the heap pointer. It does not check the size, because the
  memory holds the heap bound of each entry.
- Function 1 + K is entry K. Each entry first sets the heap pointer to 0,
  so each call starts with an empty heap.
- A `Flag` argument is 0 or 1. For 2 or more, the entry gives status 1
  (`Refused`) and the value 0.
- A word is 8 bytes. A heap block holds the tag in word 0 and the word of
  field K in word 1 + K. Each op is total; a value is one word.
- A tag switch is nested blocks and `br_table`. The last arm is the
  default, so a tag out of range runs the last arm.

## Domain slot

`domain/domain.lang` holds the families and the operations of the domain.
Only this file can declare a `family` (rule R1). `domain/README.md` tells
how to replace the sample domain.

## Gate

`make check` prints these lines when it is GREEN (`test/gate.sh`, then
`test/review.sh`, `build/fronttool` and `build/pathtool`):

| Line | What the gate does |
|---|---|
| `examples: 42 checked, 0 failed` | `langc check` accepts each `examples/*.lang` file (including `words.lang`, `field.lang`, `record.lang`, `zk.lang` and `gov.lang`) |
| `parse refusals: 21 checked` | each `test/parse` file fails with the code in `test/parse/expect.txt`; one file has 1100 nested parentheses, and four S4 files test bad `0x...` hex literals |
| `check refusals: 239 checked` | each `test/check` file fails with the code in `test/check/expect.txt`; the `PATH_END` message shows both normal forms |
| `kit-only refusals: 10 checked` | each `REFUSE_KIT` row refuses a kit item in guest mode only: `langc --kit check` accepts the file |
| `time hint: 1 checked` | a `REFUSE_TIME` refusal names the op-count form (`len r`, an `OpPos`) |
| `evals: 265 checked` | `langc eval` gives each result in `test/eval/expect.txt` (including the S4 Words, Field, RFC 9162 Record, Poseidon2 Record and ZK rows, the 49 S7 FHE and MPC rows, and the S9 Governance rows) |
| `builds: 1 checked` | `langc --kit build examples/functions.lang -o OUT` writes a module that `wasm-validate` accepts |
| `ir: 42 lowered` | `langc ir` lowers each `examples/*.lang` file (with its flag from `examples/kit.txt`) and gives one `func` line for each `abi` line; `examples/functions.lang` keeps at least one entry |
| `ir refusals: 10 checked` | `langc --kit ir` refuses `test/ir/closure.lang`, `kmap.lang`, `tree.lang`, `spine.lang`, `lazy.lang`, `hop.lang`, `fhe.lang`, `mpc.lang`, `gov.lang` and `gov-val.lang`, each with its code |
| `ir lowerings: 2 lowered` | the `langc --kit ir` text of `test/ir/natops.lang` and `test/ir/block.lang` is `test/ir/natops.ir` and `test/ir/block.ir` |
| `notrap modules: 4 checked` | `langc build` writes the modules of `test/ir/natops.lang`, `test/ir/block.lang` and `examples/state-no-history.lang`, and `wasm-validate` accepts each one. `build/notraptool` (`test/notraptool.c`) accepts these three modules and the module of `examples/functions.lang`: no `unreachable`, no `memory.grow`, only the opcodes of `src/wasmop.h`, a divisor guard before each `i64.div_u` and `i64.rem_u`, and memory 0 with maximum = minimum. `build` lowers the `state` family of `examples/state-no-history.lang` as a plain family |
| `notrap bad rows: 9 checked` | `build/notraptool` refuses each module of `test/notrap/bad/` (`wat2wasm` makes it from its `.wat` file): exit 1 and the message of its line in `test/notrap/bad/expect.txt`. The 9 modules have `unreachable`, `memory.grow`, an `i64.div_u` and an `i64.rem_u` with no guard, a memory maximum above the minimum, a memory with no maximum, `i32.add` (an opcode that is not in `src/wasmop.h`), a `call` in function 0 (the allocator) and a `call` whose target is not function 0 |
| `spine evals: 10 checked` | `langc --kit eval` gives each eval of `test/ir/spine.lang` at 4 |
| `wasm: 45 modules valid` | all examples, `test/ir/natops.lang`, `test/ir/block.lang` and `test/ir/proof-trap.lang` pass validation and `build/notraptool` |
| `c99: 45 modules built` | all 45 modules emit C99 (`--c99`) and build with `cc -std=c99 -Wall -Wextra -Werror` and `tcc -std=c99 -Wall -Werror` |
| `ub modules: 45 checked` | `build/ubtool` accepts all 45 generated C99 modules |
| `ubsan: 45 modules, 0 reports` | all 45 C99 modules build and run under clang UBSan (`-fsanitize=undefined,integer -fno-sanitize=unsigned-integer-overflow -fno-sanitize-recover=all`) with zero reports |
| `native: 45 built` | all 45 modules build native executables in process via `--native` (libtcc) |
| `esm: 45 modules` | all 45 modules emit ES modules (`--esm`) |
| `esm modules: 45 checked` | `build/esmtool` accepts all 45 generated ES modules |
| `riscv: 45 modules checked` | `build/rvtool --check` accepts all 45 generated RV64IM ELF64 images (SP1 layout, 30-form allowlist and `ecall` prefix check) |
| `differential: 2001 cases x 5 targets, 0 mismatches` | `langc eval` and all 7 columns (`wasm`, `c99-cc`, `c99-tcc`, `c99-ubsan`, `native`, `esm`, `riscv`) agree on every grid case; a trap, throw, signal or non-zero exit fails |
| `ub bad rows: 21 checked` | `build/ubtool` refuses each of the 21 bad C99 fixtures in `test/ub/bad/` with its message in `test/ub/bad/expect.txt` |
| `esm bad rows: 13 checked` | `build/esmtool` refuses each of the 13 bad ES module fixtures in `test/esm/bad/` with its message in `test/esm/bad/expect.txt` |
| `sqlite: PROBE OK sqlite 3.54.1 tables 5 defs 1 foreign_keys 0` | `build/probe/sqlite-probe` makes the schema in a fresh file, writes and reads one `defs` row; the S1 baseline (`foreign_keys 0`) |
| `db rows: 23 checked` | the codebase database rows (1) to (19) with the export-alias check and (8b): the Poseidon2 KAT, the hash pin, alpha-equal and changed hashes, foreign keys, export then add, export database alias, refused add, repoint and re-check, rename, query, busy fault, `ROLLBACK`, term and type export order, S4 Words, Field, Record and ZK round-trips, the S7 FHE and MPC round-trip of `test/db/s7-roundtrip.lang`, and the S9 Governance round-trip of `test/db/s9-roundtrip.lang` (`build/dbtool`, `test/db/`) |
| `circuit lowerings: 2 lowered` | `langc build` lowers `examples/circuit-bn254.lang` (`--plonkish`) and `examples/circuit-goldilocks.lang` (`--air`) to the constraint IR, and the E-4 check passes |
| `circuit refusals: 18 checked` | the 13 refusal rows of `test/circuit-bad/expect.txt` (`CIRCUIT_ENTRY`, `CIRCUIT_LOWER`, `CIRCUIT_FIELD`, `CIRCUIT_UNCONSTRAINED`; 2 of them are the S7 rows `fhe.lang` and `mpc.lang`) and 5 CLI `USAGE` rows |
| `plonkish: 6 circuits, 6 witnesses ok` | `build/sattool` prints `ok` for each of the 6 circuits of the `--plonkish` JSON |
| `sat bad rows: 14 checked` | `build/sattool` refuses each of the 13 fixtures of `test/satcheck/` with its code in `test/satcheck/expect.txt`, and 1 `USAGE` row |
| `air: 6 circuits, 6 witnesses ok` | `build/sattool` prints `ok` for each of the 6 circuits of the `--air` JSON |
| `air bad rows: 15 checked` | `build/sattool` refuses each of the 15 fixtures of `test/aircheck/` with its code in `test/aircheck/expect.txt` |
| `circuit grid: 16 witnesses x 2 printers, 0 failures` | each of the 16 guest circuits of `test/circuit-grid/grid-bn254.lang` and of `test/circuit-grid/grid-goldilocks.lang` builds, and `build/sattool` prints `ok` |
| `circuit pub: 2 witnesses x 2 printers, 0 failures` | each of the 2 guest circuits of `test/circuit-pub/pub-bn254.lang` and of `test/circuit-pub/pub-goldilocks.lang` builds, and `build/sattool` accepts each witness. The AIR document has `k` 3 with 8 rows for 5 public scalars and `k` 6 with 64 rows for 33 public scalars |
| `circuit bytes: 4 outputs pinned, 0 mismatches` | the SHA-256 hash of each of 4 JSON outputs is the pinned hash (deterministic printers) |
| `cir unsat rows: 8 checked` | `build/cirtool` gives each of 8 negative E-4 witness rows to `cir_check`, which refuses each |
| `fhe lowerings: 1 lowered` | `langc build --fhe` lowers `examples/fhe-graph.lang` to the FHE op graph, and the E-5 check passes |
| `fhe refusals: 11 checked` | the 7 refusal rows of `test/fhe-bad/expect.txt` (`FHE_ENTRY`, `FHE_LOWER`) and 4 CLI `USAGE` rows |
| `fhe graphs: 13 graphs, 111 plain evals ok` | `build/fhetool` prints `ok` for the 13 graphs and the 111 witness rows of the `--fhe` JSON |
| `fhe bad rows: 25 checked` | `build/fhetool` gives each of the 21 fixtures of `test/fhecheck/` its line in `test/fhecheck/expect.txt` (3 `ok` rows and 18 refusals with the codes `FHE_JSON`, `FHE_NOISE` and `FHE_CHECK`), and 4 `USAGE` rows |
| `fhe grid: 38 cases, 0 mismatches` | for each case of `test/fhe-grid/cases.txt`, `langc eval` and `build/fhetool --eval` on the `--fhe` JSON of `examples/fhe-graph.lang` give the same bit |
| `mpc lowerings: 1 lowered` | `langc build --mpc` lowers `examples/mpc-circuit.lang` to the MPC circuit, and the E-6 check passes |
| `mpc refusals: 19 checked` | the 15 refusal rows of `test/mpc-bad/expect.txt` (`MPC_ENTRY`, `MPC_LOWER`, `MPC_PARTIES`) and 4 CLI `USAGE` rows |
| `mpc circuits: 32 circuits, 288 plain evals ok` | `build/mpctool` prints `ok` for the 32 circuits (16 BN254 and 16 Goldilocks) and the 288 witness rows of the `--mpc` JSON |
| `mpc bad rows: 48 checked` | `build/mpctool` gives each of the 44 fixtures of `test/mpccheck/` its line in `test/mpccheck/expect.txt` (7 `ok` rows and 37 refusals with the codes `MPC_JSON`, `MPC_PARTIES` and `MPC_CHECK`), and 4 `USAGE` rows |
| `mpc grid: 39 cases x 2 fields, 0 mismatches` | for each case of `test/mpc-grid/cases.txt` and each of the 2 fields, `langc eval` and `build/mpctool --eval` on the `--mpc` JSON of `examples/mpc-circuit.lang` give the same result |
| `s7 bytes: 2 outputs pinned, 0 mismatches` | a second build gives the same bytes, and the SHA-256 hash of each of the 2 JSON outputs is the pinned hash (deterministic printers) |
| `s7 check rows: 44 checked` | `build/s7checktool` gives each of 44 negative E-5 and E-6 rows (13 FHE and 31 MPC) to `fhe_check` or `mpc_check`, which refuses each |
| `riscv emit: 45 modules` | all 45 modules emit static RV64IM ELF64 images (`--riscv`) |
| `riscv refusals: 7 checked` | `--riscv` refuses S4 and S7 operations (`REFUSE_LOWER`), multi-target and `--runtime` flags (`USAGE`), and unlinks `OUT` on failure |
| `riscv bytes: 2 outputs pinned, 0 mismatches` | a second build gives the same bytes, and the SHA-256 hashes of `natops.elf` and `algebra.elf` match their pins (deterministic writer) |
| `riscv bad rows: 71 checked` | `build/rvtool` refuses all 63 byte-patched rows of `test/rvcheck/expect.txt`, 2 non-ELF or short-file inputs (`RV_ELF`), and 6 `USAGE` rows |
| `riscv check rows: 28 checked` | `build/rvchecktool` gives 28 check rows of the writer (`src/riscv.c`) and passes each |
| `gov model: 60 checks` | `build/govchecktool` default mode checks `NMOD` v1 loading, pure integer inference, bit-exact repeat and bad-header refusals |
| `gov emit: 3 modules` | `langc --model ... --scorer ... build PROG --gov OUT` emits 3-line `notary-gov` v1 bundles whose line 2 `notary-plonkish` v1 passes `build/sattool` |
| `gov repeat: 2 runs bit-exact` | a second Governance build run produces bit-exact output for each of 2 modules |
| `gov amend: 2 good / 5 bad refused` | `langc amend` commits 2 valid winning amendments in one atomic R4 transaction and rolls back 5 invalid amendments with `GOV_AMEND` |
| `gov refusals: 20 checked` | `--gov`, `amend`, `--model` and `--scorer` enforce missing-flag, wrong-command, entry-shape and asset refusals |
| `gov verify: 3 valid (govtool + sattool)` | `build/govtool` verifies 3 generated bundles independently and `build/sattool` cross-checks each extracted line 2 circuit |
| `gov bytes: 2 outputs pinned, 0 mismatches` | the SHA-256 digests of 2 generated `--gov` bundles match their pins (deterministic output) |
| `gov bad rows: 32 checked` | `build/govtool` refuses the negative fixtures of `test/govcheck/expect.txt` and runtime bundle mutations across all 7 `GOV_*` codes |
| `gov check rows: 25 checked` | `build/govchecktool --check-rows` verifies 25 in-process checks of E-8 peak memory, single-copy streaming load and `GovProof` bounds |
| `fmt fixed point: 43 examples / 321 tests / 0 diffs` | `build/fmttool` checks the unit printer and the fixed point of 43 examples and 321 test programs that parse; `langc fmt` checks 42 top-level examples with `langc check`, `--check`, lex and `IO` faults |
| `fmt hash invariance: 38 fixtures / 0 mismatches` | `langc add` gives the same hashes for each fixture and for its formatted text |
| `check json: 2 ok / 4 refused / 8 usage` | `langc check --json` prints one valid `notary-check-v1` line for 2 accepted programs and 4 refusals (lex, parse, type and missing-file `IO`), and 8 `--json` and `fmt --check` usage rows give exit 2 |
| `query s10: 87 checks` | the `query` forms `callers`, `type` and `find-by-signature` give the expected rows and refusals |
| `mcp: 43 requests / 21 tool calls / 22 error checks` | `build/mcptool` drives `langc mcp` over stdin and stdout (the gate also checks the 16 MiB limit of query output) |
| `skill examples: 5 checked` | `build/skilltool` checks `SKILL.md` against `examples/skill/g1.lang` to `g5.lang` byte for byte, with 8 negative checks |
| `tokens: 4 tasks x 3 langs verified (0 drift)` | `langc check` and `langc fmt --check` pass on the 4 `.lang` tasks, and `build/toktool --verify` checks the 12 files of `test/tokens/` against `docs/TOKENS.md`, with 5 negative checks and the checks of rules 1 to 7 |
| `serve http: 3 free / 3 paid-402 / 20 limit checks` | `build/servetool` drives `langc serve --stdio` on the 3 free `GET` routes, the 3 paid `POST` routes (402 in M0) and 20 fail-closed HTTP/1.1 limit checks |
| `serve x402: 48 wire checks / 26 tool handler checks` | `build/servetool` checks the x402 v2 `PAYMENT-REQUIRED` header and body, the 8-status `PAYMENT-SIGNATURE` ladder, v1 `X-PAYMENT` hints, duplicate header refusal and direct calls to all 3 paid tool handlers |
| `serve loopback: 7 socket checks` | `build/servetool` drives `langc serve --port 0` over `127.0.0.1` loopback (sequential accept, `Connection: close`, 408 read timeout, no `curl`) |
| `discovery files: 5 valid / 17 bad refused` | `build/disctool` validates `server.json`, `docs/openapi.yaml`, `llms.txt`, `funding.json` and `.well-known/ai-donate.json` offline and refuses all 17 negative fixtures in `test/disc-bad/` |
| `serve assets: 3 routes byte-identical` | `langc serve --stdio` serves `/openapi.yaml`, `/llms.txt` and `/.well-known/ai-donate.json` byte for byte equal to their source files in the repository |
| `gate: 0 failures` | the sum of all failures of `test/gate.sh` |
| `review regressions: passed` | `test/review.sh` passes |
| `domain regressions: passed` | `build/fronttool` (the domain declaration rows) passes |
| `path regressions: passed` | `build/pathtool` (the path rows) passes |

The gate also checks the usage and IO exit codes (including two targets on
one `build` call and `--bogus`), five `eval` refusals, S4 `REFUSE_LOWER`
on `test/ir/s4-op.lang` for each target, the `BUILD_TCC` fault row, and
the absence of em-dashes and en-dashes outside `design/DESIGN.md`. It
checks memory 0 of the modules of `test/ir/natops.lang` and
`examples/functions.lang` (0 heap words): 1 page, minimum = maximum.
Across all 7 execution columns, `pick 2 4 9` prints `Refused` (exit 0 in
`langc eval`), and `fits` `addOr 18446744073709551616 1` gives `1`.
An argument that is not a number stays `EVAL_ARGS` (`pick 2 x 9`). The doc
check of lang-template (`perl bin/doc-check.pl` with this repository as
the root) reports only the 2 dash lines of `design/DESIGN.md` (51 and 73),
the seed text that the gate dash check also skips.

A bare slice tag in this file or in a ported source comment, such as
`(S3)` in `src/ir.h`, names a slice of the source lineage (rampart-lang),
not a slice of `docs/PLAN.md`.

The differential grid runs across all 5 targets (`wasm`, `c99-cc`,
`c99-tcc`, `c99-ubsan`, `native`, `esm`, `riscv`). `test/grid.awk` makes
cases from each module's IR; every target column and `langc eval` must
agree on every result.

## Known limits

- A `fold` over a bare `nil` cannot infer its type (`TYPE_INFER`). Use a
  definition with a declared `List` type.
- With no expected type, `either`, `map` and `cong` take the result type
  of the function at a fresh variable. A dependent result needs a
  declared type.
- A definition with a `List`, `Prod` or other non-scalar result is not an
  entry. `ir` and `abi` skip it.
- `langc eval` stops after 20000000 steps (`EVAL_FUEL`). The Wasm, C99,
  native and ES module targets have no step limit, and `build/rvtool` has
  a host fuel limit (`RV_FUEL_MAX = 20000000`), so a large loop count can
  run on a native target and stop in `eval` or `rvtool`. The grid of
  `test/grid.awk` uses large values only for entries with no loop.
- The arena of `langc` stops at 1 GiB. Each target uses a fixed static
  heap sized to the largest heap bound of an entry (on Wasm, memory
  minimum = maximum = the pages of that bound, at least 1 page). An entry
  with no static heap bound refuses (`REFUSE_LOWER`,
  `test/ir/spine.lang`), and S4 base types refuse lowering
  (`REFUSE_LOWER`, `test/ir/s4-op.lang`) on all 5 run targets. The S7 FHE and
  MPC operations refuse in the same way (`test/ir/fhe.lang`,
  `test/ir/mpc.lang`); their targets are `--fhe` and `--mpc`.
- Source files are at most 1 MiB. `Nat` literals are at most
  18446744073709551615.
- The circuit targets (`--plonkish`, `--air`) lower the Q-S6-1 scope
  only. A Poseidon2, Merkle, SHA-256 or `Bytes` operation in a `zkProve`
  relation gives `CIRCUIT_LOWER`; these gadgets go to a later slice. The
  limits of the constraint IR are `k <= 16`, 64 columns and an
  expression depth of 200.
- The FHE and MPC targets (`--fhe`, `--mpc`) accept the entry shapes of
  `SPEC.md` section 7 only (`FHE_ENTRY`, `MPC_ENTRY`). An FHE op graph
  has at most 16 inputs, 4096 nodes and 16 outputs (an entry gives 1
  output). An MPC circuit has at most 16 shares, 64 triples, 16 bits,
  4096 gates and 4096 Bristol gates, for 2 to 8 parties. One JSON file
  holds at most 1024 graphs or circuits, with at most 64 witness rows
  for each. The evaluators are plain models: the host has no lattice
  arithmetic and no network protocol.
- The RISC-V target (`--riscv OUT`) limits are `RV_DEPTH_MAX = 200`
  (`RISCV_DEPTH`), `RV_LOCALS_MAX = 255`, `RV_INST_MAX = 1 << 22`,
  `RV_JAL_RANGE = 1 << 18` and `IR_HEAP_WORDS_MAX = 1 << 27`
  (`RISCV_LIMIT`), with the hint page (one 4 KiB page above `.bss`, in no
  `PT_LOAD` segment) and `build/rvtool` limits (`RV_FUEL_MAX = 20000000`,
  1 MiB stack, 256 MiB segment load cap). O13 limits: the sources of the
  crates `elf` 0.7.4 and `rrs-succinct` 0.2.0 are not on disk, and there
  is no end-to-end SP1 prover run.
- The Governance target (`--gov OUT` and `amend`) limits are
  `GOV_MODEL_BYTES_MAX = 3,000,000,000` (`GOV_MODEL_SIZE`),
  `GOV_MAX_TOKENS = 256`, `GOV_POP_MAX = 32`, `GOV_GENS_MAX = 64`,
  `GOV_NAME_MAX = 255` (`GOV_LIMIT`), `GA_SRC_MAX = 4096`,
  `NMOD_LAYER_DIM_CAP = 57,344`, `GA_DIN_MAX = 64`, `GA_H_MAX = 64`,
  `GOV_SCORER_MAX_BYTES = 4306`, `GOV_PROOF_FLOOR_MAX = 2^34`
  (`17,179,869,184`), `GOV_PROOF_ROWS_MAX = 65,530` (`GOV_PROOF`) and
  `GOV_PEAK_MEM_MAX = 4,000,000,000` B (`GOV_MEM`). Model load uses
  single-copy streaming I/O (`model + <= 64 KiB` live heap), and
  `nmod_infer` sizes its KV cache to `kv_seq` positions. At
  `max_tok = 256` and `pop = 32`, the largest admitted model is
  `2,998,904,832` B, and `2,998,904,833` B refuses with `GOV_MEM`.

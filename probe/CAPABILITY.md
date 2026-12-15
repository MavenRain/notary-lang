# Host capability probe: tcc-wasm

Date: 2026-11-30. Host tree: `/Users/oobi/Documents/notary-lang` at 9a95114
(tree 60e36128), read only; the S1 edit to `docs/PLAN.md` and the files of
`vendor/sqlite/` were not committed. Driver: `build/langc` (built
2026-11-29; `make -q build/langc` gave 0). Other work loaded the machine
(load average 17.0 at the start, 15.9 at the end), so each time is an
upper bound.

To run the probe again: `zsh -f notary-lang-work/s1/probe/probe.sh` (outside
the repo; the log is `probe.log` next to it, cited below as `Ln`). The
script is the bylaw-lang S1 probe with the paths changed, because the two
languages have the same kit pin. Each step runs under `probe/guard.py
--rss-mb 4096 --timeout 120`, which stops a command above 4096 MB resident
memory or above 120 s. The probe writes only below
`notary-lang-work/s1/probe`. The probe used at most 588.3 MB (the fuel
step); without that step, at most 42.1 MB.

`PIN` lines 1 and 3 to 5 give the tools: tcc 0.9.28rc 2026-09-04
mob@0fb54300, node v23.10.0, wasm-validate and wasm-objdump 1.0.39 (L8-11).
This probe does not cover SQLite: `build/langc` links no library. The
SQLite amalgamation probe of slice S1 (`docs/PLAN.md` section 9) is a
separate program: `probe/sqlite-probe.c` (`make probe-sqlite`).

## Questions

Each host must answer these questions. Each answer is one numbered section
below. An answer sets the status of a former in `formers/tcc-wasm.md`.

| Question | Section | Formers |
|---|---|---|
| Which commands check a file, print a normal form, build and run? | 1 | all |
| Does the host take several files, or must the driver join them? | 2 | all |
| Which recursion does the host accept, and how does it refuse the rest? | 3 | F6, F7 |
| Which `Nat` primitives exist? Does `Nat` have an eliminator? | 4 | F6, F7 |
| How does a result leave the host? | 5 | target |
| What do check and build cost (time and resident memory) at N = 100 and N = 1000? | 6 | all |
| Can a family take a parameter? Can a constructor of such a family appear in a term? | 7 | F4, F12, F15 |
| Can a program project a Sigma? Does the kernel accept Sigma eta? | 8 | F11 |
| How does a program use equality: transport, cong, an index type? | 9 | F12, F13 |
| How does the host report an axiom? | 10 | R2 |

## 1. Commands

| Step | Command | Result |
|---|---|---|
| Check | `build/langc check FILE` | `ok` and exit 0 (L23; each of the 10 examples, L27-63); a refusal is exit 1 and `langc: CODE: ...` |
| Print normal form | `build/langc eval FILE NAME [ARGS]` | the value, exit 0 (`square 7` gives 49, L67); a missing argument is `EVAL_ARGS`, exit 2 (L76-78) |
| Build | `build/langc build FILE -o OUT [--runtime]` | a Wasm module, exit 0 (1366 bytes for `examples/entries.lang`, L92); `--runtime` gives the same bytes (L104-109) |
| Run | `node test/run-wasm.mjs WASM NAME ARGS` | the result of the export (`square 7` gives 49, L110) |

- `build/langc ir FILE` prints the lowered functions (L80-84). `build/langc
  abi FILE` prints one entry name on each line (L86-90).
- No arguments: `USAGE`, exit 2; the usage lists only `check`, `eval`,
  `ir`, `abi` and `build` (L14-22). S3 adds `add`, `export`, `rename` and
  `query`. It has no `fmt`, `mcp` or `serve` verb.
- Not in this host (each `USAGE`, exit 2): `check --json` (L137), `--kit`
  (L146), `explain` (L155), `sim` (L164). There is no `run` verb.

## 2. Several files

No. Two files give `USAGE` `too many arguments` (L173). `import domain`
gives `PARSE_EXPECT` (L182-184). The domain names need no import (`def c :
Color := red` checks, L190). A driver must join the parts into one file.

## 3. Recursion and totality

Only `fold` and `unfold` recurse. A plain check refuses the rest with
`REFUSE_REC` (kit rule R3): `def rec` (L194-196), a use of the definition
itself (L198-200) and a use of a later definition (L202-204). `fold` over
`Nat` works (L248). The evaluator stops at 20000000 steps (`EVAL_FUEL`,
exit 1, L206-209) and at a depth of 2000 (`EVAL_DEPTH`, exit 1, L399-401).

## 4. Nat

`Nat` is a core type: u64. The primitives are `natAdd`, `natSub`,
`natMul` (`Nat -> Nat -> Nat`), `natEq` and `natLe` (`-> Flag`).

- `natSub 4 9` gives 0 (L210). The literal 2^64 - 1 evaluates (L214); 2^64
  is `LEX_NAT_RANGE` (L264-266).
- `natAdd` and `natMul` trap on u64 overflow: `eval` prints `trap` on
  stdout, `langc: EVAL_OVERFLOW: NAME: ...` on stderr, and exits 0
  (L222-225, L235-238). `def sum : Option Nat := natAdd 2 3` is
  `TYPE_MISMATCH` (L227). The edge 4294967295 * 4294967297 = 2^64 - 1 does
  not trap (L240).
- Traps are lazy: `flagIf flagYes 1 (natAdd max 1)` gives 1 (L244).
- The eliminator is `fold` (L248). `natDiv`, `natMod` and `natRec` are
  `NAME_UNKNOWN` (L252-260).
- On Wasm an overflow also traps (`addPrice` at the maximum, L114; `pick 2 4
  9`, L122).

## 5. How a result leaves the host

As printed text (`eval`, `ir`, `abi`) or as one Wasm module (`build -o`).
`wasm-validate` accepts the module (L95) and node runs it through
`test/run-wasm.mjs` (L110-122). There is no JSON output and no database
output.

## 6. Cost

The input is a chain of `def dI : Nat := natAdd dJ 1`. Each cell is the wall
time and the peak resident memory.

| Step | N = 100 | N = 1000 |
|---|---|---|
| Check | 0.028 s, 2.2 MB (L371) | 0.027 s, 5.6 MB (L389) |
| Build | 0.069 s, 2.7 MB (L375) | 0.033 s, 7.0 MB (L393) |
| Run | eval 0.094 s, 2.2 MB, 100 (L381); node 0.076 s, 41.1 MB (L385) | eval `EVAL_DEPTH` (L399-402); node 0.142 s, 42.1 MB, 1000 (L403-406) |

The chain definitions are `Nat` entries, so each is exported: the module
grows from 1366 to 28994 bytes (L408-412). A command takes at least about
0.026 s.

## 7. Parametric families

A program cannot declare a family (`REFUSE_DATA`, L268, L272). The domain
file can. The shipped domain has one index, `family Lot (size : Nat)`:
`eval lot` gives `makeLot 3 250` (L276), `makeLot 250` is `TYPE_ARITY`
(L280), `Lot 4 := makeLot 3 250` is `TYPE_MISMATCH` (L284), and `(n : Nat)
-> (l : Lot n) -> Nat` checks (L288). No shipped family takes a type
parameter (`Wrap` is `NAME_UNKNOWN`, L292). A kit copy with `family Wrap
(A : Type 0) := wrap (unwrap : A)` builds, `wrap Nat 3` checks and
evaluates, and `wrap 3` is `TYPE_ARITY` (L296-314): the constructor takes
the type first.

## 8. Sigma projection and eta

`witness` and `payload` of a `pack` check (L326); `eval` of the witness
gives 1200 (L330). `.1` and the pattern `(n, p)` are `LEX_CHAR` (L334-336,
L338-340). The kernel identifies `pack (witness s) (payload s)` with `s` by
`refl` (L342).

## 9. Equality

`Eq`, `refl`, `symm`, `trans`, `transport` and `cong` are core names.
`examples/equality.lang` checks (L35). `refl` at `Eq Flag`, `Eq Color` and
`Eq Item` checks (L350): one `Eq` serves each index type. `Path` is
`NAME_UNKNOWN` (L354).

## 10. Axiom detection

No command lists the axioms. A program cannot declare one:
`test/check/axiom.lang` is `REFUSE_AXIOM` `magic: an axiom has no proof
(rule R2)`, exit 1 (L358). A file with no axiom gives `ok` (L186).

## Consequences for M0

Status 2026-12-01 (S2, Q-S2-14): items 2 to 4 are closed. An open
no-overflow obligation of `natAdd` or `natMul` refuses with `REFUSE_TRAP`
(Q-S2-2), an erased proof has no trap flag, the step and depth limits are
host tool limits (Q-S2-3, `SPEC.md` O20), and `Path` replaces `Eq`
(Q-S2-4, `SPEC.md` O21).

Status 2026-12-02 (S3): O16 and O22 are ruled (Q-S3-1, Q-S3-2). S3 adds
the codebase database (`src/db/`) and the verbs `add`, `export`, `rename`
and `query`. Item 8 (`foreign_keys 0`) stays the S1 probe baseline:
`langc` sets `PRAGMA foreign_keys = ON` on each open. The text below stays
the S1 record.

Status 2026-12-03 (S4): O15 is ruled for S4 (Q-S4-1 to Q-S4-6). S4 adds
the base signature (Words, Field, Record, ZK) as core types in C with
check and eval (`src/base/`). `F BN254` is a core type in C, not a `Nat`
(section 4). The RFC 9162 SHA-256 golden vectors pass in
eval, and the 14 S4 mutants are killed (14 of 14). The S1 probe baseline
stays as recorded below.

Status 2026-12-04 (S5): Q-S5-1 to Q-S5-4 are ruled. S5 adds the C99
(`--c99`), native via in-process libtcc (`--native`) and ES module
(`--esm`) targets alongside Wasm (`-o`), with `build/ubtool`,
`build/esmtool`, clang UBSan and the 5-way differential grid (2001 cases
x 5 targets, 0 mismatches, extended with RISC-V in S8). In S5, `$(CC)`
linked `build/langc` with a separate SQLite object and Mach-O `libtcc.a`.
TinyCC now links the host with the probe's `build/probe/sqlite3.o`
and ELF `libtcc-tiny.a` (see `PIN`). 27 of 27 non-equivalent S5 mutants are
killed (1 equivalent, `M1`). The S1 probe baseline stays as recorded
below.

Status 2026-12-05 (S6): Q-S6-0 to Q-S6-4 are ruled. S6 adds the PLONKish
(`--plonkish`, BN254) and AIR (`--air`, Goldilocks) circuit printers of
one constraint IR, the in-process E-4 check and the tools
`build/sattool` and `build/cirtool`; the 9 tools stay on `$(TCC)`. 14 of
14 non-equivalent S6 mutants are killed (3 equivalent, `M07`, `M07b`,
`M07c`). The S1 probe baseline stays as recorded below.

Status 2026-12-06 (S7): Q-S7-1 to Q-S7-4 are ruled. S7 adds the FHE op
graph (`--fhe`, `tfhe-128-bin-v1`) and MPC circuit (`--mpc`, SPDZ over
BN254 or Goldilocks) printers, the in-process E-5 and E-6 checks and the
tools `build/fhetool`, `build/mpctool` and `build/s7checktool`; the 12
tools stay on `$(TCC)`. 19 of 19 S7 mutants are killed. The S1 probe
baseline stays as recorded below.

Status 2026-12-07 (S8): Q-S1-13 and `SPEC.md` O13 are closed. S8 adds
the RISC-V zkVM ELF target (`--riscv OUT`, a static RV64IM ELF64 image
for SP1 `v6.3.1`, commit `6a674dddf`), the E-7 check (`build/rvtool`)
and the 28 writer check rows (`build/rvchecktool`), extending the
differential grid to 5 targets (2001 cases x 5 targets, 0 mismatches);
the 14 tools stay on `$(TCC)`. Each of the 24 mutants of the S8 kill
suite turns a row red (24 of 24 killed, 0 survived). The S1 probe
baseline stays as recorded below.

Status 2026-12-07 (S9): Q-S9-1 to Q-S9-4 and `SPEC.md` O11, O12, O15
(Governance) and O19 are closed. S9 adds the Governance capability:
core `VIS_GUEST` types and 16 surface operations (`govAmend` per D3),
the pure integer `NMOD` v1 engine (single-copy streaming load with
chunked SHA-256 and `<= 65,536` B chunk, `kv_seq` KV cache, zero
`float`, `double`, `libm` or `__int128`), the `SCORER` v1 integer ReLU
MLP and deterministic SHA-256 counter-DRBG genetic algorithm, a single
measured `k <= 16` BN254 `notary-plonkish` v1 `GovProof` circuit
(`64/29/32 -> 63,429 <= 65,530` rows; `64/30/32 -> 65,605` refused with
`GOV_PROOF`), the 10th build target (`--gov OUT`, 3-line `notary-gov` v1
JSON via temp file and atomic rename), the R4 `amend` verb (steps 1 to 3
before database open; step 4 atomic `store_add` and `add_recheck` commit
or rollback with `GOV_AMEND`), and the tools `build/govtool` and
`build/govchecktool`. Static E-8 bounds (`GOV_PEAK_MEM_MAX =
4,000,000,000` B; `2,998,904,832` B admitted, `2,998,904,833` B refused
with `GOV_MEM`) and the F1 and F2 audit fixes enforce strict 4 GB
compliance with disjoint transient arenas. All 16 tools stay on
`$(TCC)`. Each of the 42 mutants of the S9 kill suite fails a gate row
(42 of 42 killed, 0 survived). The S1 probe baseline stays as recorded
below.

Status 2026-12-08 (S10, S11; M0 complete): S10 closed Q-S10-1 to Q-S10-4
with the agent surface (`langc fmt`, `langc check --json`, the 3 new
`query` forms, stdio `langc mcp`, `SKILL.md`, `AGENTS.md`,
`docs/TOKENS.md`, and 4 TinyCC tools; 28 of 28 S10 mutants killed;
summary below). S11 closed Q-S11-0 to Q-S11-4 and `SPEC.md` O14,
completing milestone M0 (slices S1 to S11): `langc serve` HTTP/1.1
server (`--stdio`, `--port N` on `127.0.0.1`, optional `--config FILE`,
x402 v2 placeholder mode, 3 free embedded `GET` routes and 3 paid
`POST` routes failing closed with 402), the 5 discovery and funding
files (`server.json`, `docs/openapi.yaml`, `llms.txt`, `funding.json`,
`.well-known/ai-donate.json`; no repo `.github/FUNDING.yml`),
`gen/embed_assets.c` -> `build/serve_assets.c`, and the TinyCC tools
`build/servetool` and `build/disctool`. All 21 TinyCC build tools plus
`sqlite-probe` stay on `$(TCC)` (22 binaries in `build` with `langc`,
23 `check-clang` groups with 0 warnings). Each of the 37 mutants of the
S11 kill suite fails a gate row (37 of 37 killed, 0 survived). The S1
probe baseline stays as recorded below.

1. A program is one file, and the driver takes one path (section 2). From
   S3 the unit is the codebase database (`docs/PLAN.md` section 3); `langc
   add FILE` keeps the one-file input form.
2. `natAdd`, `natMul` and the lazy trap flags are trap sites (section 4).
   PLAN R1 removes them in S2 (`docs/PLAN.md` section 2).
3. The evaluator has a step limit and a depth limit (section 3).
   `docs/PLAN.md` section 2 lists the stack depth and does not list the
   step limit. S2 decides how PLAN R1 reads the step limit (`SPEC.md`
   O20).
4. The host has no `Path` (section 9). The Cubical TT kernel port of S2
   adds paths (`docs/PLAN.md` section 4; `SPEC.md` O21).
5. A program cannot declare a family, and only the domain file can
   (section 7). Each base type of `docs/PLAN.md` section 5 is thus a core
   type in C or a family of the domain file (`SPEC.md` O15).
6. `Nat` is u64 (section 4). An element of the BN254 scalar field does not
   fit in one word, so `F` needs a form with more than one word (`SPEC.md`
   section 5).
7. The usage has no `fmt`, `mcp` or `serve` verb (section 1). S3 added `add`,
   `export`, `rename` and `query`, and S9 added `amend`. S10 added `fmt` and
   `mcp` (the S10 summary below), and S11 added `serve` (the S11 summary
   below).
8. No output is JSON or a database (section 5). S10 added `check
   --json` (`docs/CHECK-JSON.md`). `probe/sqlite-probe.c` (`make probe-sqlite`) tests the build of the
   engine with TinyCC. SQLite 3.54.1 compiles in one tcc job (0.193 s,
   16.1 MB under the guard) when the flags have
   `-DSQLITE_DISABLE_INTRINSIC`. The probe prints `PROBE OK`, and it
   reports `foreign_keys 0` (`SPEC.md` O22).

## S10 agent surface (2026-12-08)

The probe of sections 1 to 10 is the S1 host. S10 added these
capabilities, each in C99 on TinyCC with no new dependency:

- A canonical formatter: `langc fmt [--check] PROG` (`src/fmt.c`). It
  is a fixed point on 43 examples and 321 test programs, and it does
  not change a definition hash.
- JSON diagnostics: `langc check --json PROG` prints one
  `notary-check-v1` line, with a hint for each of the 84 diagnostic
  codes (`src/check_json.c`, `docs/CHECK-JSON.md`).
- Agent queries: `langc query` has 8 read-only forms. `callers`, `type`
  and `find-by-signature` are new, and `find-by-signature` reads the
  index `defs_type`.
- A stdio MCP server: `langc mcp` (`src/mcp.c`), protocol `2025-11-25`,
  7 read-only tools, with a strict RFC 8259 reader (`src/jsonin.c`).
- Document verifiers: `build/skilltool` checks the 5 examples of
  `SKILL.md`, and `build/toktool` verifies the token table of
  `docs/TOKENS.md` with no network.

## S11 server and discovery surface (2026-12-08)

S11 completed milestone M0 in C99 on TinyCC with no new dependency:

- HTTP/1.1 server: `langc [--kit] [--db PATH] serve (--stdio | --port N)
  [--config FILE]` (`src/serve.c`, `src/x402.c`, `docs/serve.example.json`),
  with fail-closed HTTP/1.1 limits, 3 free embedded `GET` routes
  (`gen/embed_assets.c` -> `build/serve_assets.c`), and 3 paid `POST` routes
  that fail closed with `402 Payment Required` and x402 v2 placeholder
  headers.
- Discovery and funding files (placeholder values in M0): `server.json`,
  `docs/openapi.yaml`, `llms.txt`, `funding.json` and
  `.well-known/ai-donate.json` (no repo `.github/FUNDING.yml`;
  `MavenRain/.github/FUNDING.yml` stays the human sponsor channel).
- Server and discovery verifiers: `build/servetool` (HTTP/1.1 limits, 48
  x402 wire checks, 26 tool handler checks, 7 loopback socket checks) and
  `build/disctool` (5 valid files and 17 bad fixtures in `test/disc-bad/`).

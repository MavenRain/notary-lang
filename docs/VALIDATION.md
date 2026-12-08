# Validation

Date: 2026-12-08. Tools (`PIN`): `tcc 0.9.28rc 2026-09-04 mob@0fb54300`
(AArch64 Darwin), `node v23.10.0`, `wasm-validate` and `wasm-objdump
1.0.39`, SQLite `3.54.1`. Host executable: `build/langc` on base commit
`3b1897d` (`S9: add governance target and transactional amendments`,
tree `756bead8a686`) with S10 staged.

`make check` (run through `sh notary-lang-work/s10/gate.sh stage`) passes:
it links `build/langc` with `$(CC)`, `build/probe/sqlite3-cc.o` and
`libtcc.a`, builds `build/fronttool`, `build/pathtool`,
`build/notraptool`, `build/ubtool`, `build/esmtool`, `build/dbtool`,
`build/sattool`, `build/cirtool`, `build/fhetool`, `build/mpctool`,
`build/s7checktool`, `build/rvtool`, `build/rvchecktool`,
`build/govchecktool`, `build/govtool`, `build/fmttool`,
`build/mcptool`, `build/skilltool`, `build/toktool` and
`build/probe/sqlite-probe` with
TinyCC (`-std=c99 -Wall -Werror`), checks all C sources in 21 groups
with `cc -std=c99 -Wall -Wextra -Wswitch-enum -Werror -fsyntax-only`,
and runs `test/gate.sh`, `test/review.sh`,
`build/fronttool` and `build/pathtool` with zero failures (`examples:
42`, `parse refusals: 21`, `check refusals: 239`, `kit-only refusals:
10`, `time hint: 1`, `evals: 265`, `builds: 1`, `ir: 42`, `ir refusals:
10`, `ir lowerings: 2`, `notrap modules: 4`, `notrap bad rows: 9`, `spine
evals: 10`, `wasm: 45`, `c99: 45 modules built`, `ub modules: 45
checked`, `ubsan: 45 modules, 0 reports`, `native: 45 built`, `esm: 45
modules`, `esm modules: 45 checked`, `riscv: 45 modules checked`,
`differential: 2001 cases x 5 targets, 0 mismatches`, `ub bad rows: 21
checked`, `esm bad rows: 13
checked`, `sqlite: PROBE OK`, `db rows: 23`, `circuit lowerings: 2`,
`circuit refusals: 18`, `plonkish: 6 circuits, 6 witnesses ok`, `sat bad
rows: 14`, `air: 6 circuits, 6 witnesses ok`, `air bad rows: 15`,
`circuit grid: 16 witnesses x 2 printers, 0 failures`,
`circuit pub: 2 witnesses x 2 printers, 0 failures`, `circuit bytes: 4
outputs pinned, 0 mismatches`, `cir unsat rows: 8`, `fhe lowerings: 1`,
`fhe refusals: 11`, `fhe graphs: 13 graphs, 111 plain evals ok`, `fhe
bad rows: 25`, `fhe grid: 38 cases, 0 mismatches`, `mpc lowerings: 1`,
`mpc refusals: 19`, `mpc circuits: 32 circuits, 288 plain evals ok`,
`mpc bad rows: 48`, `mpc grid: 39 cases x 2 fields, 0 mismatches`, `s7
bytes: 2 outputs pinned, 0 mismatches`, `s7 check rows: 44`, `riscv
emit: 45 modules`, `riscv refusals: 7 checked`, `riscv bytes: 2 outputs
pinned, 0 mismatches`, `riscv bad rows: 71 checked`, `riscv check rows:
28 checked`, `gov model: 60 checks`, `gov emit: 3 modules`, `gov repeat:
2 runs bit-exact`, `gov amend: 2 good / 5 bad refused`, `gov refusals:
20 checked`, `gov verify: 3 valid (govtool + sattool)`, `gov bytes: 2
outputs pinned, 0 mismatches`, `gov bad rows: 32 checked`, `gov check
rows: 25 checked`, `gate: 0
failures`,
plus 27 smoke rows with 0 failures).

The S1 probe adds `probe/sqlite-probe.c` and `probe/CAPABILITY.md`. It
checks the TinyCC host capabilities and builds the SQLite 3.54.1
amalgamation into `build/probe/sqlite-probe`, which creates the five
schema tables, writes and reads one `defs` row, and prints `PROBE OK
sqlite 3.54.1 tables 5 defs 1 foreign_keys 0`.

The S2 kernel port and R1 checker add the Cubical TT kernel (`Path`,
`PathP`, `I`, `transp`, `hcomp`, `Glue`), overflow and divisor evidence,
and `test/notraptool.c`. They check 4 no-trap Wasm modules, 44 valid Wasm
modules total, 2001 differential Wasm vs `langc eval` cases with 0
mismatches (where any `trap` fails), and the `test/review.sh`,
`build/fronttool` and `build/pathtool` regressions. Refusals cover 9 bad
Wasm modules in `test/notrap/bad/`, 10 kit-only `REFUSE_KIT` rows, open
overflow obligations (`REFUSE_TRAP`), zero divisors (`REFUSE_PARTIAL`),
and host-limit lowering refusals (`REFUSE_RUNTIME_CLOSURE`,
`REFUSE_RUNTIME_TREE`).

The S3 codebase database adds `src/db/`, `test/dbtool.c` and 16 database
rows in `test/gate.sh` (rows 1 to 14 with the export-alias check and row
8b). They check the HorizenLabs Poseidon2 KAT, encoding version 1 hash
pin, alpha-equivalent and modified hashes, `PRAGMA foreign_keys = ON`,
`add`/`export`/`add` round-trip, export database alias protection,
same-type repoint with transitive dependent re-checks, `rename`, `query`,
busy timeout fault, `ROLLBACK` recovery and term-dependency export order.
All 8 S3 mutants (`notary-lang-work/s3/u5-mutants.md`) are killed (8 of
8).

The S4 base signature adds 4 examples (`examples/words.lang`,
`examples/field.lang`, `examples/record.lang`, `examples/zk.lang`), 4
parse refusal files, 37 check refusal files, 96 eval rows (98 to 193 in
`test/eval/expect.txt`) and 5 database round-trip rows (rows 15 to 19 in
`test/gate.sh`: `type-order.lang`, `bytes-order.lang`,
`field-roundtrip.lang`, `record-roundtrip.lang` and
`s4-full-roundtrip.lang`). They check:
- Words and Field (`src/base/field.c`): `Bool`, `Fin n`, `U32`, `U64`,
  `Bytes n`, polymorphic `AddFits`/`MulFits`/`NonZero`, `SliceFits`,
  `BN254` and `Goldilocks` field arithmetic, modulus wraparound,
  multiplicative inverse laws and byte conversions.
- Record (`src/base/sha256.c`, `src/base/merkle.c`): RFC 9162 section 2.1
  SHA-256 golden vectors (`transparency-dev/merkle` v0.0.2; roots for
  sizes 0 to 8, valid inclusion and consistency proofs, and tampered
  leaf, sibling, root and index rejections including non-power-of-two
  `old=6` tampered `root1` in `shaConBadRoot1`), plus the Poseidon2
  Record empty-root pin (`p2Root0`) and `Sha256` vs `Poseidon2`
  distinction (`p2ShaDiff`).
- ZK (`src/front/check.c`, `src/front/eval.c`): BN254, Goldilocks and
  Record inclusion statements testing soundness (`zkVerify` returns
  `true` on matching relation and public input, and `false` on wrong
  public input, wrong relation or forged proof bytes) and witness hiding
  (`w` and `fNeg w` for `w^2 = pub` produce equal proof bytes).
- Database export and round-trip: `src/db/export.c` `ex_next` (calling
  `ex_ready` on `defs[j].type`) type-dependency ordering (row 15) and full
  `add`/`export`/`add` round-trips for Words, Field, Record and ZK (rows
  16 to 19).

Refusals in S4 cover malformed `0x...` hex literals (`LEX_CHAR`), word
range errors (`WORD_RANGE`), over-bound or open `bytesZero`/`bytesConcat`
lengths (`BYTES_RANGE`), wrong hex lengths (`BYTES_LEN`), word overflow
and open or out-of-bounds `bytesSlice` (`REFUSE_TRAP`), zero
`u32Div`/`u64Mod`/`fInv` and partial `u64ToU32`/`nonZero`/`addFits`
(`REFUSE_PARTIAL`), out-of-range `Fin` (`FIN_RANGE`) and field
(`FIELD_RANGE`) literals, mixed `FieldId` or `HashId` tags, `fold` on
`Log` and ZK congruence attacks (`TYPE_MISMATCH`), and bad `zkProve`
relation proofs (`PATH_END`).

U5 mutation testing (`notary-lang-work/s4/u5-mutants.md`) tested 14
one-site mutants across Words, Field, Record (SHA-256, Poseidon2,
inclusion, consistency), ZK (`zkProve` relation check and `zkVerify`
statement binding) and `export.c` `ex_next`. Each mutant compiled with
`make check-clang` rc 0 and turned at least one gate row red (14 of 14
killed; initial survivors `m9` and `m11` exposed two guest-test gaps
closed by `p2Root0`, `p2ShaDiff` and `shaConBadRoot1`).

The S5 targets add `src/c99.c`, `src/native.c`, `src/esm.c`,
`test/ubtool.c`, `test/esmtool.c` and `test/run-esm.mjs`. They check:
- C99 (`src/c99.c`): 44 modules build with `cc -std=c99 -Wall -Wextra
  -Werror` and with `tcc -std=c99 -Wall -Werror`. `build/ubtool` checks
  the 44 modules and refuses the 21 bad rows of `test/ub/bad/`. One clang
  UBSan build (`-fsanitize=undefined,integer
  -fno-sanitize=unsigned-integer-overflow -fno-sanitize-recover=all`) of
  each of the 44 modules runs the grid with 0 reports.
- Native (`src/native.c`): 44 executables build through libtcc in
  process, and a libtcc fault gives the `BUILD_TCC` row.
- ES module (`src/esm.c`): 44 modules. `build/esmtool` checks the 44
  modules and refuses the 13 bad rows of `test/esm/bad/`.
  `test/run-esm.mjs` runs each module on the grid.
- The 5-way differential grid: `2001 cases x 5 targets, 0 mismatches`
  over the 7 columns (`wasm`, `c99-cc`, `c99-tcc`, `c99-ubsan`, `native`,
  `esm`, `riscv`). A trap, a `throw`, a signal or a nonzero exit fails a row.
- Boundary rows on all 7 columns: `entries` `pick 2 4 9` gives `Refused`
  (a `Flag` argument of 2), and `fits` `addOr 18446744073709551616 1`
  gives 1 (an argument of 2^64 wraps to 0).
- The S4 `REFUSE_LOWER` row for each target (`test/ir/s4-op.lang`): rc 1
  and no output file. The CLI usage rows refuse two targets in one call
  and an unknown flag.

U5 mutation testing (`notary-lang-work/s5/u5-mutants.md`) tested 28
one-site mutants across `src/c99.c`, `src/native.c`, `src/esm.c`,
`test/ubtool.c` and `test/esmtool.c`. Each mutant compiled with `make
check-clang` rc 0. 27 mutants turned at least one gate row red (27 of 27
non-equivalent mutants killed). `M1` (`nl_add` without
`BigInt.asUintN`) is equivalent on each lowered program: `OP_NAT_ADD`
requires `AddFits` evidence, and `SPINE_FUEL` and `IR_HEAP_WORDS_MAX`
bound `chain_push`. `M5` (`nl_word` without `BigInt.asUintN`) first
exposed the gap of an argument of 2^64. The `addOr
18446744073709551616 1` row closed it.

The S6 circuit targets add `src/cir.h`, `src/front/circuit.c`,
`src/plonkish.c`, `src/air.c`, `test/sattool.c` and `test/cirtool.c`.
They check:
- PLONKish (`examples/circuit-bn254.lang`, 6 circuits): `langc build
  --plonkish` writes the `notary-plonkish` v1 JSON, and `build/sattool`
  prints `ok` for each of the 6 witnesses. `build/sattool` refuses each
  bad row of `test/satcheck/` with its code (`sat bad rows: 14 checked`:
  13 fixtures and 1 `USAGE` row).
- AIR (`examples/circuit-goldilocks.lang`, 6 circuits): `langc build
  --air` writes the `notary-air` v1 JSON, and `build/sattool` prints
  `ok` for each of the 6 witnesses. `build/sattool` refuses each of the
  15 fixtures of `test/aircheck/` with its code.
- The guest grid (`test/circuit-grid/grid-bn254.lang` and
  `test/circuit-grid/grid-goldilocks.lang`): 16 witnesses x 2 printers
  with 0 failures.
- Deterministic output: `circuit bytes: 4 outputs pinned, 0 mismatches`
  (the SHA-256 hash of each of 4 JSON outputs).
- The E-4 check: `build/cirtool` gives 8 negative witness rows to
  `cir_check`, which refuses each (`cir unsat rows: 8 checked`).
  `test/circuit-bad/` gives 18 refusals (13 refusal rows, 2 of them
  from S7, and 5 CLI `USAGE` rows).

U5 mutation testing (`notary-lang-work/s6/u5-mutants.md`) tested 17
one-site mutants. 14 mutants turned at least one gate row red (14 of 14
non-equivalent mutants killed, 0 survived). `M07`, `M07b` and `M07c` are
equivalent: each removes one of the redundant `CIRCUIT_UNCONSTRAINED`
refusal layers, and the two-site mutants `M07+M07b` and `M07+M07c` each
turn a row red.

The S7 FHE and MPC targets add `src/fhe.h`, `src/front/fhe.c`,
`src/fhe.c`, `src/mpc.h`, `src/front/mpc.c`, `src/mpc.c`,
`test/fhetool.c`, `test/mpctool.c` and `test/s7checktool.c`, and 35 core
enumerators in `src/front/core.h` (Q-S7-1 to Q-S7-4). They check:
- Check and eval: 4 examples (`examples/fhe.lang`, `examples/mpc.lang`,
  `examples/fhe-graph.lang`, `examples/mpc-circuit.lang`), 10 check
  refusals and 49 eval rows.
- FHE (`examples/fhe-graph.lang`, 13 graphs): `langc build --fhe` writes
  the `notary-fhe` v1 JSON after the E-5 check, and `build/fhetool`
  prints `ok` for the 13 graphs and the 111 plain evals. `test/fhe-bad/`
  gives 11 refusals (7 refusal rows and 4 CLI `USAGE` rows).
  `build/fhetool` gives each of the 21 fixtures of `test/fhecheck/` its
  expected line (3 `ok` rows and 18 refusals), with 4 `USAGE` rows
  (`fhe bad rows: 25 checked`). The guest grid `test/fhe-grid/` has 38
  cases with 0 mismatches.
- MPC (`examples/mpc-circuit.lang`, 32 circuits: 16 BN254 and 16
  Goldilocks): `langc build --mpc` writes the `notary-mpc` v1 JSON after
  the E-6 check, and `build/mpctool` prints `ok` for the 32 circuits and
  the 288 plain evals. `test/mpc-bad/` gives 19 refusals (15 refusal
  rows and 4 CLI `USAGE` rows). `build/mpctool` gives each of the 44
  fixtures of `test/mpccheck/` its expected line (7 `ok` rows and 37
  refusals), with 4 `USAGE` rows (`mpc bad rows: 48 checked`). The guest
  grid `test/mpc-grid/` has 39 cases x 2 fields with 0 mismatches.
- The codebase database: the round-trip row of
  `test/db/s7-roundtrip.lang` (`db rows: 22 checked`).
- Deterministic output: `s7 bytes: 2 outputs pinned, 0 mismatches`.
  `examples/fhe-graph.lang --fhe` has the SHA-256 hash
  `e927a21c20af260ba71728fe651d7913f6577186bffc15d5ed022c5b89a4fe93`
  (6573 bytes), and `examples/mpc-circuit.lang --mpc` has
  `6e0f6fe5d42ec7e2d07813de41e68f82f9adbb2a855658f58649193101c58570`
  (158033 bytes).
- The E-5 and E-6 checks: `build/s7checktool` gives 44 negative rows (13
  FHE and 31 MPC) to `fhe_check` and `mpc_check`, which refuse each
  (`s7 check rows: 44 checked`).
- The other targets refuse the S7 operations: 2 `REFUSE_LOWER` rows
  (`test/ir/fhe.lang`, `test/ir/mpc.lang`) and 2 `CIRCUIT_LOWER` rows
  (`test/circuit-bad/fhe.lang`, `test/circuit-bad/mpc.lang`).

U5 mutation testing (`notary-lang-work/s7/u5-mutants.md`) tested 19
one-site mutants (`E1` to `E4`, `F1` to `F7`, `P1` to `P8`). Each mutant
turned at least one gate row red (19 of 19 killed, 0 survived). `P8`
survived the first run; the fixtures
`test/mpccheck/bad-check-fe-bn254-p.json` and
`test/mpccheck/bad-check-fe-gl-p.json` now catch it.

The S8 RISC-V zkVM ELF target adds `src/riscv.h`, `src/riscv.c`,
`test/rvtool.c`, `test/rvchecktool.c` and `test/rvcheck/expect.txt`.
They check:
- Emit and E-7 check: `langc build PROG --riscv OUT` writes a static
  RV64IM ELF64 image for SP1 `v6.3.1` (commit `6a674dddf`) for all 44
  modules (`riscv emit: 44 modules`, `riscv: 44 modules checked`), with
  4 program headers (`.text`, `.rodata` holding the 288 B SHA-256
  constants, `.bss` holding the 16 public-value bytes, `SHA_W` and heap,
  and the `NOTARY` `PT_NOTE` entry table), the hint page (one 4 KiB page
  above `.bss`, in no `PT_LOAD` segment) and the 6 pinned SP1 syscalls
  (`HALT`, `WRITE` on fd 13, `COMMIT`, `COMMIT_DEFERRED_PROOFS`,
  `HINT_LEN`, `HINT_READ`). Status is 0 (a result, with its value), 1
  (`Refused`, a `Flag` word above 1; the value is 0) or 2 (a bad host
  call: a bad hint length or a bad entry index; the value is 0).
- `build/rvtool` (`--check`, `--run`, `--no-hint`, `--raw-hint HEX`,
  built with TinyCC): validates the SP1 ELF layout and an allowlist of
  30 instruction forms: the 29 forms that the writer emits and `bltu`,
  plus the `ecall` prefix check, and runs the 5th target column
  (`riscv`) of the 5-way differential grid (`2001 cases x 5 targets, 0
  mismatches`) with `RV_FUEL_MAX = 20000000`, a 1 MiB stack, a 256 MiB
  segment load cap, the hint page guard (rejecting `HINT_READ` into
  `.bss` and enforcing 8-byte alignment plus 8 trailing guard bytes) and
  SHA-256 `COMMIT` plus `HALT(0)` verification. Diagnostic codes:
  `RV_ELF`, `RV_OPCODE`, `RV_ECALL`, `RV_MEM`, `RV_FUEL`, `RV_COMMIT`,
  `RV_EXIT` (exit 1) and `USAGE` (exit 2).
- Refusals: `riscv refusals: 7 checked` (including S4 and S7
  `REFUSE_LOWER`, multi-target and `--runtime` `USAGE`, and unlink of
  `OUT` on failure).
- Deterministic output: `riscv bytes: 2 outputs pinned, 0 mismatches`.
  `test/ir/natops.lang --riscv` (`natops.elf`, 8656 bytes, 683 words)
  has SHA-256
  `15f856fc270d2c4511091f0cc3053752edd077a8fde8b333f19a27f45efdf4bc`,
  and `examples/algebra.lang --riscv` (`algebra.elf`, 8508 bytes, 237
  words) has
  `53d09200bf9e206cfcf0b06041921c5f0fca6062a602a8f2e64909d4f9e8a669`.
- Negative E-7 and writer rows: `riscv bad rows: 71 checked` (63
  byte-patched rows in `test/rvcheck/expect.txt`, 2 non-ELF and
  short-file checks, and 6 `USAGE` rows). `build/rvchecktool` (built
  with TinyCC) gives 28 check rows of the writer (`riscv check rows: 28
  checked`).
- SP1 `v6.3.1` (`6a674dddf`) primary-source cross-check
  (`notary-lang-work/s8/u5-sp1-check.md`): the SP1 loader check H2 is
  ACCEPTED (`elf.rs:320-324`). M1 (`HINT_READ` into `.bss`), M1b (8
  trailing guard bytes for SP1 `minimal/hint.rs:41` on the hint page)
  and M2a..c (`rvtool` alignment, `t0` and `--no-hint`) are fixed in U5.
  Limits: the sources of the crates `elf` 0.7.4 and `rrs-succinct` 0.2.0
  are not on disk, and there is no end-to-end SP1 prover run.

U5 mutation testing (`notary-lang-work/s8/u5-mutants.md`) ran baseline
`m0 PASS` and 24 mutants across `src/riscv.c`, `test/rvtool.c` and
`test/rvchecktool.c`. Each of the 24 mutants of the S8 kill suite turns
a row red (24/24 KILLED, 0 SURVIVED).

The S9 Governance target adds `src/gov/model.h`, `src/gov/model.c`,
`src/gov/ga.h`, `src/gov/ga.c`, `src/gov/proof.h`, `src/gov/proof.c`,
`src/front/gov.h`, `src/front/gov.c`, the streaming `Sha256Ctx` API in
`src/base/sha256.h` and `src/base/sha256.c`, `test/govtool.c`,
`test/govchecktool.c`, `test/gov/`, `test/govcheck/`,
`examples/gov.lang`, `test/db/s9-roundtrip.lang` and
`test/ir/gov-val.lang`. They check:
- Core types, checks and roundtrip: 7 `VIS_GUEST` Governance types and
  16 surface operations (`govAmend` per D3), static E-8 and E-9 checks
  (`GOV_MODEL_SIZE`, `GOV_MEM`, `GOV_LIMIT`), ideal digest `langc eval`
  rows (`evals: 265`), database roundtrip (`db rows: 23`) and
  non-governance IR refusal of all 30 governance operations (`ir
  refusals: 10`).
- Pure integer `NMOD` v1 engine: `gov model: 60 checks`
  (`build/govchecktool` default mode, built with TinyCC). It verifies
  streaming `NMOD` v1 loading, pure integer C99 forward inference (zero
  `float`, `double`, `libm` or `__int128`, no negative shifts, no signed
  overflow), greedy argmax with lowest-id tie-break, bit-exact repeat
  and bad-header refusals on `test/gov/fixture.nmod` (6,924 B).
- Bundle emit and repeatability: `gov emit: 3 modules` and `gov repeat:
  2 runs bit-exact`. `langc --model PATH --scorer PATH build PROG --gov
  OUT` writes a 3-line `notary-gov` v1 JSON bundle (embedded BN254
  `notary-plonkish` v1 `GovProof` on line 2) via temp file and atomic
  rename, and a second build gives bit-exact bytes.
- Amendments: `gov amend: 2 good / 5 bad refused`. `langc [--db PATH]
  --model PATH --scorer PATH amend PROG` completes steps 1 to 3 before
  opening the database and executes step 4 as one atomic R4 `store_add`
  and `add_recheck` transaction (2 valid committed, 5 invalid rolled
  back with `GOV_AMEND` and a JSON fault line).
- Refusals: `gov refusals: 20 checked`. The gate verifies missing or
  disallowed `--model`/`--scorer` flags (`USAGE`), bad entry shapes,
  multi-target calls and asset errors across `GOV_MODEL_SIZE`,
  `GOV_MODEL_FMT`, `GOV_LIMIT`, `GOV_MEM`, `GOV_SCORER`, `GOV_PROOF`,
  `GOV_AMEND`, `REFUSE_LOWER`, `USAGE` and `IO`.
- Independent verification and deterministic output: `gov verify: 3
  valid (govtool + sattool)` and `gov bytes: 2 outputs pinned, 0
  mismatches`. `build/govtool` (built with TinyCC, linking only
  `sha256.c`, `fr.c`, `field.c` and `front/base.c`) independently checks
  3 generated bundles, `build/sattool` cross-checks each extracted line
  2 PLONKish circuit, and 2 outputs match their pinned SHA-256 digests.
  The independent verifier checks the v1 equations, fixed columns and
  copy wiring before accepting a witness. The C layout checks reject
  missing gates, lookups or copies, and a disabled selector.
- Negative fixtures and in-process checks: `gov bad rows: 32 checked`
  and `gov check rows: 25 checked`. `build/govtool` refuses the negative
  fixtures of `test/govcheck/expect.txt` and runtime bundle mutations
  covering all 7 `GOV_*` codes. `build/govchecktool --check-rows` runs
  25 in-process checks of E-8 peak memory (`2,998,904,832` B admitted,
  `2,998,904,833` B refused with `GOV_MEM`), single-copy streaming load,
  `kv_seq` sizing and measured `GovProof` row bounds (`8/4/4 -> 237`
  rows, `64/29/32 -> 63,429 <= 65,530` rows at `k = 16`, `64/30/32 ->
  65,605` refused with `GOV_PROOF` before allocation).
- U5 source audit (`notary-lang-work/s9/u5-audit.md`): audited E-8 and
  E-9 limits, closed-form peak memory, measured `k <= 16` `GovProof`
  bounds and strict 4 GB machine compliance. Both audit findings are
  fixed: F1 (D10 option A: single-copy streaming `nmod_load_file` /
  `nmod_load_fp` with chunked `Sha256Ctx`, `<= 65,536` B chunk,
  `gov_read_exact` capped at `4306` B, live heap `model + <= 64 KiB`)
  and F2 (`nmod_infer` sizes `k_cache`, `v_cache` and `w` to `kv_seq =
  n_in + out_n`, with transient arenas strictly disjoint in lifetime).

U5 mutation testing (`notary-lang-work/s9/u5-mutants.md`,
`notary-lang-work/s9/u5-results.txt`) tested 42 source mutants across
all 9 S9 subsystems and closed 8 test gaps with real gate rows. Each of
the 42 mutants turns a gate row red (42/42 KILLED, 0 SURVIVED).

The S10 agent surface adds `src/fmt.h`, `src/fmt.c`,
`src/check_json.h`, `src/check_json.c`, `src/jsonin.h`, `src/jsonin.c`,
`src/mcp.h`, `src/mcp.c`, the 3 new `query` forms in `src/db/query.c`
and `src/db/export.c`, `test/fmttool.c`, `test/mcptool.c`,
`test/skilltool.c`, `test/toktool.c`, `SKILL.md`, `examples/skill/`,
`docs/CHECK-JSON.md`, `docs/TOKENS.md` and `test/tokens/`. The base
commit is `3b1897d`. The 21 `check-clang` groups give 0 warnings, and
the `build` target makes `langc` and 19 TinyCC tools. They check:
- Formatter: `fmt fixed point: 43 examples / 321 tests / 0 diffs` and
  `fmt hash invariance: 38 fixtures / 0 mismatches`. `langc fmt` of a
  formatted file gives the same bytes, and `langc add` gives the same
  hashes for a fixture and for its formatted text.
- JSON diagnostics: `check json: 2 ok / 4 refused / 8 usage`.
  `build/fmttool` checks that the hint table has one row for each of
  the 84 diagnostic codes, and it checks `check_json_string_n` on a NUL
  byte and on invalid UTF-8.
- Queries: `query s10: 87 checks` for `callers`, `type` and
  `find-by-signature`.
- MCP server: `mcp: 43 requests / 21 tool calls / 22 error checks`.
  The gate also checks the 16 MiB limit of query output.
  `build/mcptool` also checks exit 2 on a broken pipe, a NUL byte in a
  string argument, and objects of 256 keys with and without a duplicate
  key.
- Documents: `skill examples: 5 checked` (with 8 negative checks of
  `build/skilltool`) and `tokens: 4 tasks x 3 langs verified (0 drift)`
  (with 5 negative checks of `build/toktool` and the checks of the
  pre-tokenizer rules 1 to 7).
- U5 source audit (`notary-lang-work/s10/u5-audit.md`): a hand audit of
  each S10 file. All 12 findings are fixed (M-1 to M-4 and L-1 to L-8),
  and each fix has a regression test.

U5 mutation testing (`notary-lang-work/s10/u5-mutants.md`,
`notary-lang-work/s10/u5-results.txt`) tested 28 source mutants across
10 S10 files. Each of the 28 mutants turns a gate row red (28/28
KILLED, 0 SURVIVED).

The S11 server, discovery and funding surface adds `src/serve.h`,
`src/serve.c`, `src/x402.h`, `src/x402.c`, `CMD_SERVE` in `src/main.c`,
`gen/embed_assets.c` (`build/serve_assets.c`), `docs/serve.example.json`,
`server.json`, `docs/openapi.yaml`, `llms.txt`, `funding.json`,
`.well-known/ai-donate.json`, `test/servetool.c`, `test/disctool.c` and
the 17 negative fixtures of `test/disc-bad/`. The base commit is
`215253e` (tree `679ed2bdf0aa`). The 23 `check-clang` groups give 0
warnings, and the `build` target makes 22 binaries (`langc` and 21
TinyCC tools). They check:
- HTTP server: `serve http: 3 free / 3 paid-402 / 20 limit checks`.
  `build/servetool` checks the 3 free `GET` routes, the 3 paid `POST`
  routes (fail closed with `402 Payment Required` in M0 placeholder
  mode, even with `"placeholder": false`), and 20 HTTP/1.1 fail-closed
  limit checks (`405`, `505`, `414`, `431`, `Transfer-Encoding`,
  `Content-Length`, `413`, `404` on unknown path or query string,
  `SERVE_CONFIG` exit 2).
  Two C regression checks keep the stdin pipe open after a complete
  `GET` or `POST` request and require a response before EOF. They
  catch a buffered read that waits to fill the header buffer.
- x402 v2 wire format and tool handlers: `serve x402: 48 wire checks /
  26 tool handler checks`. `build/servetool` verifies the
  `PAYMENT-REQUIRED` base64 header and matching JSON body, the 8-status
  `PAYMENT-SIGNATURE` ladder and all 6 `accepted` fields, the v1
  `X-PAYMENT` v2 hint, duplicate `PAYMENT-SIGNATURE` refusal (400), and
  direct calls to all 3 paid tool handlers (`/v1/check-circuit`,
  `/v1/query-laws`, `/v1/verify-record-proof`).
- Loopback server: `serve loopback: 7 socket checks`. `build/servetool`
  tests `langc serve --port 0` on `127.0.0.1` (sequential accept,
  `Connection: close`, 5 s read deadline giving 408, no `curl`).
- Discovery and funding files: `discovery files: 5 valid / 17 bad
  refused`. `build/disctool` validates `server.json` (`2025-12-11`),
  `docs/openapi.yaml` (OpenAPI `3.1.0`), `llms.txt`, `funding.json`
  (`v1.1.1`) and `.well-known/ai-donate.json` offline and refuses all
  17 negative fixtures in `test/disc-bad/`.
- Embedded assets: `serve assets: 3 routes byte-identical`. The 3 free
  `GET` routes match `docs/openapi.yaml`, `llms.txt` and
  `.well-known/ai-donate.json` byte for byte.
- U4 source audit (`notary-lang-work/s11/u4-audit.md`): a full source
  audit of all S11 code, discovery files, generator and validators. All
  findings are fixed with tests: the `now_ms() < 0` guard, refusal of
  an empty `facilitator`, the `DEF_NOTE` drift, splitting the
  `funding.json` SPDX license array (`spdx:MIT` and `spdx:Apache-2.0`)
  with negative fixture 17, 7 fixes in `test/disctool.c` and 3 fixes in
  `test/servetool.c`.

U5 mutation testing (`notary-lang-work/s11/u5-mutants.md`,
`notary-lang-work/s11/u5-results.txt`) tested 37 source mutants across
`src/serve.h`, `src/serve.c`, `src/x402.c`, `src/main.c` serve dispatch
and `test/disctool.c`. Pass 1 exposed 5 gaps (`M13`, `M21`, `M23`,
`M24` and `M28`), which were closed by raising `test/servetool.c` from
42 to 48 wire checks and strengthening `dup-config` in `test/gate.sh`
(real config paths with `</dev/null`). Pass 2 killed all 37 mutants
(37/37 KILLED, 0 SURVIVED, 0 NOBUILD, 0 BADSPEC). The full gate
(`notary-lang-work/S11-gate.log`, 108 lines) passed with `FAIL=0`,
`review`/`domain`/`path` regressions passed, and `fronttool` exited 0.

# Validation

Date: 2026-12-06. Tools (`PIN`): `tcc 0.9.28rc 2026-09-04 mob@0fb54300`
(AArch64 Darwin), `node v23.10.0`, `wasm-validate` and `wasm-objdump
1.0.39`, SQLite `3.54.1`. Host executable: `build/langc` on base commit
`85f7d1c` (`S6: add PLONKish and AIR circuit printers and E-4 check`,
tree `0c6eca30aeb1`) with S7 staged.

`make check` (run through `sh notary-lang-work/s7/gate.sh stage`) passes:
it links `build/langc` with `$(CC)`, `build/probe/sqlite3-cc.o` and
`libtcc.a`, builds `build/fronttool`, `build/pathtool`,
`build/notraptool`, `build/ubtool`, `build/esmtool`, `build/dbtool`,
`build/sattool`, `build/cirtool`, `build/fhetool`, `build/mpctool`,
`build/s7checktool` and `build/probe/sqlite-probe` with
TinyCC (`-std=c99 -Wall -Werror`), checks all C sources in 13 groups
with `cc -std=c99 -Wall -Wextra -Wswitch-enum -Werror -fsyntax-only`,
and runs `test/gate.sh`, `test/review.sh`,
`build/fronttool` and `build/pathtool` with zero failures (`examples:
41`, `parse refusals: 21`, `check refusals: 217`, `kit-only refusals:
10`, `time hint: 1`, `evals: 242`, `builds: 1`, `ir: 41`, `ir refusals:
8`, `ir lowerings: 2`, `notrap modules: 4`, `notrap bad rows: 9`, `spine
evals: 10`, `wasm: 44`, `c99: 44 modules built`, `ub modules: 44
checked`, `ubsan: 44 modules, 0 reports`, `native: 44 built`, `esm: 44
modules`, `esm modules: 44 checked`, `differential: 2001 cases x 4
targets, 0 mismatches`, `ub bad rows: 21 checked`, `esm bad rows: 13
checked`, `sqlite: PROBE OK`, `db rows: 22`, `circuit lowerings: 2`,
`circuit refusals: 18`, `plonkish: 6 circuits, 6 witnesses ok`, `sat bad
rows: 14`, `air: 6 circuits, 6 witnesses ok`, `air bad rows: 15`,
`circuit grid: 16 witnesses x 2 printers, 0 failures`,
`circuit pub: 2 witnesses x 2 printers, 0 failures`, `circuit bytes: 4
outputs pinned, 0 mismatches`, `cir unsat rows: 8`, `fhe lowerings: 1`,
`fhe refusals: 11`, `fhe graphs: 13 graphs, 111 plain evals ok`, `fhe
bad rows: 25`, `fhe grid: 38 cases, 0 mismatches`, `mpc lowerings: 1`,
`mpc refusals: 19`, `mpc circuits: 32 circuits, 288 plain evals ok`,
`mpc bad rows: 48`, `mpc grid: 39 cases x 2 fields, 0 mismatches`, `s7
bytes: 2 outputs pinned, 0 mismatches`, `s7 check rows: 44`, `gate: 0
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
- The 4-way differential grid: `2001 cases x 4 targets, 0 mismatches`
  over the 6 columns (`wasm`, `c99-cc`, `c99-tcc`, `c99-ubsan`, `native`,
  `esm`). A trap, a `throw`, a signal or a nonzero exit fails a row.
- Boundary rows on all 6 columns: `entries` `pick 2 4 9` gives `Refused`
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

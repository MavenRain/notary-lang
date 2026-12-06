# Validation

Date: 2026-12-05. Tools (`PIN`): `tcc 0.9.28rc 2026-09-04 mob@0fb54300`
(AArch64 Darwin), `node v23.10.0`, `wasm-validate` and `wasm-objdump
1.0.39`, SQLite `3.54.1`. Host executable: `build/langc` on base commit
`d49a6ef` (`S5: add C99, native and ES module targets`, tree
`a832de1f31fd`) with S6 staged.

`make check` (run through `sh notary-lang-work/s6/gate.sh stage`) passes:
it links `build/langc` with `$(CC)`, `build/probe/sqlite3-cc.o` and
`libtcc.a`, builds `build/fronttool`, `build/pathtool`,
`build/notraptool`, `build/ubtool`, `build/esmtool`, `build/dbtool`,
`build/sattool`, `build/cirtool` and `build/probe/sqlite-probe` with
TinyCC (`-std=c99 -Wall -Werror`), checks all C sources in 10 groups
with `cc -std=c99 -Wall -Wextra -Wswitch-enum -Werror -fsyntax-only`,
and runs `test/gate.sh`, `test/review.sh`,
`build/fronttool` and `build/pathtool` with zero failures (`examples:
37`, `parse refusals: 21`, `check refusals: 207`, `kit-only refusals:
10`, `time hint: 1`, `evals: 193`, `builds: 1`, `ir: 37`, `ir refusals:
6`, `ir lowerings: 2`, `notrap modules: 4`, `notrap bad rows: 9`, `spine
evals: 10`, `wasm: 40`, `c99: 40 modules built`, `ub modules: 40
checked`, `ubsan: 40 modules, 0 reports`, `native: 40 built`, `esm: 40
modules`, `esm modules: 40 checked`, `differential: 2001 cases x 4
targets, 0 mismatches`, `ub bad rows: 21 checked`, `esm bad rows: 13
checked`, `sqlite: PROBE OK`, `db rows: 21`, `circuit lowerings: 2`,
`circuit refusals: 16`, `plonkish: 6 circuits, 6 witnesses ok`, `sat bad
rows: 14`, `air: 6 circuits, 6 witnesses ok`, `air bad rows: 15`,
`circuit grid: 16 witnesses x 2 printers, 0 failures`,
`circuit pub: 2 witnesses x 2 printers, 0 failures`, `circuit bytes: 4
outputs pinned, 0 mismatches`, `cir unsat rows: 8`, `gate: 0 failures`,
plus 27 smoke rows with 0 failures).

The S1 probe adds `probe/sqlite-probe.c` and `probe/CAPABILITY.md`. It
checks the TinyCC host capabilities and builds the SQLite 3.54.1
amalgamation into `build/probe/sqlite-probe`, which creates the five
schema tables, writes and reads one `defs` row, and prints `PROBE OK
sqlite 3.54.1 tables 5 defs 1 foreign_keys 0`.

The S2 kernel port and R1 checker add the Cubical TT kernel (`Path`,
`PathP`, `I`, `transp`, `hcomp`, `Glue`), overflow and divisor evidence,
and `test/notraptool.c`. They check 4 no-trap Wasm modules, 40 valid Wasm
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
- C99 (`src/c99.c`): 40 modules build with `cc -std=c99 -Wall -Wextra
  -Werror` and with `tcc -std=c99 -Wall -Werror`. `build/ubtool` checks
  the 40 modules and refuses the 21 bad rows of `test/ub/bad/`. One clang
  UBSan build (`-fsanitize=undefined,integer
  -fno-sanitize=unsigned-integer-overflow -fno-sanitize-recover=all`) of
  each of the 40 modules runs the grid with 0 reports.
- Native (`src/native.c`): 40 executables build through libtcc in
  process, and a libtcc fault gives the `BUILD_TCC` row.
- ES module (`src/esm.c`): 40 modules. `build/esmtool` checks the 40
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
  `test/circuit-bad/` gives 16 refusals (11 refusal rows and 5 CLI
  `USAGE` rows).

U5 mutation testing (`notary-lang-work/s6/u5-mutants.md`) tested 17
one-site mutants. 14 mutants turned at least one gate row red (14 of 14
non-equivalent mutants killed, 0 survived). `M07`, `M07b` and `M07c` are
equivalent: each removes one of the redundant `CIRCUIT_UNCONSTRAINED`
refusal layers, and the two-site mutants `M07+M07b` and `M07+M07c` each
turn a row red.

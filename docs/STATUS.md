# notary-lang status

The build implements slices S1 to S6 of `docs/PLAN.md` section 9. S6 (the
PLONKish and AIR circuit printers and the E-4 check) is complete on
2026-12-05. Slice S7 (the FHE and MPC groups) is not started.

## Implemented

- F1 to F15 on the tcc-wasm column, with the host limits of `SPEC.md`
  section 3 (S1, S2).
- The Cubical TT kernel port: `Path`, `PathP`, the interval `I`, `transp`,
  `hcomp` and `Glue` (S2).
- The PLAN R1 checker: `REFUSE_TRAP`, the typed `Refused` result and a
  Wasm module with no trap opcode (S2).
- The codebase database: the verbs `add`, `export`, `rename` and `query`,
  and the Poseidon2 definition hash (S3).
- Words: `Bool`, `Fin n`, `U32`, `U64`, `Bytes n`, `AddFits`, `MulFits`,
  `SliceFits`, `NonZero` and `0x...` hex literals (S4).
- Field: `FieldId` (`BN254`, `Goldilocks`), `F p` and `NonZero (F p)` (S4).
- Record: `HashId` (`Sha256`, `Poseidon2`), `Digest`, `Root`, `Log`,
  `Inclusion` and `Consistency`, with RFC 9162 inclusion and consistency
  (S4).
- ZK: `Stmt`, `Witness`, `Proof`, `zkProve` and `zkVerify`, with a
  Poseidon2 proof digest bound to the statement that hides the witness
  (S4).
- The run targets of the current IR: Wasm (`-o`), C99 (`--c99`), native
  (`--native`, libtcc in process) and ES module (`--esm`), one target for
  each `langc build` call (S5).
- The scanners `build/ubtool` (C99 text) and `build/esmtool` (ES module
  text), one clang UBSan build of each C99 module and the 4-way
  differential grid (2001 cases x 4 targets, 0 mismatches) (S5).
- The circuit targets of the ZK group: one constraint IR (`src/cir.h`,
  `src/front/circuit.c`) with the PLONKish printer (`--plonkish`, BN254,
  `notary-plonkish` v1 JSON) and the AIR printer (`--air`, Goldilocks,
  `notary-air` v1 JSON) (S6).
- The E-4 check: `cir_check` evaluates each constraint on the built
  witness before `langc` writes (`CIRCUIT_UNSAT`,
  `CIRCUIT_UNCONSTRAINED`). `build/sattool` checks each printed witness
  independently, and `build/cirtool` gives 8 negative E-4 rows (S6).
- The circuit gate rows: 6 PLONKish and 6 AIR circuits, the guest grid
  of 16 witnesses x 2 printers with 0 failures and 4 pinned hashes of
  the JSON output bytes (S6).

## Remaining M0 work

1. S7: the FHE and MPC groups (O17, O18 open). It needs the S7 survey and rulings.
2. S8 to S11: the zkVM ELF, governance (O19 open) and the funding files.

## Known limits

- `langc eval` has a step limit (`EVAL_FUEL`, 20000000) and a depth limit
  (`EVAL_DEPTH`, 2000). These are host tool limits (`SPEC.md` O20).
- A fold over a run-time tree refuses with `REFUSE_RUNTIME_TREE`, and a
  function value at run time refuses with `REFUSE_RUNTIME_CLOSURE` (host).
- S4 types are not entry types on any target (non-`Nat`/`Flag`
  definitions are skipped during lowering), and IR lowering
  (`src/front/lower.c`, `REFUSE_LOWER`) refuses any residual S4 operation
  inside a lowered `Nat`/`Flag` entry before a writer runs, for each of
  the 4 targets (Q-S5-2). Check and eval accept them.
- Each target has the static heap bound of the IR. A `Flag` argument of
  2 or more gives `Refused`. `--native` needs the libtcc of `TCC_HOME`;
  a libtcc fault gives one `BUILD_TCC` line.
- `Log` holds at most 64 peak digests, so it holds at most 2^64 - 1
  leaves. `BYTES_MAX` bounds the index of `Bytes n`.
- The circuit targets accept the Q-S6-1 scope only. A Poseidon2,
  Merkle, SHA-256 or `Bytes` operation in a `zkProve` relation gives
  `CIRCUIT_LOWER` (a later slice). `--plonkish` accepts BN254 only and
  `--air` accepts Goldilocks only (`CIRCUIT_FIELD`). The CIR limits are
  `k <= 16`, 64 columns and an expression depth of 200.

## Internal boundaries

`src/front/` holds the lexer, the parser, the checker (`check.c`), the
evaluator (`eval.c`) and the Wasm lowering (`lower.c`). `src/base/` holds
the field arithmetic (`field.c`), SHA-256 (`sha256.c`) and the Merkle
mountain range (`merkle.c`); the `BASE` group of the `Makefile` also links
`src/db/fr.c`, `src/db/poseidon2.c` and `src/db/tree.c`. `src/db/` holds
the database verbs (`db.c`, `store.c`, `export.c`, `query.c`).
`src/c99.c`, `src/native.c` and `src/esm.c` write the C99, native and ES
module targets from the IR. `test/ubtool.c` and `test/esmtool.c` are the
scanners, and `test/run-esm.mjs` runs an ES module on the grid.
`src/cir.h` is the constraint IR, `src/front/circuit.c` lowers each
`zkProve` relation to it and holds `cir_check`, and `src/plonkish.c` and
`src/air.c` print it. `test/sattool.c` checks the printed JSON
(`test/satcheck/`, `test/aircheck/`), and `test/cirtool.c` gives the
negative E-4 rows. `test/circuit-bad/` holds the circuit refusals and
`test/circuit-grid/` holds the guest grids. `test/circuit-pub/` holds
the circuits with more public scalars than base AIR rows. `test/gate.sh` also checks
the circuit, plonkish, sat, air, circuit grid, circuit pub, circuit bytes and cir
unsat tables.
`test/gate.sh` checks the example, parse, check, eval, ir, wasm, c99, ub,
ubsan, native, esm, differential and db tables, and the S4 refusal on
each target (`test/ir/s4-op.lang`). A program cannot use `Nat` arithmetic in guest
mode (`REFUSE_KIT`).

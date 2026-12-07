# notary-lang status

The build implements slices S1 to S8 of `docs/PLAN.md` section 9. S8 (the
RISC-V zkVM ELF writer for SP1 `v6.3.1` and the E-7 check) is complete on
2026-12-07. Slices S9 to S11 (governance and funding) are not started.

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
  (`--native`, libtcc in process), ES module (`--esm`) and RISC-V zkVM
  ELF (`--riscv OUT`, a static RV64IM ELF64 image for SP1 `v6.3.1`,
  commit `6a674dddf`), one target for each `langc build` call (S5, S8).
- The scanners `build/ubtool` (C99 text) and `build/esmtool` (ES module
  text), `build/rvtool` (RV64IM ELF64), one clang UBSan build of each C99
  module and the 5-way differential grid (2001 cases x 5 targets, 0
  mismatches) (S5, S8).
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
- FHE: `Pk`, `Sk`, `Bk`, `Ct` and the 10 operations `fheSk`, `fhePk`,
  `fheBk`, `fheEncrypt`, `fheDecrypt`, `fheNot`, `fheAnd`, `fheOr`,
  `fheXor` and `fheMux`, with check and eval. A ciphertext holds one
  bit (S7).
- MPC: `Share p n`, `MacKey p n`, `Triple p n`, `Abort`, the value
  `abort` and the 9 operations `mpcMacKey`, `mpcTriple`, `mpcShare`,
  `mpcAdd`, `mpcSub`, `mpcScale`, `mpcMul`, `mpcOpen` and `mpcCorrupt`,
  with check and eval over BN254 and Goldilocks for 2 to 8 parties (S7).
- The FHE op graph target (`--fhe`, `notary-fhe` v1 JSON,
  `tfhe-128-bin-v1`, an explicit `boot` node after each `and`, `or`,
  `xor` and `mux` node) and the MPC circuit target (`--mpc`,
  `notary-mpc` v1 JSON, plain SPDZ with a MAC trace and a Bristol
  Fashion section for the boolean sub-parts) (S7).
- The E-5 check `fhe_check` (`FHE_NOISE`, `FHE_CHECK`) and the E-6 check
  `mpc_check` (`MPC_PARTIES`, `MPC_CHECK`) run before `langc` writes.
  `build/fhetool` and `build/mpctool` check each printed witness row
  independently, and `build/s7checktool` gives 44 negative E-5 and E-6
  rows (S7).
- The S7 gate rows: 13 FHE graphs with 111 plain evals, 32 MPC circuits
  with 288 plain evals, the guest grids of 38 FHE cases and of 39 MPC
  cases x 2 fields with 0 mismatches, and 2 pinned hashes of the JSON
  output bytes (S7).
- The RISC-V zkVM ELF target (`langc build PROG --riscv OUT`): writes a
  static RV64IM ELF64 image for SP1 `v6.3.1` (commit `6a674dddf`) with 4
  program headers (`.text`, `.rodata` holding the 288 B SHA-256 constants,
  `.bss` holding the 16 public-value bytes, `SHA_W` and heap, and the
  `NOTARY` `PT_NOTE` entry table), the hint page (one 4 KiB page above
  `.bss`, in no `PT_LOAD` segment) and the 6 pinned SP1 syscalls (`HALT`,
  `WRITE` on fd 13, `COMMIT`, `COMMIT_DEFERRED_PROOFS`, `HINT_LEN`,
  `HINT_READ`). Status is 0 (a result, with its value), 1 (`Refused`, a
  `Flag` word above 1; the value is 0) or 2 (a bad host call: a bad hint
  length or a bad entry index; the value is 0) (S8).
- The E-7 check (`build/rvtool`, modes `--check`, `--run`, `--no-hint`,
  `--raw-hint HEX`): validates the SP1 ELF layout and an allowlist of 30
  instruction forms: the 29 forms that the writer emits and `bltu`, plus
  the `ecall` prefix check, and runs the guest with fuel (`20000000`), a
  1 MiB stack, a 256 MiB segment load cap, the hint page guard and
  SHA-256 `COMMIT` verification. `build/rvchecktool` gives 28 check rows
  of the writer (S8).
- The S8 gate rows: `riscv: 44 modules checked`, `riscv emit: 44 modules`,
  `riscv refusals: 7 checked`, `riscv bytes: 2 outputs pinned, 0
  mismatches` (`natops.elf` and `algebra.elf`), `riscv bad rows: 71
  checked` (63 rows in `test/rvcheck/expect.txt`, 2 non-ELF or short-file
  checks, 6 `USAGE` rows), `riscv check rows: 28 checked`, and 15 clean
  `check-clang` commands. Each of the 24 mutants of the S8 kill suite
  turns a row red (24/24 killed, 0 survived) (S8).

## Remaining M0 work

1. S9 to S11: governance (O19 open) and the funding files.

## Known limits

- `langc eval` has a step limit (`EVAL_FUEL`, 20000000) and a depth limit
  (`EVAL_DEPTH`, 2000). These are host tool limits (`SPEC.md` O20).
- A fold over a run-time tree refuses with `REFUSE_RUNTIME_TREE`, and a
  function value at run time refuses with `REFUSE_RUNTIME_CLOSURE` (host).
- S4 types are not entry types on any target (non-`Nat`/`Flag`
  definitions are skipped during lowering), and IR lowering
  (`src/front/lower.c`, `REFUSE_LOWER`) refuses any residual S4 operation
  inside a lowered `Nat`/`Flag` entry before a writer runs, for each of
  the 5 run targets (Q-S5-2). Check and eval accept them.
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
- The FHE and MPC targets accept the entry shapes of `SPEC.md` section 7
  only (`FHE_ENTRY`, `MPC_ENTRY`). The FHE limits are 16 inputs, 4096
  nodes and 16 outputs (an entry gives 1 output). The MPC limits are 16
  shares, 64 triples, 16 bits, 4096 gates, 4096 Bristol gates and 1
  output. The evaluators are plain models: the host has no lattice
  arithmetic and no network protocol. The S7 operations stay refused on
  the 5 run targets (`REFUSE_LOWER`) and on the circuit targets
  (`CIRCUIT_LOWER`).
- The RISC-V writer limits are `RV_DEPTH_MAX = 200` (`RISCV_DEPTH`),
  `RV_LOCALS_MAX = 255`, `RV_INST_MAX = 1 << 22`, `RV_JAL_RANGE = 1 << 18`
  and `IR_HEAP_WORDS_MAX = 1 << 27` (`RISCV_LIMIT`), plus `REFUSE_LOWER`,
  `OOM` and `IO`. `langc build PROG --riscv OUT` unlinks `OUT` on failure.

## Open S8 items

- H1: a bad host call (a bad hint length or a bad entry index) gives
  `status = 2`, `value = 0` (Q-S8-2 named only 0 and 1).
- H2: the SP1 `v6.3.1` (`6a674dddf`) loader check is ACCEPTED
  (`elf.rs:320-324`), with the external-crate limits: the sources of the
  crates `elf` 0.7.4 (`minimal_parse`/`segments`/`symbol_table()?` with
  `e_shnum = 0`) and `rrs-succinct` 0.2.0 (bitfield extraction) are not on
  disk, and there is no end-to-end SP1 prover run.
- H3: the static frame limit is 255 locals (`RV_LOCALS_MAX = 255`).
- O1: `IR_HEAP_WORDS_MAX = 1 << 27` permits up to 1 GiB of `.bss`, which
  SP1 expands into 2^27 `memory_image` / VK entries (`elf.rs:320-324`,
  `program.rs:170-193`; cost observation, not loader acceptance).

## Internal boundaries

`src/front/` holds the lexer, the parser, the checker (`check.c`), the
evaluator (`eval.c`) and the Wasm lowering (`lower.c`). `src/base/` holds
the field arithmetic (`field.c`), SHA-256 (`sha256.c`) and the Merkle
mountain range (`merkle.c`); the `BASE` group of the `Makefile` also links
`src/db/fr.c`, `src/db/poseidon2.c` and `src/db/tree.c`. `src/db/` holds
the database verbs (`db.c`, `store.c`, `export.c`, `query.c`).
`src/c99.c`, `src/native.c`, `src/esm.c` and `src/riscv.c` (with
`src/riscv.h`) write the C99, native, ES module and RV64IM ELF64 targets
from the IR. `test/ubtool.c` and `test/esmtool.c` are the scanners,
`test/run-esm.mjs` runs an ES module on the grid, `test/rvtool.c` is the
E-7 checker and RV64IM runner (`test/rvcheck/expect.txt` holds 63 bad
rows), and `test/rvchecktool.c` gives the 28 writer check rows.
`src/cir.h` is the constraint IR, `src/front/circuit.c` lowers each
`zkProve` relation to it and holds `cir_check`, and `src/plonkish.c` and
`src/air.c` print it. `test/sattool.c` checks the printed JSON
(`test/satcheck/`, `test/aircheck/`), and `test/cirtool.c` gives the
negative E-4 rows. `test/circuit-bad/` holds the circuit refusals and
`test/circuit-grid/` holds the guest grids. `test/circuit-pub/` holds
the circuits with more public scalars than base AIR rows. `test/gate.sh` also checks
the circuit, plonkish, sat, air, circuit grid, circuit pub, circuit bytes and cir
unsat tables.
`src/fhe.h` is the FHE op graph, `src/front/fhe.c` lowers each entry to
it and holds `fhe_check`, and `src/fhe.c` prints it. `src/mpc.h` is the
MPC circuit, `src/front/mpc.c` lowers each entry to it and holds
`mpc_check`, and `src/mpc.c` prints it. `test/fhetool.c` and
`test/mpctool.c` check the printed JSON (`test/fhecheck/`,
`test/mpccheck/`), and `test/s7checktool.c` gives the negative E-5 and
E-6 rows. `test/fhe-bad/` and `test/mpc-bad/` hold the refusals, and
`test/fhe-grid/` and `test/mpc-grid/` hold the guest grids.
`test/gate.sh` also checks the fhe, mpc, s7 bytes, s7 check, riscv,
riscv emit, riscv refusals, riscv bytes, riscv bad rows and riscv check
rows tables.
`test/gate.sh` checks the example, parse, check, eval, ir, wasm, c99, ub,
ubsan, native, esm, riscv, differential and db tables, and the S4 refusal on
each target (`test/ir/s4-op.lang`). A program cannot use `Nat` arithmetic in guest
mode (`REFUSE_KIT`).

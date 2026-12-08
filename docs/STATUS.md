# notary-lang status

The build implements slices S1 to S9 of `docs/PLAN.md` section 9. S9 (the
Governance target, the pure integer `NMOD` v1 engine, the deterministic
genetic algorithm, the `GovProof` PLONKish circuit and the R4 `amend`
transaction) is complete on 2026-12-07. Slices S10 and S11 (the funding
files) are not started.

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
- Core Governance types and operations (`VIS_GUEST`): `Model bytes
  max_tok`, `Prompt`, `Genome`, `Fitness`, `Seed`, `GovProof` and
  `GovRefusal`, with 16 surface operations (`mkModel`, `mkPrompt`,
  `promptBytes`, `mkGenome`, `genomeBytes`, `genomeName`,
  `seedFromRoot`, `infer`, `score`, `govSelect`, `govCrossover`,
  `govMutate`, `govEvolve`, `govProve`, `govVerify`, `govAmend`).
  Static E-8 and E-9 checks enforce `GOV_MODEL_SIZE`, `GOV_MEM` and
  `GOV_LIMIT`. `langc eval` provides an ideal digest model, and
  non-governance IR lowering refuses all 30 governance operations with
  `REFUSE_LOWER` (S9).
- The pure integer `NMOD` v1 engine (`src/gov/model.h`,
  `src/gov/model.c`), the `SCORER` v1 integer MLP and deterministic
  genetic algorithm (`src/gov/ga.h`, `src/gov/ga.c`), and the single
  BN254 `notary-plonkish` v1 `GovProof` circuit (`src/gov/proof.h`,
  `src/gov/proof.c`). Model loading uses single-copy streaming I/O with
  chunked SHA-256 (`src/base/sha256.h`, `src/base/sha256.c`), and
  `nmod_infer` sizes its KV cache to `kv_seq` positions. `GovProof`
  proves all `pop` MLP evaluations, elitist argmax selection and the
  commit gate within `k <= 16` (measured: `8/4/4 -> 237` rows,
  `64/29/32 -> 63,429 <= 65,530` rows, `64/30/32 -> 65,605` refused
  with `GOV_PROOF`) (S9).
- The Governance target and amendment verb (`src/front/gov.h`,
  `src/front/gov.c`, `src/main.c`): `langc --model PATH --scorer PATH
  build PROG --gov OUT` (10th build target, atomic temp file and rename,
  3-line `notary-gov` v1 JSON with embedded `notary-plonkish` v1 on line
  2) and `langc [--db PATH] --model PATH --scorer PATH amend PROG`
  (steps 1 to 3 before database open; step 4 R4 `store_add` and
  `add_recheck` atomic commit or rollback with `GOV_AMEND`) (S9).
- The Governance verification tools: `build/govtool` (`test/govtool.c`,
  independent verifier linking only `sha256.c`, `fr.c`, `field.c` and
  `front/base.c`) and `build/govchecktool` (`test/govchecktool.c`, 60
  default checks and 25 `--check-rows` checks) (S9).
- The S9 gate rows: `examples: 42`, `parse refusals: 21`, `check
  refusals: 239`, `kit-only refusals: 10`, `evals: 265`, `ir: 42`, `ir
  refusals: 10`, `db rows: 23`, `gov model: 60 checks`, `gov emit: 3
  modules`, `gov repeat: 2 runs bit-exact`, `gov amend: 2 good / 5 bad
  refused`, `gov refusals: 20 checked`, `gov verify: 3 valid (govtool +
  sattool)`, `gov bytes: 2 outputs pinned, 0 mismatches`, `gov bad rows:
  32 checked` and `gov check rows: 25 checked`. Each of the 42 mutants
  of the S9 kill suite fails a gate row (42/42 killed, 0 survived), and
  `make check` and `fronttool` pass with 0 failures (S9).

## Remaining M0 work

1. S10 and S11: the funding files.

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
- Governance static limits (E-8 and E-9): `GOV_MODEL_BYTES_MAX =
  3,000,000,000` (`GOV_MODEL_SIZE`), `GOV_MAX_TOKENS = 256`,
  `GOV_POP_MAX = 32`, `GOV_GENS_MAX = 64`, `GOV_NAME_MAX = 255`
  (`GOV_LIMIT`), `GA_SRC_MAX = 4096`, `NMOD_LAYER_DIM_CAP = 57,344`,
  `GA_DIN_MAX = 64`, `GA_H_MAX = 64`, `GOV_SCORER_MAX_BYTES = 4306`,
  `GOV_PROOF_FLOOR_MAX = 2^34` (`17,179,869,184`), `GOV_PROOF_ROWS_MAX =
  65,530` (`GOV_PROOF`) and `GOV_PEAK_MEM_MAX = 4,000,000,000` B
  (`GOV_MEM`; at `max_tok = 256` and `pop = 32`, the largest admitted
  model is `2,998,904,832` B and `2,998,904,833` B refuses).
  Non-governance IR lowering refuses all 30 governance operations
  (`REFUSE_LOWER`). `langc build --gov` unlinks its temp file on failure.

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

## Open S9 items (non-USER decisions)

- D1: `langc eval` provides the ideal digest model of governance (a
  `Model` value is a SHA-256 handle, not weights), following the S4 ZK
  precedent. The real `NMOD` engine runs in `build/govchecktool`,
  `build --gov` and `amend`.
- D2: E-8 constants and peak memory formula: `GOV_PEAK_MEM_MAX =
  4,000,000,000` B, `peak = model + 1,048,576 + (4097 + max_tok) *
  229,376 + pop * 16,384 + 1,048,576`, and `NMOD_LAYER_DIM_CAP = 57,344`
  (`n_layers * dim <= 57,344`).
- D3: the surface builtin name for `OP_AMEND` is `govAmend` (not
  `amend`), because the existing orbit-lang DAO kernel prelude
  (`kernel/dao.lang`) defines `def amend`. The CLI subcommand remains
  `langc [--db PATH] amend PROG`.
- D4: the model and scorer files bind via two global options,
  `--model PATH` and `--scorer PATH`. Both options are legal only with
  `build --gov` and `amend` (both required there; `USAGE` otherwise).
- D5: `r4_ok` in `GovProof` proves standalone validity of the winner.
  Score, floor and proof checks run before database open, and
  `store_add` is the single atomic R4 commit step with no edit to
  `src/db/store.c` (alternative: a pre-commit hook in `store_add`).
- D6: `build/govtool` accepts `--model PATH --scorer PATH BUNDLE` (flags
  in any order) and links only `test/govtool.c`, `src/base/sha256.c`,
  `src/db/fr.c`, `src/base/field.c` and `src/front/base.c`, independent
  of `langc` and `src/gov/`.
- D7: `test/govcheck/` holds `expect.txt` and small standalone JSON
  negative fixtures covering all 7 `GOV_*` codes without committing
  large blobs, paired with runtime mutations of real generated bundles
  in `test/gate.sh`.
- D8: `gov verify` validates generated bundles with `build/govtool` and
  cross-checks each extracted line 2 `notary-plonkish` JSON with
  `build/sattool`. `gov bytes` pins deterministic SHA-256 digests of two
  generated outputs.
- D9: `build/govchecktool` keeps its default mode (`gov model: 60
  checks`) intact and adds `--check-rows` (`gov check rows: 25 checked`)
  for in-process checks of E-8 peak memory, streaming load and proof
  bounds.
- D10: single-copy streaming `NMOD` load (F1 fix, option A) loads chunks
  (`<= 65,536` B) directly into model buffers with chunked SHA-256,
  keeping live heap at `model + <= 64 KiB` with no E-8 formula change.
  The USER can overrule with option B (count `2 * model` in E-8, which
  reduces the largest admitted model to about `1,499,452,416` B).

## Internal boundaries

`src/front/` holds the lexer, the parser, the checker (`check.c`), the
evaluator (`eval.c`), the Wasm lowering (`lower.c`) and the Governance
driver (`gov.h`, `gov.c`). `src/base/` holds the field arithmetic
(`field.c`), SHA-256 (`sha256.h`, `sha256.c`, including the streaming
`Sha256Ctx` API) and the Merkle mountain range (`merkle.c`); the `BASE`
group of the `Makefile` also links `src/db/fr.c`, `src/db/poseidon2.c`
and `src/db/tree.c`. `src/db/` holds the database verbs (`db.c`,
`store.c`, `export.c`, `query.c`).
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
`src/gov/` holds the `NMOD` v1 loader and pure integer inference engine
(`model.h`, `model.c`), the `SCORER` v1 MLP and deterministic genetic
algorithm (`ga.h`, `ga.c`), and the `GovProof` PLONKish circuit builder
(`proof.h`, `proof.c`). `src/front/gov.h` and `src/front/gov.c` drive
`build --gov` and `amend`. `test/govtool.c` is the independent bundle
verifier, `test/govchecktool.c` runs the 60 default checks and 25
`--check-rows` checks, `test/gov/` holds the tiny fixtures
(`fixture.nmod`, `fixture.scorer`) and guest programs, and
`test/govcheck/` holds the negative JSON fixtures and `expect.txt`.
`examples/gov.lang` is the S9 example, `test/db/s9-roundtrip.lang` checks
database roundtrip of S9 forms, and `test/ir/gov-val.lang` checks
non-governance IR refusal.
`test/gate.sh` also checks the fhe, mpc, s7 bytes, s7 check, riscv,
riscv emit, riscv refusals, riscv bytes, riscv bad rows, riscv check
rows, gov model, gov emit, gov repeat, gov amend, gov refusals, gov
verify, gov bytes, gov bad rows and gov check rows tables.
`test/gate.sh` checks the example, parse, check, eval, ir, wasm, c99, ub,
ubsan, native, esm, riscv, differential and db tables, and the S4 refusal on
each target (`test/ir/s4-op.lang`). A program cannot use `Nat` arithmetic in guest
mode (`REFUSE_KIT`).

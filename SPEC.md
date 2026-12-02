# notary-lang specification (draft)

Status: draft before milestone M0. `notary-lang` is a working name.

Fill each section. The quoted line under each heading says what to write
there. Delete the quoted line when the section is complete.

## 1. Purpose

notary-lang is a language for an off-chain, append-only public record of
content hashes. One codebase gives the protocol of the record: the append
and its ZK proofs, the encrypted submission queue (FHE), the shared keys
(MPC) and the governance that amends the rules (`design/DESIGN.md`
section 1; `docs/PLAN.md` section 5).

The compiler `langc` checks each definition. It refuses each definition
that can cause a run-time error (PLAN R1, `docs/PLAN.md` section 2). A
codebase is one SQLite database of checked definitions. The key of a
definition is the hash of its syntax tree (`docs/PLAN.md` section 3).
Source text is an input format and an export view. The compiler writes
the targets of `docs/PLAN.md` section 7. Today the kit writes only a Wasm
MVP module with no trap opcode (S2). The host is TinyCC (`PIN`).

Its type formers are F1 to F15 of `formers/FORMERS.md`, read as cell
monads and their duals (`docs/PLAN.md` section 4). Its core data types and
core operations are only the types and operations of `design/DESIGN.md`
(the design). `docs/PLAN.md` section 5 holds the draft list.

## 2. Programs

Today a program is one file: a sequence of definitions with `--` comments.

```
def NAME : TYPE := TERM
```

The compiler refuses these host forms in a program (`formers/tcc-wasm.md`;
`test/check/expect.txt` gives the codes):

| Kit rule | Form | Code |
|---|---|---|
| R1 | a `family` declaration | `REFUSE_DATA` |
| R2 | an `axiom` declaration | `REFUSE_AXIOM` |
| R3 | `def rec`, or a definition that uses itself or a later definition | `REFUSE_REC` |
| R4 | a core name, a domain name, a reserved name or a repeated name | `REFUSE_NAME` |

The kit rules R1 to R4 are not the requirements of `docs/PLAN.md`. In this
file "PLAN R1" is the requirement that no accepted definition has a
run-time error. S2 adds the code `REFUSE_TRAP` for an operation with an
open no-trap obligation (`docs/PLAN.md` section 9).

The lexer also refuses a string literal (`test/parse/string.lang`) and a
Nat literal above 2^64 - 1 (`LEX_NAT_RANGE`). Thus a program cannot add a
data type, an unproved fact or general recursion. Recursion comes only
from `fold` and `unfold` (F6, F7). The compiler writes the target; a
program cannot.

The unit is the codebase database, not the file (`docs/PLAN.md` section 3;
slice S3). The database is `notary.db` in the current directory, or the
file that `--db PATH` gives. `langc add FILE` parses, checks and inserts
the definitions of one file in one transaction. `langc export DIR` writes
the text views. `langc rename OLD NEW` changes one name and keeps the
hash. `langc query FORM ARG` reads the database (`README.md` section
"Codebase verbs").

The domain file `domain/domain.lang` gives the fixed first definitions.
Today it holds the kit sample (`Color`, `Item`, `Stack`, `Tree`, `Lot`).
The fixed first definitions of notary-lang: not ruled (slice S4).

## 3. Type formers

The type formers are F1 to F15 of `formers/FORMERS.md`. This language uses
the tcc-wasm column of the realization matrix. `formers/tcc-wasm.md` gives
the host form of each former.

| ID | Status on tcc-wasm | Effect on this language | Open item |
|---|---|---|---|
| F15 | PARTIAL: only the domain file declares an indexed family; a constructor takes the indices first; no field type refers to an index; the index erases on Wasm | `Fin n`, `Bytes n` and `Share n` (section 5) need an index. The host form of each: not ruled (slices S4, S7) | O15 |
| F6 | DONE with a host limit: a fold over a run-time tree refuses with `REFUSE_RUNTIME_TREE` | The record is a Merkle mountain range (a tree). Its run-time form: not ruled (slice S4) | O15 |
| F9 | DONE with a host limit: a function value at run time refuses with `REFUSE_RUNTIME_CLOSURE` | The entries are first order | none |
| F12, F13 | DONE: `Path A x y`, `PathP` and the interval `I`; `refl`, `sym`, `cong` and `funExt` are builtins; `trans` (by `hcomp`) and `transport` (by `transp`) are guest definitions; a path erases on Wasm | The Cubical TT kernel port of S2 gives paths (Q-S1-4). `Path` replaces `Eq` (Q-S2-4) | none |

PLAN R5 reads the formers as cell monads and their duals (`docs/PLAN.md`
section 4). Only finitary signatures are in (Q-S1-3). A family that is not
a cell monad refuses with `REFUSE_CELL` (reading, from restrict-lang).

S2 removed the one deviation from PLAN R1: an erased proof has no trap
flag (`formers/tcc-wasm.md`; `docs/PLAN.md` section 2).

## 4. Structures

- **Monad**: `pure`, `map`, `bind` on `Option`, `Sum E` and `List`.
- **Algebra**: `fold` on `Nat`, `List` and the domain families. `unfold`
  into `List`, with a `Nat` step limit.
- **Filterable**: `filter` on `Option` and `List`. `filter` on `Sum`
  refuses with `TYPE_MISMATCH` (`test/check/filter-sum.lang`).

The host does not give these carriers: the record (`Log`), the cofree
duals of PLAN R5, and each base type of section 5. `fold` on `Log`: not
ruled (slice S4).

## 5. Core types

The design gives the base types in one sentence (`design/DESIGN.md`
section 1, the paragraph "For base types and operations"). The groups
below are the draft of `docs/PLAN.md` section 5 (reading) with the S1
rulings. The slice of each group fixes its exact list.

| Type | Meaning (design section) | Definition |
|---|---|---|
| `Bool`, `Fin n`, `U32`, `U64`, `Bytes n` | Words: the data of the record and of the protocol (section 1) | Not ruled (slice S4). The kit has `Flag` and `Nat` (u64) today. |
| `F`, `F*` | The proof field and its nonzero elements (section 1) | `F` is the BN254 scalar field and Goldilocks (Q-S1-7). The definition hash uses BN254. Host form: not ruled (slice S4). Probe-forced: `Nat` is u64, so a BN254 element needs more than one word (`probe/CAPABILITY.md` section 4). |
| `Digest`, `Log`, `Root`, `Inclusion`, `Consistency` | The append-only public record of content hashes and its proofs (section 1) | The RFC 9162 shape over a Merkle mountain range (reading). Host form: not ruled (slice S4). |
| `Stmt`, `Witness`, `Proof` | ZK: a statement, its witness and a proof (section 1) | PLONKish (Halo2, KZG on BN254) and AIR (STARK, Goldilocks) from one constraint IR (Q-S1-6). Host form: not ruled (slices S4, S6). |
| `Pk`, `Sk`, `Bk`, `Ct` | FHE: the public key, the secret key, the bootstrap key and a ciphertext (section 1) | TFHE. One ciphertext holds one bit. No level index (Q-S1-8). Parameter set: not ruled (slice S7). |
| `Share n`, `MacKey`, `Triple`, `Abort` | MPC: a share among n parties, the MAC key, a Beaver triple and the abort result (section 1) | Dishonest-majority SPDZ with MACs. `Abort` has no party field (Q-S1-9). Host form: not ruled (slice S7). |
| `Model`, `Prompt`, `Genome`, `Fitness`, `Seed`, `GovProof` | Governance: the LLM, its input, a candidate amendment (reading), its score, the PRNG seed and the proof of governance (section 1) | The `Model` type carries the file size, at most 3,000,000,000 bytes (Q-S1-11). `GovProof` proves the inference of a small distilled scorer only (Q-S1-12). Host form: not ruled (slice S9). |

## 6. Core operations

The operations of `docs/PLAN.md` section 5 (reading). Each type is "not
ruled" until the slice of its group.

| Operation | Type | Meaning (design section) |
|---|---|---|
| The word arithmetic, compare, concat, slice by `Fin` | not ruled (slice S4) | One form for each operation. The checker discharges the no-overflow obligation, or it refuses (Q-S1-5; section 1). |
| add, sub, mul, inverse, equality on `F` | not ruled (slice S4) | The field operations. The inverse takes `F*`, so it has no zero case (section 1). |
| `append`, `root`, verify inclusion, verify consistency | not ruled (slice S4) | The record operations (section 1). |
| `prove`, `verify` | not ruled (slices S4, S6) | ZK. The input type of `prove` carries the relation proof, so each well-typed input has a witness that satisfies each constraint (E-4; section 1). |
| encrypt, decrypt, `not`, `and`, `or`, `xor`, `mux` | not ruled (slice S7) | The TFHE gates. A bootstrap follows each binary gate (Q-S1-8, E-5; section 1). |
| share, add, mul with a Beaver triple, open | not ruled (slice S7) | SPDZ. `open` checks the MAC and gives `Abort` on a bad MAC (Q-S1-9, E-6; section 1). |
| `infer`, select, crossover, mutate, `amend`, prove and verify a `GovProof` | not ruled (slice S9) | Governance. `infer` is deterministic and greedy, with a fixed token bound. An amendment is a codebase transaction (section 1; `docs/PLAN.md` section 6). |
| `natAdd`, `natMul` | `(a b : Nat) -> AddFits a b -> Nat`, `(a b : Nat) -> MulFits a b -> Nat` | Addition and multiplication require evidence that the result fits in a u64. |
| `addFits`, `mulFits` | `(a b : Nat) -> Option (AddFits a b)`, `(a b : Nat) -> Option (MulFits a b)` | Produce the evidence when the result fits and `none` on overflow. |
| `natSub`, `natEq`, `natLe` | `Nat -> Nat -> Nat`, `Nat -> Nat -> Flag`, `Nat -> Nat -> Flag` | Subtraction saturates at zero. Equality and order return a `Flag`. |

The roles (Q-S1-10): ZK proves each append and each amendment. FHE keeps
the submission queue encrypted until the order is fixed. MPC holds the
FHE decryption key and the tree-head signing key as SPDZ shares, and each
of the n parties must join.

## 7. Target and instance encoding

Today the compiler writes one Wasm module with no trap opcode
(`docs/host/README.md`;
`probe/CAPABILITY.md` sections 1 and 5). An entry is exported by its name.
Each parameter and each result is an i64. An entry with a `Flag`
parameter uses multi-value to return the status followed by the value.
Status 0 means success. Status 1 with value 0 means `Refused`.
Other entries return one i64. Types and universes erase. Proof
contents erase with no trap flag (S2). A `Proof` of the ZK
group is data, not an erased proof.

The targets of `docs/PLAN.md` section 7, with the slice of each:

| Target | Form | Slice |
|---|---|---|
| Wasm | the kit writer, with no trap opcode | S2 (Q-S2-1) |
| C99, native | portable source with unsigned fixed-width words; `langc build --native` compiles it with libtcc | S5 |
| ES module | `BigInt` words, no `throw` | S5 |
| PLONKish, AIR | one constraint IR, two printers | S6 |
| FHE op graph | a DAG of FHE operations | S7 |
| MPC circuit | circuit format open (Q-S7-2) | S7 |
| RISC-V zkVM ELF | an ELF for SP1 (Q-S1-13) | S8 |

An instance is a top-level definition whose type is a data type (F14).

| Type | Encoding |
|---|---|
| `Nat` | u64 in an i64 |
| `Flag` | 0 or 1 in an i64 |
| A data type | the heap form of `docs/host/README.md` |
| A definition hash | 32 bytes, big-endian (`docs/PLAN.md` section 3) |
| The base types of section 5 | not ruled (slices S4, S7, S9) |

## 8. Host and target

The host is TinyCC. `PIN`: tcc 0.9.28rc 2026-09-04 mob@0fb54300 (AArch64
Darwin), node v23.10.0, wasm-validate and wasm-objdump 1.0.39. The SQLite
amalgamation 3.54.1 is in `vendor/sqlite/`. TinyCC compiles it in one job with
the flags `SQLITE_FLAGS` of the `Makefile` (`PIN` has the list).
`-DSQLITE_DISABLE_INTRINSIC` is necessary: without it SQLite uses
`__uint128_t` on AArch64, and this tcc refuses the conversion (`sqlite3.c`
line 37317). `make probe-sqlite` builds and runs `probe/sqlite-probe.c`.
The probe makes the tables of the schema draft (`docs/PLAN.md` section 3),
writes one `defs` row in a `BEGIN IMMEDIATE` transaction, reads it back
and prints `PROBE OK sqlite 3.54.1 tables 5 defs 1 foreign_keys 0`.
The probe requires a fresh database path and checks that SQLite rejects
short hashes and text in the hash columns.

The S1 baseline in `probe/CAPABILITY.md` recorded one file per program,
arithmetic traps on u64 overflow, evaluator step and depth limits, and
family declarations restricted to the domain file. S2 adds `Path` and
requires overflow evidence for addition and multiplication.

S3 adds the codebase database (`src/db/`). The `Makefile` links the
SQLite 3.54.1 object of the probe into `build/langc` and `build/dbtool`.
Each open sets a busy timeout of 1000 ms, runs `PRAGMA foreign_keys = ON`
and reads it back; a value that is not 1 is a fault (O22). The schema is
the probe schema with `PRAGMA user_version = 1`. The key of a definition
is the Poseidon2 hash (BN254 scalar field, width 3; O16) of its canonical
tree bytes and the 32-byte hash of its type. `test/gate.sh` prints
`db rows: 15 checked`. The S1 probe baseline above (`foreign_keys 0`) does
not change: the probe opens a connection without the pragma.

Each module in the differential gate (`test/gate.sh`) passes
`wasm-validate`, `wasm-objdump -x` and the opcode scan in
`build/notraptool`. The Wasm and evaluator results must agree on each
case. A trap in either result fails the gate. Kit rule R2 prohibits
programs from declaring axioms.

## 9. Open items

O1 to O14 are the questions Q-S1-1 to Q-S1-14. `docs/PLAN.md` section 1
has the rulings, and `notary-lang-work/USER-ASK.md` section 5 has the USER
answers verbatim.

- O1. The slice order. RULED 2026-11-30 (USER): the order of the plan
  (Q-S1-1 (a)).
- O2. The definition hash. RULED 2026-11-30 (USER): Poseidon2 over the
  BN254 scalar field, with a version element first (Q-S1-2 (c)). Slice S3.
- O3. "Locally presentable". RULED 2026-11-30 (USER): finitary signatures
  only (Q-S1-3 (a)). Slice S2.
- O4. The kernel. RULED 2026-11-30 (USER): port the Cubical TT kernel of
  rampart-lang S2 (Q-S1-4 (a)). Slice S2.
- O5. The arithmetic form. RULED 2026-11-30 (USER): one form for each
  operation and a no-overflow obligation (Q-S1-5 (a)). Slices S2, S4.
- O6. The proof systems. RULED 2026-11-30 (USER): PLONKish (Halo2, KZG on
  BN254) and AIR (STARK, Goldilocks) from one constraint IR (Q-S1-6 (a)).
  Slice S6.
- O7. The field `F`. RULED 2026-11-30 (USER): the BN254 scalar field and
  Goldilocks; the hash uses BN254 (Q-S1-7 (a)). Slice S4.
- O8. The FHE scheme. RULED 2026-11-30 (USER): TFHE, one bit for each
  ciphertext, a bootstrap after each binary gate, no level index
  (Q-S1-8 (b)). Slice S7.
- O9. The MPC protocol. RULED 2026-11-30 (USER): dishonest-majority SPDZ
  with MACs; `Abort` has no party field (Q-S1-9 (b)). Slice S7.
- O10. The roles of ZK, FHE and MPC. RULED 2026-11-30 (USER): ZK for
  appends and amendments, FHE for the submission queue, MPC (SPDZ, all n
  parties) for the FHE decryption key and the tree-head signing key
  (Q-S1-10 (a)).
- O11. The model size. RULED 2026-11-30 (USER): 3,000,000,000 bytes at
  most (Q-S1-11 (a)). Slice S9.
- O12. The ZK proof of governance. RULED 2026-11-30 (USER): the
  `GovProof` proves the inference of a small distilled scorer only
  (Q-S1-12 (c)). Slice S9.
- O13. The zkVM. RULED 2026-11-30 (USER): SP1; S8 pins the release
  (Q-S1-13 (b)). Slice S8.
- O14. The funding files and the paid endpoint. RULED 2026-11-30 (USER):
  the account-wide `FUNDING.yml` and a native `langc serve` with
  placeholders (Q-S1-14 (a)). Slice S11.
- O15. The host form of each base type (a core type in C or a domain
  family) and the run-time form of the record tree. Not ruled (slice S4;
  FHE and MPC types slice S7; governance types slice S9).
- O16. The Poseidon2 instance (Q-S3-1). RULED 2026-12-01 (USER): the
  paper instance (Q-S3-1 (a)). The BN254 scalar field, width 3, R_F 8,
  R_P 56, S-box x^5, external matrix circ(2, 1, 1), internal matrix
  diag(1, 1, 2) plus the all-ones matrix, round constants from the Grain
  LFSR. The sponge has rate 2. The input is a version element 1, a length
  element (the byte count), then the bytes as 31-byte big-endian chunks.
  The KAT is `permute(0, 1, 2)` of the HorizenLabs reference. Slice S3.
- O17. The SPDZ offline phase (Q-S7-1). Not ruled (slice S7).
- O18. The MPC circuit form (Q-S7-2). Not ruled (slice S7).
- O19. The scorer bound and the rest of the `GovProof` statement
  (Q-S9-1). Not ruled (slice S9).
- O20. The step limit of the evaluator under PLAN R1. Probe-forced
  (`probe/CAPABILITY.md` section 3): `docs/PLAN.md` section 2 lists the
  stack depth, and it does not list the step limit. RULED (Q-S2-3): the
  step limit (`EVAL_FUEL`, 20000000 steps) and the depth limit
  (`EVAL_DEPTH`, 2000) of `langc eval` are host tool limits, not run-time
  errors of an accepted definition.
- O21. `Eq` and the path type after the kernel port. RULED (Q-S2-4):
  `Path` replaces `Eq`; the kernel has no `Eq` name.
- O22. Foreign keys. Probe-forced (`probe/sqlite-probe.c` prints
  `foreign_keys 0`): SQLite does not enforce the `REFERENCES` clauses of
  the schema draft until the connection sets `PRAGMA foreign_keys = ON`.
  RULED 2026-12-01 (USER): `langc` runs `PRAGMA foreign_keys = ON` on
  each open and reads it back; a value that is not 1 is a fault
  (Q-S3-2 (a)). The S1 probe baseline stays `foreign_keys 0`. Slice S3.

## 10. Milestones

The slices S1 to S11 of `docs/PLAN.md` section 9 are the milestones.

Status 2026-11-30: S1 is complete. The USER ruled O1 to O14.
`probe/CAPABILITY.md` is complete. The SQLite amalgamation probe gives
`PROBE OK` with tcc, and `test/gate.sh` has a row for it.

Status 2026-12-01: S2 is complete. The USER ruled O20 and O21. The
Cubical TT kernel port and the R1 checker give `REFUSE_TRAP`, the typed
`Refused` result and a Wasm module with no trap opcode. The gate checks
each module with `build/notraptool`, and a `trap` result fails the
differential row.

Status 2026-12-02: S3 is complete. The USER ruled O16, O22 and Q-S3-1 to
Q-S3-14. The codebase database has the schema, the Poseidon2 hash of the
canonical tree bytes, the verbs `add`, `export`, `rename` and `query`,
the re-check of the stored dependents on a same-type repoint and a busy
timeout of 1000 ms. `test/gate.sh` has 15 db rows, and the 8 mutants of
`notary-lang-work/s3/u5-mutants.md` each turn a row red (8 of 8 killed).
S4 is next.

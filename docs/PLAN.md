# notary-lang plan

This file holds the rulings, the reading of the no-runtime-error rule on the
tcc-wasm kit, the codebase database, the type formers, the base signature,
the governance design, the targets, the agent surface, the slices and the
open questions. `design/DESIGN.md` is the only source of the rulings. Each
row that says "reading" is not ruled. S1 rules it.

## 1. Rulings

- R1 (no runtime error). "the compiler should not accept anything that can
  lead to a runtime error, period." (DESIGN.md, section 1.)
- R2 (codebase database). A codebase is a database of typed, resolved,
  checked definitions in one portable file. The key of a definition is the
  hash of its syntax tree, with each reference replaced by the hash of its
  target and each inferred type resolved and stored. Names are metadata: a
  namespace maps names to hashes. The definition at a hash never changes. A
  rename repoints one name in constant time. (DESIGN.md, section 1.)
- R3 (text is input). The compiler parses and checks a text once. When the
  text passes, its definitions go into the database. Source files are views
  that `langc` exports for Git, editors and scanners. (DESIGN.md, section 1.)
- R4 (transactions). A change adds a new definition and repoints its name.
  Same type: the dependents are rehashed without a new type check, and the
  affected tests, contracts and proofs must pass before the commit. New
  type: the commit waits until each affected dependent is updated and
  checked. No reader sees a state between two commits. A failed
  transaction names the definition, contract or type constraint at fault.
  Agents query callers, types, dependents and signature matches.
  (DESIGN.md, section 2.)
- R5 (type formers). Only cell monads and their duals in a locally
  presentable locally cartesian closed (infinity,1)-category, as Cubical
  Type Theory realizes them. (DESIGN.md, section 1.)
- R6 (base types). Only what an off-chain ZK + FHE + MPC protocol needs for
  an append-only public record of content hashes. An LLM of at most 3 GB on
  disk governs the protocol. It uses genetic algorithms for each future
  amendment and gives ZK proofs of its governance. (DESIGN.md, section 1.)
- R7 (host). TinyCC. PIN: tcc 0.9.28rc 2026-09-04 mob@0fb54300. Kit:
  lang-template `hosts/tcc-wasm` at 5265a2a.
- T1 (run targets). Native through TinyCC, a Wasm module, portable C99
  source and a JS ES module (DESIGN.md section 4, Q1).
- T2 (direct emit forms). PLONKish and AIR circuits, a RISC-V zkVM ELF, an
  FHE op graph and an MPC circuit (DESIGN.md section 4, Q2).
- T3. No EVM target. The record is off-chain.
- T4 (database engine). The SQLite amalgamation, built by TinyCC. Turso
  reads the SQLite file format. The Turso engine is Rust, so the TinyCC host
  cannot build it.
- T5. The name is notary-lang.
- A1. The agent criteria of DESIGN.md section 3 are deliverables. Section 8
  places each one.

The S1 rulings (USER 2026-11-30; the labels are verbatim in
`notary-lang-work/USER-ASK.md` section 5):

- Q-S1-1. "Plan order (Recommended)". (a): the slices run in the order of
  section 9. The kernel port and the R1 checker (S2) come before the
  codebase database (S3).
- Q-S1-2. "Poseidon2 over F". (c): the definition hash is Poseidon2 over
  the BN254 scalar field (Q-S1-7), so a circuit can open a definition. The
  first element of the hash input is a version element. Q-S3-1 fixes the
  parameters and the encoding of the syntax tree into field elements.
- Q-S1-3. "Finitary only (Recommended)". (a): "locally presentable" admits
  only finitary signatures (finitely many generators, each of finite
  arity), on top of the restrict-lang cell-monad reading (section 4). Else
  `REFUSE_CELL`.
- Q-S1-4. "Port rampart S2 (Recommended)". (a): notary-lang ports the
  Cubical TT kernel of rampart-lang S2.
- Q-S1-5. "No-overflow proof (Recommended)". (a): one form for each
  operation, with a no-overflow obligation that the checker discharges or
  that the program proves. Else `REFUSE_TRAP` with a fix hint.
- Q-S1-6. "Both from one IR (Recommended)". (a): PLONKish for Halo2 (KZG on
  BN254) and AIR for a STARK on Goldilocks. One constraint IR feeds both
  printers.
- Q-S1-7. "BN254 + Goldilocks (Recommended)". (a): `F` has two instances,
  the BN254 scalar field (PLONKish) and Goldilocks (AIR). The definition
  hash uses the BN254 scalar instance (the default that the option text
  gave; the USER gave no note).
- Q-S1-8. "TFHE". (b): TFHE. A ciphertext holds one bit, and a bootstrap
  follows each binary gate. The ciphertext type has no level index (E-5).
- Q-S1-9. "SPDZ, dishonest major.". (b): dishonest-majority SPDZ shares
  with MACs over `F`. A bad MAC gives `Abort`, but SPDZ does not name the
  party that cheated, so `Abort` has no party field (E-6). Q-S7-1 fixes the
  source of the Beaver triples and the MAC key shares (the offline phase).
- Q-S1-10. "Plan roles (Recommended)". (a): ZK proves each append and each
  amendment. FHE keeps the submission queue encrypted until the order is
  fixed, so an operator cannot censor by content. MPC holds the FHE
  decryption key and the tree-head signing key as shares. With Q-S1-9,
  each of the n parties must join to decrypt or to sign: one party can
  stop the record (liveness), but no group smaller than n learns a key.
- Q-S1-11. "3 x 10^9 bytes (Recommended)". (a): the `Model` bound is
  3,000,000,000 bytes on disk.
- Q-S1-12. "Small distilled scorer". (c): the ZK proof of governance proves
  the inference of a small distilled scorer model only. The 3 GB model
  makes the candidates (mutation and crossover); its inference has no
  proof. Q-S9-1 fixes the scorer size bound and whether the proof also
  covers the selection and the commit gate (RULED 2026-12-07: it does,
  section 10).
- Q-S1-13. "SP1". (b): the ELF writer targets the SP1 zkVM: its RISC-V ISA
  and its syscall set, at the SP1 release that S8 pins. CLOSED 2026-12-07
  (S8, `SPEC.md` O13): SP1 `v6.3.1` (commit `6a674dddf`), RV64IM ELF64.
- Q-S1-14. "Defaults for now (Recommended)". (a): until the USER supplies
  the prices, the payee address, the facilitator, the entity and the
  channels, the account-wide `MavenRain/.github/FUNDING.yml` applies. The
  x402 endpoint is a native `langc serve` built by TinyCC, with placeholder
  values.
- Q-S2-5. Carried with the S2 port from rampart-lang Q-S0-22 (a). The USER
  confirmed it with Q-S2-8 (2026-11-30). (a): R1 makes a trap a failure on
  each target. S2 changes the differential row of `test/gate.sh` for Wasm:
  a `trap` result is a failure. S5 does the same for C99, native and the ES
  module.

## 2. The reading of R1 on the tcc-wasm kit

The kit traps today. bylaw-lang seeded from the same kit pin, and its
`docs/PLAN.md` section 2 lists the ten trap sites (T-1 to T-10: overflow in
`natAdd` and `natMul`, the lazy trap flags, `IR_STMT_TRAP`, `memory.grow`,
argument decode, `br_table` range, filler `unreachable`, the guarded
`i64.div_u`, stack depth, the `trap` result of `eval`). notary-lang removes
the same ten sites in the same way (reading). The gate proves the result on
each Wasm module with an opcode scan of the code section. T-9 (stack depth)
has a static bound in S2 (Q-S2-13): the writer has one `call`, to function
0 (the leaf allocator), so the call depth is at most 2, and
`build/notraptool` refuses each other `call`. The cost record has no depth
field.

R1 also applies to each new target and each new base type (reading):

| # | Runtime error class | Removal |
|---|---|---|
| E-1 | Undefined behavior in the C99 and native output (signed overflow, shifts out of range, aliasing) | The C emitter uses fixed-width unsigned types only. Each shift count is a literal or masked. A UB scan of the emitted C is a gate row. |
| E-2 | A thrown exception in the ES module | The emitter uses `BigInt` for words and has no `throw`. A scan for `throw` and for `JSON.parse` outside a guarded decode is a gate row. |
| E-3 | Database I/O failure (disk full, lock, corrupt file) | Each database call returns a sum (`Ok`, `Busy`, `Full`, `Corrupt`). The checker refuses a match that does not handle each arm. |
| E-4 | An unsatisfiable circuit for a well-typed input | Witness generation is total. The checker proves that each constraint holds for the witness of each well-typed input (the constraint obligation of Q-S1-6). |
| E-5 | FHE decryption failure from noise growth | TFHE (Q-S1-8): a bootstrap follows each binary gate, so the noise never grows past one gate. The parameter set is fixed, and the checker proves the one-gate noise bound for it. |
| E-6 | MPC abort (a party leaves or cheats) | Abort is a typed result (`Abort`), not a failure. SPDZ (Q-S1-9) detects a bad MAC but does not name the party. |
| E-7 | A trap in the zkVM guest | The ELF comes from the same no-trap IR. The guest has no `ecall` except the 6 pinned SP1 syscalls (`HALT`, `WRITE`, `COMMIT`, `COMMIT_DEFERRED_PROOFS`, `HINT_LEN`, `HINT_READ`), checked by `build/rvtool` against an allowlist of 30 instruction forms: the 29 forms that the writer emits and `bltu` (Q-S1-13, S8). |
| E-8 | Out of memory in the LLM or the genetic algorithm | The model size (3 GB at most) and the population size are static. The checker proves a peak memory bound for each entry. |
| E-9 | Divergence (a loop that does not end) | Recursion is structural only. Each genetic algorithm run has a fixed number of generations. |

## 3. The codebase database

Reading, ruled in S1. The file is one SQLite database (`notary.db`).

| Table | Rows |
|---|---|
| `defs` | `hash` (key), `kind` (term, type, test, contract, proof), the canonical syntax tree, the resolved type hash |
| `refs` | `from_hash`, `to_hash`: one row for each reference |
| `names` | `namespace`, `name`, `hash`: the only mutable table except `checks` |
| `checks` | `hash`, `kind` (typed, test, contract, law), the verdict and the cost |
| `txlog` | one row for each commit: the repointed names, the new hashes, the counts |

- The hash input is the canonical syntax tree (the `langc fmt` form), with
  each reference replaced by the target hash and each type resolved. The
  hash function is Poseidon2 over the BN254 scalar field (Q-S1-2, Q-S1-7).
  A hash is stored as 32 bytes, big-endian.
- `langc add FILE` parses, checks and inserts in one transaction (`BEGIN
  IMMEDIATE` to `COMMIT`). A failure is `ROLLBACK` plus one JSON fault that
  names the hash, the name and the constraint.
- Same type: the transitive dependents get new rows with new hashes and the
  stored types. Only the affected tests, contracts and proofs run again.
- New type: the commit refuses until the same transaction holds a new
  version of each affected dependent.
- `langc export DIR` writes one text view per namespace. `langc add` reads
  the view back to the same hashes (a gate row).
- Queries: `callers`, `dependents`, `type`, `find-by-signature` (an index
  on the type hash of the normalized signature).

S3 rulings (2026-12-01, USER; `notary-lang-work/USER-ASK.md`):

- Q-S3-1. The Poseidon2 instance of the paper: the BN254 scalar field,
  width 3, sponge rate 2. The input is a version element 1, a length
  element, then the bytes as 31-byte big-endian chunks. The KAT is
  `permute(0, 1, 2)` of the HorizenLabs reference (`SPEC.md` O16).
- Q-S3-2. Each open runs `PRAGMA foreign_keys = ON` and reads back 1, else
  a fault (`SPEC.md` O22).
- Q-S3-3 and Q-S3-5. The hash input is the canonical binary Core tree
  (node tags, de Bruijn indices, the 32-byte hash of each reference, no
  names, no comments). The definition hash is the Poseidon2 hash of the
  term bytes and the 32-byte type hash. The type is a `defs` row of kind
  `type`.
- Q-S3-4. The verbs are `add`, `export`, `rename` and `query` (`name`,
  `hash`, `refs`, `dependents`, `history`), with `--db PATH`; the default
  is `notary.db` in the current directory. There is no raw SQL.
- Q-S3-6. A same-type repoint checks each stored transitive dependent again
  through the export text, and refuses on a failure.
- Q-S3-7 to Q-S3-12. `txlog` has the columns `verb` and `names`
  (`user_version` 1). `query` prints one JSON object on each line. The
  busy timeout is 1000 ms, then a fault with the constraint `busy`.
  `query dependents` gives the transitive named dependents in sorted
  order. `rename` checks the exported program for bad names.
- Q-S3-13 and Q-S3-14. The mutant set has 8 mutants (the `ROLLBACK`
  mutant has one site in `src/db/store.c`). Gate row (12) pins the hash
  lines of `test/db/base.lang` (encoding version 1), so a change of the
  chunk order or of the version element turns it red. Each mutant turns a
  gate row red (8 of 8).

S10 added `fmt`, `callers`, `type`, `find-by-signature` and `mcp`
(section 8).

## 4. The type formers

R5 is restrict-lang R1 with more words. The restrict-lang reading carries
over (restrict-lang `docs/PLAN.md` section 2, row CM: a `family` with a
type parameter, the parameter is the one field of one generator, and each
other field is closed base data, the family at its own parameters, or a
path in it; else `REFUSE_CELL`). The duals are the cofree forms. The added
words are read as follows (ruled, Q-S1-3): the cubical model gives the
locally cartesian closed structure (Pi, Sigma, paths), and "locally
presentable" admits only finitary signatures (finitely many generators,
each of finite arity). rampart-lang S2 ported a Cubical TT kernel to this
kit. notary-lang ports the same kernel (ruled, Q-S1-4).

## 5. The base signature

The groups follow R6 and the S1 rulings (section 1). A row is in only if
the protocol of R6 needs it. S4 implements the first four groups (words,
field, record and ZK) with check and eval. S7 implements the FHE and MPC
groups with check and eval (Q-S7-1 and Q-S7-2 of
`notary-lang-work/USER-ASK.md`). Slice S9 adds the governance group
with check and eval (Q-S9-2 to Q-S9-4). The surface name of `amend` is
`govAmend`, because `kernel/dao.lang` defines `amend` (decision D3; the
CLI command stays `langc amend`).

| Group | Types | Operations |
|---|---|---|
| Words (S4) | `Bool`, `Fin n`, `U32`, `U64`, `Bytes n`, `AddFits`, `MulFits`, `SliceFits`, `NonZero` | `boolIf`, `boolNot`, `boolAnd`, `boolOr`, `boolXor`, `boolEq`; `u32Add`, `u32Mul`, `u32Sub`, `u32Div`, `u32Mod`, `u32Eq`, `u32Le`, `u32Lt`, `u32ToU64`, `u64ToU32` and the `u64` forms (polymorphic `AddFits`, `MulFits`, `NonZero`; saturating sub); `finAdd`, `finNeg`, `finOf`, `finToU64`, `finEq`, `finLt`; `bytesEmpty`, `bytesZero`, `bytesEq`, `bytesConcat`, `bytesAt` by `Fin n`, `bytesSlice` by `SliceFits`; decimal and `0x...` hex literals |
| Field (S4) | `FieldId` (`BN254`, `Goldilocks`), `F p`, `NonZero (F p)` | `fZero`, `fOne`, `fAdd`, `fSub`, `fMul`, `fNeg`, `fInv` on `NonZero (F p)`, `fEq`, `fFromU64`, `fFromBytes`, `fToBytes` |
| Record (S4) | `HashId` (`Sha256`, `Poseidon2`), `Digest h`, `Log h`, `Root h`, `Inclusion h`, `Consistency h` | `digestOf`, `digestBytes`, `digestEq`, `rootOf`, `rootBytes`, `rootEq`, `hashLeaf`, `hashNode`, `logEmpty`, `logSize`, `logAppend`, `logRoot`, `mkInclusion`, `mkConsistency`, `verifyInclusion`, `verifyConsistency` (RFC 9162 over an opaque O(log n) MMR) |
| ZK (S4; circuits S6) | `Stmt`, `Witness`, `Proof` | `mkStmt`, `stmtPub`, `mkWitness`, `witnessVal`, `proofBytes`, `proofFromBytes`, `proofEq`, `zkProve` (takes `r : Rel (stmtPub P s) (witnessVal W w)`), `zkVerify` (Poseidon2 statement-bound digest hiding the witness) |
| FHE (TFHE, Q-S1-8; S7) | `Pk`, `Sk`, `Bk` (bootstrap key), `Ct` (one bit) | `fheSk`, `fhePk`, `fheBk`, `fheEncrypt`, `fheDecrypt`, `fheNot`, `fheAnd`, `fheOr`, `fheXor`, `fheMux`; `fheAnd`, `fheOr`, `fheXor` and `fheMux` take the `Bk`, and a bootstrap follows each of these gates |
| MPC (SPDZ, Q-S1-9; S7) | `Share p n`, `MacKey p n`, `Triple p n` (party count `2 <= n <= 8`), `Abort` | `abort`, `mpcMacKey` and `mpcTriple` (the dealer constructors, section 10 Q-S7-1 (a)), `mpcShare`, `mpcAdd`, `mpcSub`, `mpcScale`, `mpcMul` (uses one `Triple`), `mpcOpen` (gives `Sum Abort (F p)`; `inl abort` on a bad MAC), `mpcCorrupt` (a bad MAC for the negative tests) |
| Governance | `Model`, `Prompt`, `Genome`, `Fitness`, `Seed`, `GovProof` | `infer` (deterministic, greedy, fixed token bound), select, crossover, mutate, `amend`, prove and verify a `GovProof` |

The roles of the three primitives (ruled, Q-S1-10): ZK proves each append
and each amendment. FHE keeps the submission queue encrypted until the
order is fixed, so an operator cannot censor by content. MPC holds the FHE
decryption key and the tree-head signing key as SPDZ shares (Q-S1-9: each
of the n parties must join).

S4 rulings (2026-12-02, USER; `notary-lang-work/USER-ASK.md`):

- Q-S4-1 (`SPEC.md` O15 and section 4). Words, Field, Record and ZK are
  core types in C (`VIS_GUEST`). `Log h` is an opaque O(log n) Merkle
  mountain range of at most 64 peak digests: no binary tree exists at run
  time, and `fold` on `Log` refuses with `TYPE_MISMATCH`.
- Q-S4-2 (`SPEC.md` section 2). `domain/domain.lang` keeps the Cubical TT
  prelude and the IR test families. The S4 base signature is core in C,
  not a domain family.
- Q-S4-3. Record supports both `Sha256` (exact RFC 9162 section 2.1 in
  `src/base/sha256.c`, verified against `transparency-dev/merkle` golden
  vectors) and `Poseidon2` (BN254 Fr, reusing `src/db/poseidon2.c`),
  selected by `HashId`.
- Q-S4-4. `F p` takes `p : FieldId` (`BN254` or `Goldilocks`), and
  `NonZero (F p)` is `F*` (`fInv` takes `NonZero (F p)`; literal zero
  refuses with `REFUSE_PARTIAL`). `0x...` hex literals check against
  `Bytes n`, `F p`, `NonZero (F p)`, `NonZero U32`, `NonZero U64`,
  `Digest h`, `Root h`, `Proof`, `U32` and `U64`; decimal literals above
  `2^64 - 1` stay `LEX_NAT_RANGE`.
- Q-S4-5. `AddFits`, `MulFits`, `fits`, `addFits`, `mulFits`, `NonZero`,
  `nonZero` and `nonZeroValue` are polymorphic across `U32` and `U64`
  (`Nat` stays kit-only). `u32Sub` and `u64Sub` saturate at zero.
  `bytesAt` indexes by `Fin n`, and `bytesSlice` takes `SliceFits`
  evidence (`sliceFits` and `fits`).
- Q-S4-6. `zkProve` checks `r : Rel (stmtPub P s) (witnessVal W w)` and
  emits a 32-byte Poseidon2 `Proof` digest over domain tag
  `notary.zk.proof.v1\0` and canonical quoted tree bytes of `P`, `W`,
  `Rel` and `pub` (hiding the witness value). `zkVerify` checks that
  binding. `src/db/export.c` `ex_next` also calls `ex_ready` on
  `defs[j].type` so type-only dependencies export in declaration order
  (gate db row (15)).

The S4 mutant set (`notary-lang-work/s4/u5-mutants.md`) has 14 one-site
mutants covering Words, Field, Record, ZK and `ex_next`. Each mutant
turns a gate row red (14 of 14 killed).

## 6. Governance

- The model is a file of at most 3,000,000,000 bytes (Q-S1-11). The
  checker reads its size from the `Model` type. A C99 inference engine in
  the style of llama2.c builds with TinyCC. llama.cpp is C++ and does not.
- An amendment is a codebase transaction (R4). The genetic algorithm keeps
  a population of candidate transactions. The LLM is the mutation and
  crossover operator. The fitness floor is the R4 commit gate. The PRNG
  seed comes from the current log root, so each run can be repeated.
- The ZK proof of governance (ruled, Q-S1-12 (c)): a proof of the
  inference of a 3 GB model is not practical with current provers. The
  `GovProof` proves the inference of a small distilled scorer model only.
  The scorer gives the fitness of each candidate. The 3 GB model has no
  inference proof. Q-S9-1 fixes the scorer size bound and the rest of the
  proof statement. S9 measured the bound (section 10).

## 7. Targets

| Target | Form | Gate row |
|---|---|---|
| Native | `langc build --native`: the C99 output compiled by libtcc in process | same results as eval on the grid |
| Wasm | the kit writer, with no trap opcode | opcode scan; differential grid, 0 mismatches |
| C99 | portable source, unsigned fixed-width words, no UB | UB scan; `cc -std=c99 -Wall -Werror` and tcc both build it |
| ES module | `BigInt` words, no `throw` | node gives the same results as Wasm on the grid |
| PLONKish, AIR | one constraint IR, two printers (columns, gates, copy constraints, lookups; trace and transition constraints) | the witness of each grid case satisfies each constraint |
| RISC-V zkVM ELF | static RV64IM ELF64 image for SP1 `v6.3.1` (commit `6a674dddf`, `--riscv OUT`, Q-S1-13 closed in S8) | `build/rvtool` checks the E-7 allowlist and runs the guest on the 5-way grid; `build/rvchecktool` runs 28 check rows |
| FHE op graph | a DAG of TFHE operations, with bootstraps after binary gates | a plain evaluator of the graph gives the eval results |
| MPC circuit | an arithmetic SPDZ circuit over `F p`, with a Bristol Fashion section for the boolean sub-parts (section 10 Q-S7-2 (a)) | a plain evaluator of the circuit gives the eval results |

S5 rulings (`notary-lang-work/USER-ASK.md`): Q-S5-1 accepts the S4 pin and
adds `.kanon-replies/` to `.gitignore`. Q-S5-2 emits the current IR only
on the 4 targets; the S4 base types stay refused on each target. Q-S5-3
gives `langc build PROG {-o|--c99|--esm|--native} OUT`, one target for
each call. Its original `$(CC)` host link has since been replaced by
TinyCC with the ELF archive `libtcc-tiny.a` (see `PIN`). Q-S5-4 gives
the C tools `build/ubtool` and `build/esmtool`, one clang UBSan grid run
and the 4-way grid. S5 mutants (`notary-lang-work/s5/u5-mutants.md`): 27
KILLED, 1 EQUIVALENT (`M1`, `nl_add` without `BigInt.asUintN`).

S6 rulings (`notary-lang-work/USER-ASK.md`): Q-S6-0 accepts the S5 pin
(`d49a6ef`, tree `a832de1f31fd`). Q-S6-1 gives the circuit scope: field
arithmetic, `fInv` with a `NonZero` inverse hint, `Bool` and the `U32`
and `U64` ranges by bits; Poseidon2, Merkle and SHA-256 gadgets give
`CIRCUIT_LOWER`. Q-S6-2 gives the `notary-plonkish` v1 JSON (field
`bn254-fr`) and the `notary-air` v1 JSON (field `goldilocks`). Q-S6-3
gives the E-4 obligation: `langc` evaluates each constraint on the built
witness before it writes (`CIRCUIT_UNSAT`). Q-S6-4 gives
`langc build PROG {--plonkish|--air} OUT`, BN254 only for `--plonkish`
and Goldilocks only for `--air` (`CIRCUIT_FIELD`), and the C tool
`build/sattool`. S6 mutants (`notary-lang-work/s6/u5-mutants.md`): 14
KILLED, 3 EQUIVALENT (`M07`, `M07b`, `M07c`, redundant
`CIRCUIT_UNCONSTRAINED` layers).

S7 rulings (`notary-lang-work/USER-ASK.md`): the S6 pin (`85f7d1c`, tree
`0c6eca30aeb1`) matched, so there is no Q-S7-0. Q-S7-1 gives the FHE
scope: the core types `Pk`, `Sk`, `Bk`, `Ct`, 10 operations, an explicit
`boot` node after each `and`, `or`, `xor` and `mux` gate, the parameter
set `tfhe-128-bin-v1` and the in-process E-5 check `fhe_check`
(`FHE_NOISE`). Q-S7-2 gives the MPC scope: the core types `Share p n`,
`MacKey p n`, `Triple p n`, `Abort` with its value `abort`, 9
operations, the dealer constructors in `langc` for eval and the test
grid only (section 10, Q-S7-1 (a)), the arithmetic SPDZ circuit with a
Bristol Fashion section (section 10, Q-S7-2 (a)) and the in-process E-6
check `mpc_check` (`MPC_CHECK`). Q-S7-3 gives the `notary-fhe` v1 JSON,
the `notary-mpc` v1 JSON and the codes `FHE_ENTRY`, `FHE_LOWER`,
`FHE_NOISE`, `FHE_CHECK`, `MPC_ENTRY`, `MPC_LOWER`, `MPC_PARTIES` and
`MPC_CHECK`. Q-S7-4 gives `langc build PROG {--fhe|--mpc} OUT` and the
C tools `build/fhetool`, `build/mpctool` and `build/s7checktool`. S7
mutants (`notary-lang-work/s7/u5-mutants.md`): 19 KILLED, 0 SURVIVED.

S8 (SP1 `v6.3.1`, commit `6a674dddf`, closing Q-S1-13 and `SPEC.md` O13):
`langc build PROG --riscv OUT` writes a static RV64IM ELF64 image from
the same no-trap IR (S4 and S7 ops stay `REFUSE_LOWER`), with 4 program
headers (`.text`, `.rodata` holding the 288 B SHA-256 constants, `.bss`,
and `NOTARY` `PT_NOTE`), the hint page (one 4 KiB page above `.bss`, in
no `PT_LOAD` segment), the 6 pinned SP1 syscalls and status 0/1/2 (H1).
`build/rvtool` checks the SP1 ELF layout and an allowlist of 30
instruction forms: the 29 forms that the writer emits and `bltu`, plus
the `ecall` prefix check, and runs the 5th target column (`riscv`) of
the differential grid (`2001 cases x 5 targets, 0 mismatches`).
`build/rvchecktool` gives 28 check rows of the writer. Limits: the
sources of the crates `elf` 0.7.4 and `rrs-succinct` 0.2.0 are not on
disk, and there is no end-to-end SP1 prover run (open items H1, H2, H3
and O1 are in `docs/STATUS.md`). S8 mutants
(`notary-lang-work/s8/u5-mutants.md`): 24 KILLED, 0 SURVIVED.

## 8. The agent surface

| Item | Place |
|---|---|
| One canonical form per operation, `langc fmt` | `src/fmt.c`; `fmt` is a fixed point on each example; the hash input |
| `langc check --json` with fix hints and counts (parsed, typed, laws discharged) | `src/main.c`, `docs/CHECK-JSON.md` |
| Database queries for agents (callers, dependents, type, signature match) | `langc query`, also as MCP tools |
| `SKILL.md` with 3 to 5 graded examples | `SKILL.md` |
| `langc mcp`, an MCP server in C | `src/mcp.c` (stdio JSON-RPC) |
| `AGENTS.md` and the README table of when to use the language | `AGENTS.md`, `README.md` (drafts in S0) |
| Token-count comparison against Python and Rust | `docs/TOKENS.md` |
| MCP registry entry, OpenAPI description, the price in the 402 response | `server.json`, `docs/openapi.yaml` |
| Paid verification tools ($0.01 to $0.20 for each call): check a circuit, query laws, verify a record proof | x402 endpoint (Q-S1-14) |
| `FUNDING.yml`, `funding.json`, `llms.txt`, `.well-known/ai-donate.json` | the repo root and `.github/` (Q-S1-14) |
| AgentFund milestones, human channels | USER accounts; the repo lists them |

S10 rulings. RULED 2026-12-07 (USER): the recommended answer for each
question.

- Q-S10-1 (`fmt`). A new printer of the surface syntax tree
  (`src/fmt.c`): `langc fmt PROG` prints to stdout, and `--check` is
  optional. The Q-S3-3 hash input (the binary Core tree of
  `src/db/tree.c`) does not change, and `langc add` gives the same
  hashes for a file and for its formatted text. The gate checks the
  fixed point on all 43 `examples/` files and on each `test/` program
  that parses.
- Q-S10-2 (`check --json`). One line of v1 JSON on stdout (schema
  `notary-check-v1`: `ok`, `counts` with `parsed`, `typed` and `laws`,
  and `diagnostics` with `code`, `def`, `message` and `hint`). The exit
  codes 0, 1 and 2 do not change. Each diagnostic code has one
  deterministic hint (the ruling named 80 codes; S10 closed with 84).
  `docs/CHECK-JSON.md` pins the additive-only stability rule.
- Q-S10-3 (`query` and `mcp`). The query forms `callers HEX` (direct, 1
  hop), `type HEX` (the type hash and the printed type) and
  `find-by-signature` (a type expression or a 64-hex hash, through the
  index `defs_type`). The MCP protocol is `2025-11-25` (the server
  negotiates `2024-11-05` to `2025-11-25`), with the read-only tools
  `check`, `fmt`, `query`, `callers`, `dependents`, `type` and
  `find_by_signature`. The R1 limits are 1 MiB for each line and each
  source, a depth of 32 and a 64 MiB arena for each request. The TinyCC
  tool `build/mcptool` tests the server over stdin and stdout.
- Q-S10-4 (the documents). `SKILL.md` has front matter and 5 graded,
  checked examples in `examples/skill/`. `AGENTS.md` and the README
  table are final. `docs/TOKENS.md` compares 4 matched tasks
  (`test/tokens/`, in notary-lang, Python and Rust). The pure C99 TinyCC
  tool `build/toktool` counts them with a deterministic ASCII
  pre-tokenizer of the `cl100k` style, UTF-8 bytes and lines. The gate
  verifies the table with no network, no Python and no node.

The last 4 rows of the table are not S10 work. S11 has the registry
entry, the OpenAPI description, the x402 endpoint and the funding files.

S11 rulings. RULED 2026-12-08 (USER): the recommended answer for each
question.

- Q-S11-0 (the pin). S11 builds on commit `215253e` (tree
  `679ed2bdf0aa`). The S11 documents session fact-checks each document
  that describes the Sigma print form. The `fmt` change of that commit
  gets no added audit.
- Q-S11-1 (the values). Per Q-S1-14 (a): a placeholder payee,
  facilitator, entity and prices, each marked as not real. The account
  file `MavenRain/.github/FUNDING.yml` stays the channel for humans.
- Q-S11-2 (`langc serve`). `--stdio` and `--port N` on `127.0.0.1` only,
  an optional `--config FILE`, `Connection: close`, no TLS, no threads
  and no fork. The x402 v2 wire format (a `PAYMENT-REQUIRED` base64 JSON
  header and the same JSON body, scheme `exact`, CAIP-2 `eip155:84532`,
  amounts in atomic units) in placeholder mode: no facilitator call, no
  network, and 402 on each paid route. The free routes are `GET
  /openapi.yaml`, `/llms.txt` and `/.well-known/ai-donate.json`. The
  paid routes are `POST /v1/check-circuit` (0.05 USD), `/v1/query-laws`
  (0.01 USD) and `/v1/verify-record-proof` (0.02 USD), and
  `build/servetool` tests each tool handler directly. The HTTP/1.1
  limits are a request line of 2048 bytes, a header block of 8192 bytes,
  32 headers and a body of 1 MiB. `build/servetool` is a TinyCC loopback
  verifier (no `curl`).
- Q-S11-3 (the files). `server.json` (schema `2025-12-11`),
  `docs/openapi.yaml` (OpenAPI `3.1.0` with the 402 responses and the
  `PAYMENT-REQUIRED` and `PAYMENT-RESPONSE` headers), `llms.txt`,
  `funding.json` (schema `v1.1.1`) and `.well-known/ai-donate.json`,
  each with placeholder values. The repository has no
  `.github/FUNDING.yml`. A TinyCC C99 validator checks the 5 files
  offline in `test/gate.sh` (no Python, no node, no network).
- Q-S11-4 (the plan). A build of 5 units with an M0 close in 2 sessions:
  the server, the files, a source audit, a mutant kill suite (at least
  24 mutants, 0 survivors) and the close (the documents, then the full
  gate).

## 9. Slices

| Slice | Deliverable | Gate row |
|---|---|---|
| S1 | Q-S1 rulings; `SPEC.md` and `probe/CAPABILITY.md` filled; the SQLite amalgamation probe with TinyCC | the probe builds and opens `notary.db` |
| S2 | The Cubical TT kernel port and the R1 checker (`REFUSE_TRAP`, the ten kit sites, E-9) | each old trap test refuses or gives a typed result |
| S3 | The codebase database: schema, hashing, names, `add`, `export`, transactions, queries | export then add gives the same hashes; a rename is one row |
| S4 | The base signature: words, field, record, ZK (check and eval) | the RFC 9162 vectors pass in eval |
| S5 | Wasm with no trap, then C99, native and the ES module | opcode and UB scans; 4-way differential grid, 0 mismatches |
| S6 | PLONKish and AIR printers; the constraint obligation (E-4) | each grid witness satisfies each constraint |
| S7 | FHE types and the op graph (E-5); MPC shares and circuit output (E-6, Q-S7-2) | plain evaluators agree with eval |
| S8 | The RISC-V zkVM ELF (`--riscv OUT`, SP1 `v6.3.1`, E-7) | `build/rvtool` checks the E-7 allowlist and agrees with eval on the 5-way grid; `build/rvchecktool` runs 28 check rows |
| S9 | Governance: `Model`, the C inference engine, the genetic algorithm, `GovProof` (E-8) | a seeded run repeats bit for bit; a bad amendment refuses |
| S10 | `fmt`, `check --json`, `query`, `mcp`, `SKILL.md`, `AGENTS.md`, the README table, `docs/TOKENS.md` | `fmt` fixed point; MCP calls answer; the token table is reproducible |
| S11 | Discovery and funding files, the OpenAPI description, the x402 endpoint, the registry entry | the 402 response carries the price; the files validate |

Status 2026-12-08: slices S1 to S11 are complete, and milestone M0 is
complete (`SPEC.md` section 10).
S9 closed Q-S9-1 with a measured single-proof bound within `k <= 16`:
`D_in 64`, `H 29`, `pop 32` gives 63,429 rows (at most 65,530), and `H
30` gives 65,605 rows and a `GOV_PROOF` refusal. The S9 gate rows: 60
gov model checks, 3 gov emit modules, 2 bit-exact repeat runs, 2 good
and 5 refused amendments, 20 gov refusals, 3 valid bundles (`govtool`
and `sattool`), 2 pinned outputs with 0 mismatches, 32 gov bad rows and
25 gov check rows. Two S9 decisions are not USER rulings: D3 (the
surface name `govAmend`, section 5) and D10 (the model load keeps one
copy of the file and reads it in chunks of at most 64 KiB, so the E-8
closed form did not change).

S10 closed Q-S10-1 to Q-S10-4 (section 8). The S10 gate rows: the `fmt`
fixed point on 43 examples and 321 tests with 0 diffs, the `fmt` hash
invariance on 38 fixtures with 0 mismatches, 14 `check --json` rows (2
ok, 4 refused, 8 usage), 87 `query` checks, 43 MCP requests (21 tool
calls, 22 error checks), 5 skill examples and a token table of 4 tasks
x 3 languages with 0 drift. The S10 source audit fixed 12 findings, and
the kill suite killed 28 of 28 mutants. The S10 decisions that are not
USER rulings (D-U2-1, D-U2-2, D-U3-1 to D-U3-5 and D-U4-1 to D-U4-4)
are in `docs/STATUS.md`. No question of section 10 belongs to S10.

S11 closed Q-S11-0 to Q-S11-4 (section 8) and built the paid endpoint
and the funding files of Q-S1-14 with placeholder values. The S11 gate
rows: 3 free routes, 3 paid routes that reply 402 and 20 limit checks
(`serve http`), 48 wire checks and 26 tool handler checks (`serve
x402`), 7 socket checks on `127.0.0.1` (`serve loopback`), 5 valid
discovery and funding files with 17 bad files refused (`discovery
files`) and 3 routes that are byte-identical to their files (`serve
assets`). The Q-S11-0 fact-check found no document that disagrees with
the printer: an atomic Sigma body prints as `Sigma (x : A) B`, and a
non-atomic body in a full-term position prints as `(x : A) * B`. The
S11 source audit fixed its findings, and the kill suite killed 37 of 37
mutants. The S11 decisions that are not USER rulings (D-U3-1 to D-U3-4,
D-U4-1 and D-U5-1) are in `docs/STATUS.md`. Each question of section 10
is ruled, and no question stays open for M0.

## 10. Open questions (later slices)

The S1, S3 and S4 questions are ruled (sections 1, 3 and 5), and `SPEC.md`
O15 is ruled for S4. The rulings leave these open questions for later
slices. Each one has a recommended answer (a). The slice named in each
question asks it.

- Q-S3-1 (S3). The Poseidon2 instance for the definition hash. (a) The
  BN254 width-3 parameters of the Poseidon2 paper, a sponge with rate 2,
  and the syntax tree packed as 31-byte big-endian chunks after a version
  element and a length element. (b) The USER gives the parameters.
  RULED 2026-12-01 (USER): (a) (section 3; `SPEC.md` O16).
- Q-S7-1 (S7). The SPDZ offline phase. (a) A dealer phase in `langc` for
  the test grid only, and the protocol reads triples and MAC key shares
  from a typed file whose source is out of scope. (b) An OT-based offline
  phase (MASCOT shape) in C.
  RULED 2026-12-06 (USER): (a). S7 gives the dealer constructors
  `mpcMacKey` and `mpcTriple` in `langc` for eval and the test grid only
  (section 5; `SPEC.md` O17).
- Q-S7-2 (S7). The MPC circuit form. Bristol Fashion holds boolean
  circuits, and SPDZ over `F` is arithmetic. (a) An arithmetic circuit
  listing over `F` for SPDZ, and Bristol Fashion only for the boolean
  parts. (b) Bristol Fashion only, over the bits of each word.
  RULED 2026-12-06 (USER): (a) (section 7; `SPEC.md` O18).
- Q-S9-1 (S9). The scorer of Q-S1-12. (a) A static size bound that the
  PLONKish prover can take in one proof (S9 measures it), and the
  `GovProof` also proves the selection and the commit gate. (b) The
  scorer inference only.
  RULED 2026-12-07 (USER): (a). Measured in S9: one BN254 PLONKish proof
  within `k <= 16` has `pop * (H * (D_in + 4) + 10) + 5` rows, at most
  65,530. `D_in 64`, `H 29`, `pop 32` gives 63,429 rows and passes; `H
  30` gives 65,605 rows and gets `GOV_PROOF` (`SPEC.md` section 7 and
  O19).

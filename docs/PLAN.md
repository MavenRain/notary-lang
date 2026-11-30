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

## 2. The reading of R1 on the tcc-wasm kit

The kit traps today. bylaw-lang seeded from the same kit pin, and its
`docs/PLAN.md` section 2 lists the ten trap sites (T-1 to T-10: overflow in
`natAdd` and `natMul`, the lazy trap flags, `IR_STMT_TRAP`, `memory.grow`,
argument decode, `br_table` range, filler `unreachable`, the guarded
`i64.div_u`, stack depth, the `trap` result of `eval`). notary-lang removes
the same ten sites in the same way (reading). The gate proves the result on
each Wasm module with an opcode scan of the code section.

R1 also applies to each new target and each new base type (reading):

| # | Runtime error class | Removal |
|---|---|---|
| E-1 | Undefined behavior in the C99 and native output (signed overflow, shifts out of range, aliasing) | The C emitter uses fixed-width unsigned types only. Each shift count is a literal or masked. A UB scan of the emitted C is a gate row. |
| E-2 | A thrown exception in the ES module | The emitter uses `BigInt` for words and has no `throw`. A scan for `throw` and for `JSON.parse` outside a guarded decode is a gate row. |
| E-3 | Database I/O failure (disk full, lock, corrupt file) | Each database call returns a sum (`Ok`, `Busy`, `Full`, `Corrupt`). The checker refuses a match that does not handle each arm. |
| E-4 | An unsatisfiable circuit for a well-typed input | Witness generation is total. The checker proves that each constraint holds for the witness of each well-typed input (the constraint obligation of Q-S1-6). |
| E-5 | FHE decryption failure from noise growth | Each ciphertext type carries a static noise or level index. The checker refuses an operation past the budget, or it inserts a bootstrap (Q-S1-8). |
| E-6 | MPC abort (a party leaves or cheats) | Abort is a typed result (`Abort party`), not a failure. Identifiable abort names the party. |
| E-7 | A trap in the zkVM guest | The ELF comes from the same no-trap IR. The guest has no `ecall` except the zkVM I/O calls. |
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
  hash function is Q-S1-2.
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

## 4. The type formers

R5 is restrict-lang R1 with more words. The restrict-lang reading carries
over (restrict-lang `docs/PLAN.md` section 2, row CM: a `family` with a
type parameter, the parameter is the one field of one generator, and each
other field is closed base data, the family at its own parameters, or a
path in it; else `REFUSE_CELL`). The duals are the cofree forms. The added
words are read as follows (reading, Q-S1-3): the cubical model gives the
locally cartesian closed structure (Pi, Sigma, paths), and "locally
presentable" admits only finitary signatures (finitely many generators,
each of finite arity). rampart-lang S2 ported a Cubical TT kernel to this
kit. notary-lang ports the same kernel (Q-S1-4).

## 5. The base signature (draft)

Reading. S1 rules each row. A row is in only if the protocol of R6 needs it.

| Group | Types | Operations |
|---|---|---|
| Words | `Bool`, `Fin n`, `U32`, `U64`, `Bytes n` | the canonical arithmetic of Q-S1-5, compare, concat, slice by `Fin` |
| Field | `F` (the proof field, Q-S1-7), `F*` (nonzero) | add, sub, mul, inverse on `F*`, equality |
| Record | `Digest`, `Log`, `Root`, `Inclusion`, `Consistency` | `append`, `root`, verify inclusion, verify consistency (RFC 9162 shape over a Merkle mountain range) |
| ZK | `Stmt`, `Witness`, `Proof` | `prove` (its input type carries the relation proof), `verify` |
| FHE | `Pk`, `Sk`, `Evk`, `Ct l` (level `l`) | encrypt, decrypt, add, mul, rotate, bootstrap (Q-S1-8) |
| MPC | `Share n t`, `Abort` | share, reconstruct, add, mul with a Beaver triple, open (Q-S1-9) |
| Governance | `Model`, `Prompt`, `Genome`, `Fitness`, `Seed`, `GovProof` | `infer` (deterministic, greedy, fixed token bound), select, crossover, mutate, `amend`, prove and verify a `GovProof` |

The roles of the three primitives (reading, Q-S1-10): ZK proves each append
and each amendment. FHE keeps the submission queue encrypted until the
order is fixed, so an operator cannot censor by content. MPC holds the FHE
decryption key and the tree-head signing key as threshold shares.

## 6. Governance

- The model is a file of at most 3 GB (Q-S1-11 fixes the unit). The
  checker reads its size from the `Model` type. A C99 inference engine in
  the style of llama2.c builds with TinyCC. llama.cpp is C++ and does not.
- An amendment is a codebase transaction (R4). The genetic algorithm keeps
  a population of candidate transactions. The LLM is the mutation and
  crossover operator. The fitness floor is the R4 commit gate. The PRNG
  seed comes from the current log root, so each run can be repeated.
- The ZK proof of governance (FOR USER ATTENTION, Q-S1-12): a proof of the
  inference of a 3 GB model is not practical with current provers. The
  recommended reading proves the selection (each candidate is committed,
  the fitness function is the committed one, the winner passes the commit
  gate) and commits to the model hash and the prompt, without a proof of
  the inference itself.

## 7. Targets

| Target | Form | Gate row |
|---|---|---|
| Native | `langc build --native`: the C99 output compiled by libtcc in process | same results as eval on the grid |
| Wasm | the kit writer, with no trap opcode | opcode scan; differential grid, 0 mismatches |
| C99 | portable source, unsigned fixed-width words, no UB | UB scan; `cc -std=c99 -Wall -Werror` and tcc both build it |
| ES module | `BigInt` words, no `throw` | node gives the same results as Wasm on the grid |
| PLONKish, AIR | one constraint IR, two printers (columns, gates, copy constraints, lookups; trace and transition constraints) | the witness of each grid case satisfies each constraint |
| RISC-V zkVM ELF | RV32IM ELF32 writer in C (zkVM ABI: Q-S1-13) | a RISC-V emulator gives the eval results |
| FHE op graph | a DAG of FHE operations with levels | a plain evaluator of the graph gives the eval results |
| MPC circuit | Bristol Fashion | a plain evaluator of the circuit gives the eval results |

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

## 9. Slices

| Slice | Deliverable | Gate row |
|---|---|---|
| S1 | Q-S1 rulings; `SPEC.md` and `probe/CAPABILITY.md` filled; the SQLite amalgamation probe with TinyCC | the probe builds and opens `notary.db` |
| S2 | The Cubical TT kernel port and the R1 checker (`REFUSE_TRAP`, the ten kit sites, E-9) | each old trap test refuses or gives a typed result |
| S3 | The codebase database: schema, hashing, names, `add`, `export`, transactions, queries | export then add gives the same hashes; a rename is one row |
| S4 | The base signature: words, field, record, ZK (check and eval) | the RFC 9162 vectors pass in eval |
| S5 | Wasm with no trap, then C99, native and the ES module | opcode and UB scans; 4-way differential grid, 0 mismatches |
| S6 | PLONKish and AIR printers; the constraint obligation (E-4) | each grid witness satisfies each constraint |
| S7 | FHE types and the op graph (E-5); MPC shares and Bristol Fashion (E-6) | plain evaluators agree with eval |
| S8 | The RISC-V zkVM ELF | the emulator agrees with eval |
| S9 | Governance: `Model`, the C inference engine, the genetic algorithm, `GovProof` (E-8) | a seeded run repeats bit for bit; a bad amendment refuses |
| S10 | `fmt`, `check --json`, `query`, `mcp`, `SKILL.md`, `AGENTS.md`, the README table, `docs/TOKENS.md` | `fmt` fixed point; MCP calls answer; the token table is reproducible |
| S11 | Discovery and funding files, the OpenAPI description, the x402 endpoint, the registry entry | the 402 response carries the price; the files validate |

## 10. Open questions (S1)

Each question has a recommended answer (a).

- Q-S1-1. Order of work. (a) The slice order of section 9. (b) The
  codebase database (S3) before the kernel port (S2).
- Q-S1-2. The definition hash. (a) BLAKE3-256 in C, with a version byte.
  (b) SHA-256. (c) Poseidon2 over `F`, so a circuit can open a definition.
- Q-S1-3. The reading of "locally presentable" in R5. (a) Finitary
  signatures only (section 4). (b) No added restriction over the
  restrict-lang reading.
- Q-S1-4. The kernel source. (a) Port the rampart-lang S2 kernel. (b) Write
  a new kernel on the kit front end.
- Q-S1-5. The arithmetic form. (a) One form for each operation, with a
  no-overflow obligation that the checker discharges or that the program
  proves. (b) Checked operations that return a sum.
- Q-S1-6. The circuit proof system. (a) PLONKish for Halo2 (KZG on BN254)
  and AIR for a STARK on Goldilocks, both from one constraint IR. (b) One of
  the two only.
- Q-S1-7. The proof field `F`. (a) Two instances, BN254 scalar and
  Goldilocks, one for each proof system. (b) BN254 scalar only.
- Q-S1-8. The FHE scheme. (a) BFV over a plaintext modulus that matches the
  word size, with levels in the type. (b) TFHE (bits, bootstrap after each
  gate). (c) CKKS (approximate; out unless the USER admits approximate
  results).
- Q-S1-9. The MPC model. (a) Honest-majority Shamir shares over `F`, with
  identifiable abort. (b) Dishonest-majority SPDZ with MACs.
- Q-S1-10. The roles of ZK, FHE and MPC in the protocol (FOR USER
  ATTENTION). (a) Section 5 (ZK for appends and amendments, FHE for the
  submission queue, MPC for the keys). (b) The USER gives the roles.
- Q-S1-11. The 3 GB unit. (a) 3 x 10^9 bytes. (b) 3 x 2^30 bytes.
- Q-S1-12. The ZK proof of governance (FOR USER ATTENTION). (a) Prove the
  selection and the commit gate; commit to the model and the prompt
  (section 6). (b) Prove each inference in ZK. (c) Prove the inference of a
  small distilled scorer only.
- Q-S1-13. The zkVM ABI. (a) RISC Zero (RV32IM, its syscall set). (b) SP1.
  (c) A neutral RV32IM ELF with a two-call I/O ABI.
- Q-S1-14. Payments and funding files. The USER supplies the prices, the
  payee address, the facilitator, the entity and the channels. (a) Until
  then, the account-wide `MavenRain/.github/FUNDING.yml` applies, and the
  x402 endpoint is a native `langc serve` built by TinyCC.

# notary-lang specification (draft)

Status: milestone M0 complete (slices S1 to S11). `notary-lang` is a working name.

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
It holds the Cubical TT prelude (`transport`, `subst`, `J`, `trans`,
`isProp`, `isSet`, `S1`, `Trunc1`, `Trunc0`, `Size`, `Bag`, `FreeMon`,
`Pos`, `SwapWord` and others) and the IR test families (`Tree`, `Signal`,
`Window`, `Hop`, `Echo`). RULED 2026-12-02
(USER, Q-S4-2): the domain file keeps these definitions. The S4 base
signature of sections 5 and 6 is core in C (`VIS_GUEST`), not a domain
family.

## 3. Type formers

The type formers are F1 to F15 of `formers/FORMERS.md`. This language uses
the tcc-wasm column of the realization matrix. `formers/tcc-wasm.md` gives
the host form of each former.

| ID | Status on tcc-wasm | Effect on this language | Open item |
|---|---|---|---|
| F15 | PARTIAL: only the domain file declares an indexed family; a constructor takes the indices first; no field type refers to an index; the index erases on Wasm | `Fin n`, `Bytes n` and `Share p n` (section 5) need an index. `Fin n` and `Bytes n` are core in C with a `U64` index (Q-S4-1). `Share p n`, `MacKey p n` and `Triple p n` are core in C with a `FieldId` index and a party count from 2 to 8 (Q-S7-2) | O15 (RULED for S4 and S7) |
| F6 | DONE with a host limit: a fold over a run-time tree refuses with `REFUSE_RUNTIME_TREE` | The record `Log` is an opaque Merkle mountain range of at most 64 peak digests, so no tree exists at run time and `Log` has no `fold` (Q-S4-1) | O15 (RULED for S4) |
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

The host does not give these carriers: the cofree duals of PLAN R5 and
the base types of slices S7 and S9. RULED 2026-12-02 (USER, Q-S4-1):
`Log h` is an opaque O(log n) Merkle mountain range, that is, the leaf
count and at most 64 peak digests. No binary tree exists at run time.
`fold` on `Log` refuses with `TYPE_MISMATCH`
(`test/check/record-fold-log.lang`).

## 5. Core types

The design gives the base types in one sentence (`design/DESIGN.md`
section 1, the paragraph "For base types and operations"). The groups
below are the draft of `docs/PLAN.md` section 5 (reading) with the S1
rulings. The slice of each group fixes its exact list.

| Type | Meaning (design section) | Definition |
|---|---|---|
| `Bool`, `Fin n`, `U32`, `U64`, `Bytes n` | Words: the data of the record and of the protocol (section 1) | Core in C (Q-S4-1). `Fin n` and `Bytes n` take a `U64` index, and `BYTES_MAX` bounds `n`. A literal is decimal or `0x...` hex, and the checker checks it against its type (Q-S4-4). `Nat` stays kit-only (Q-S4-5). |
| `F p`, `NonZero (F p)` | The proof field and its nonzero elements (section 1) | `p : FieldId` is `BN254` (the scalar field) or `Goldilocks` (Q-S1-7). `NonZero (F p)` is `F*` (Q-S4-4). Core in C (`src/base/field.c`). The checker checks a literal against the modulus. The definition hash uses BN254. Probe-forced: `Nat` is u64, so a BN254 element needs more than one word (`probe/CAPABILITY.md` section 4). |
| `Digest h`, `Log h`, `Root h`, `Inclusion h`, `Consistency h` | The append-only public record of content hashes and its proofs (section 1) | RFC 9162 section 2.1 over a Merkle mountain range (`src/base/merkle.c`). `h : HashId` is `Sha256` (exact RFC 9162; the golden vectors pass) or `Poseidon2` (the O16 instance) (Q-S4-3). Core in C. `Log h` is opaque (section 4). |
| `Stmt`, `Witness`, `Proof` | ZK: a statement, its witness and a proof (section 1) | Core in C with check and eval (Q-S4-6). A `Proof` is a 32-byte Poseidon2 digest over domain tag `notary.zk.proof.v1\0` and canonical quoted tree bytes of `P`, `W`, `Rel` and `pub`; it does not depend on the witness value. PLONKish (Halo2, KZG on BN254) and AIR (STARK, Goldilocks) from one constraint IR (Q-S1-6): slice S6. |
| `Pk`, `Sk`, `Bk`, `Ct` | FHE: the public key, the secret key, the bootstrap key and a ciphertext (section 1) | TFHE. One ciphertext holds one bit. No level index (Q-S1-8). Core in C with check and eval (S7, Q-S7-1). The parameter set is `tfhe-128-bin-v1`: at most one gate between two bootstraps (E-5). The evaluator is a plain model: a ciphertext is a key number and one bit. Each operation is total: `fheDecrypt` with any `Sk` gives a `Bool`, and with the matching key it gives the exact bit. |
| `Share p n`, `MacKey p n`, `Triple p n`, `Abort` | MPC: a share among n parties, the MAC key, a Beaver triple and the abort result (section 1) | Dishonest-majority SPDZ with MACs. `Abort` has no party field (Q-S1-9), and `abort : Abort` is its one value. Core in C with check and eval (S7, Q-S7-2). `p : FieldId` is `BN254` or `Goldilocks`, and `n : U64` is the party count. The checker refuses a party count that is not a known number from 2 to 8 (`MPC_PARTIES`). |
| `Model`, `Prompt`, `Genome`, `Fitness`, `Seed`, `GovProof` | Governance: the LLM, its input, a candidate amendment (reading), its score, the PRNG seed and the proof of governance (section 1) | The `Model` type carries the file size, at most 3,000,000,000 bytes (Q-S1-11). `GovProof` proves the inference of a small distilled scorer only (Q-S1-12). Host form: core types in C (`VIS_GUEST`) with the indexed form `Model bytes max_tok`; S9 adds `GovRefusal` (Q-S9-2; section 7). |

## 6. Core operations

The operations of `docs/PLAN.md` section 5 (reading). Each type is "not
ruled" until the slice of its group.

| Operation | Type | Meaning (design section) |
|---|---|---|
| `true`, `false`, `boolIf`, `boolNot`, `boolAnd`, `boolOr`, `boolXor`, `boolEq`; `u32Add`, `u32Mul`, `u32Sub`, `u32Div`, `u32Mod`, `u32Eq`, `u32Le`, `u32Lt`, `u32ToU64`, `u64ToU32` and the `u64` forms; `fits`, `addFits`, `mulFits`, `sliceFits`, `nonZero`, `nonZeroValue`; `finAdd`, `finNeg`, `finOf`, `finToU64`, `finEq`, `finLt`; `bytesEmpty`, `bytesZero`, `bytesEq`, `bytesConcat`, `bytesAt`, `bytesSlice` | core in C (S4, Q-S4-5) | One form for each operation. Add and mul take `AddFits` and `MulFits` evidence (polymorphic over `U32` and `U64`, and `Nat` in `--kit`); sub saturates at zero; `bytesAt` takes a `Fin n`; `bytesSlice` takes `SliceFits` evidence. The checker discharges each overflow, zero-divisor and bounds obligation, or it refuses (Q-S1-5; section 1). |
| `fZero`, `fOne`, `fAdd`, `fSub`, `fMul`, `fNeg`, `fInv`, `fEq`, `fFromU64`, `fFromBytes`, `fToBytes` | core in C (S4, Q-S4-4) | The field operations on `F p`. The inverse has no zero case (section 1; `test/check/field-bn254-inv-zero.lang`). |
| `digestOf`, `digestBytes`, `digestEq`, `rootOf`, `rootBytes`, `rootEq`, `hashLeaf`, `hashNode`, `logEmpty`, `logSize`, `logAppend`, `logRoot`, `mkInclusion`, `mkConsistency`, `verifyInclusion`, `verifyConsistency` | core in C (S4, Q-S4-3) | The record operations (section 1): RFC 9162 sections 2.1.3 and 2.1.4. `logAppend` takes `AddFits U64 (logSize h log) 1`. A proof path is a `FreeMon (Digest h)`. A verify returns `Bool`. |
| `mkStmt`, `stmtPub`, `mkWitness`, `witnessVal`, `zkProve`, `zkVerify`, `proofBytes`, `proofFromBytes`, `proofEq` | core in C (S4, Q-S4-6); circuit targets slice S6 | ZK. `zkProve` takes `r : Rel (stmtPub P s) (witnessVal W w)`, so each well-typed input has a witness that satisfies the relation (E-4; section 1). `zkVerify` gives `true` only for a proof matching the domain-tagged Poseidon2 digest of canonical `P`, `W`, `Rel` and `pub`. |
| `fheSk`, `fhePk`, `fheBk`, `fheEncrypt`, `fheDecrypt`, `fheNot`, `fheAnd`, `fheOr`, `fheXor`, `fheMux` | core in C (S7, Q-S7-1); FHE op graph target slice S7 | The TFHE gates. `fheAnd`, `fheOr`, `fheXor` and `fheMux` take the `Bk`, and a bootstrap follows each of these gates (Q-S1-8, E-5; section 1). `fheNot` adds no noise and has no bootstrap. |
| `abort`, `mpcMacKey`, `mpcTriple`, `mpcShare`, `mpcAdd`, `mpcSub`, `mpcScale`, `mpcMul`, `mpcOpen`, `mpcCorrupt` | core in C (S7, Q-S7-2); MPC circuit target slice S7 | SPDZ. `mpcMacKey` and `mpcTriple` are the dealer constructors of the offline phase; they are in `langc` for eval and the test grid only (O17). `mpcMul` uses one `Triple`. `mpcOpen` gives `Sum Abort (F p)`: it checks the MAC `sum(m_i) == alpha * sum(x_i)` over `F p` and gives `inl abort` on a bad MAC (Q-S1-9, E-6; section 1). `mpcCorrupt` makes a share with a bad MAC for the negative E-6 tests. |
| `infer`, select, crossover, mutate, `amend`, prove and verify a `GovProof` | core in C (S9, Q-S9-2 to Q-S9-4); the 16 surface names (with `govAmend` for `amend`) and the Governance bundle are in section 7 | Governance. `infer` is deterministic and greedy, with a fixed token bound. An amendment is a codebase transaction (section 1; `docs/PLAN.md` section 6). |
| `natAdd`, `natMul` | `(a b : Nat) -> AddFits Nat a b -> Nat`, `(a b : Nat) -> MulFits Nat a b -> Nat` (kit-only) | Kit-only `Nat` addition and multiplication require evidence that the result fits in a u64. |
| `addFits`, `mulFits` | `[T] -> (a b : T) -> Option (AddFits T a b)` / `Option (MulFits T a b)` | Polymorphic over `U32` and `U64` (and kit-only `Nat`); produce the evidence when the result fits and `none` on overflow. |
| `natSub`, `natEq`, `natLe` | `Nat -> Nat -> Nat`, `Nat -> Nat -> Flag`, `Nat -> Nat -> Flag` (kit-only) | Kit-only subtraction saturates at zero. Equality and order return a `Flag`. |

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

S5 adds three targets of the same IR (Q-S5-2, Q-S5-3). One call of
`langc build PROG` writes one target: `-o OUT` (Wasm), `--c99 OUT`,
`--native OUT` or `--esm OUT`. Each target keeps the static heap bound
of the IR and the entry ABI of Wasm.

- C99 (`src/c99.c`): one portable source file. Each `Nat` and `Flag`
  value is a `uint64_t`. `ADD` and `MUL` wrap modulo 2^64. `DIV` and
  `MOD` give 0 for a divisor of 0. The heap is one
  `static uint64_t nl_heap[W]`, where W is the largest heap bound of an
  entry. A `Flag` argument of 2 or more sets the status to 1 (`Refused`)
  and the body does not run. A fixed driver between the markers
  `notary-c99-driver-begin` and `notary-c99-driver-end` reads one
  `NAME ARGS` line on stdin for each call. `build/ubtool` scans the
  text for undefined behavior forms.
- Native (`src/native.c`): `build/langc` writes the C99 text to a memory
  stream and compiles it in process with libtcc (`TCC_OUTPUT_EXE`). No C
  file goes to the disk. A libtcc fault gives one `BUILD_TCC` line.
- ES module (`src/esm.c`): one standalone module. Each value is an
  unsigned 64-bit `BigInt`. `ADD` and `MUL` wrap with
  `BigInt.asUintN(64, ...)`, and `DIV` and `MOD` have the same zero
  guard. The heap is one `BigUint64Array`. Each exported entry returns
  `[status, value]`. A `Flag` argument above 1 gives `[1n, 0n]`. The
  module has no `throw`. `build/esmtool` scans the text.

No target has a trap, undefined behavior or a `throw` on a lowered
program. The S4 base types stay refused on each target (Q-S5-2): IR
lowering (`REFUSE_LOWER`) refuses them before a writer runs, and
`test/gate.sh` has one refusal row for each target. Their target
encodings go to slices S6, S7 and S9.

S6 adds two circuit targets for the ZK group (Q-S6-1 to Q-S6-4):
`--plonkish OUT` and `--air OUT`. These targets do not use the run IR.
`src/front/circuit.c` lowers each top-level
`zkProve (F p) (F p) Rel s w r` definition with closed canonical
arguments to one constraint IR (CIR, `src/cir.h`). The field is a
parameter of the CIR. The CIR holds instance, advice and fixed columns,
polynomial gates, copy constraints, lookups and the witness. Its limits
are `k <= 16`, 64 columns and an expression depth of 200. The statement
`s` gives the instance values and the witness `w` gives the advice
values. Each operation of the relation body is one gadget. OUT is one
JSON file with the circuit and the witness of each such definition. A
program with no such definition gives `CIRCUIT_ENTRY`.

- PLONKish (`src/plonkish.c`): `--plonkish OUT` accepts BN254 only. It
  writes the `notary-plonkish` v1 JSON (field `bn254-fr`): columns,
  gates, lookups, copies, fixed values and public values. Each field
  element is canonical lowercase hex with the prefix `0x`.
- AIR (`src/air.c`): `--air OUT` accepts Goldilocks only. It writes the
  `notary-air` v1 JSON (field `goldilocks`): a trace of 2^k rows,
  boundary constraints and transition constraints over rotations 0 and
  1. A range is a set of bit columns. The AIR has no lookups.

A field that the flag does not accept gives `CIRCUIT_FIELD`. The
operation scope (Q-S6-1) is `fAdd`, `fSub`, `fMul`, `fNeg`, `fZero`,
`fOne`, canonical hex literals, `fFromU64`, `fInv` with a `NonZero`
inverse hint, `Bool` with `boolIf`, `fEq`, `u32Eq`, `u64Eq`, `U32` (32
range bits), `U64` (64 range bits on BN254, 2 limbs of 32 bits on
Goldilocks), `u32ToU64`, `u32Add`, `u32Mul`, `u64Add` and `Prod`. A
Poseidon2, Merkle, SHA-256 or `Bytes` operation gives `CIRCUIT_LOWER`.

The constraint obligation (E-4, Q-S6-3): the witness function of each
gadget is the operation itself, and the proof `r` of the relation gives
the end equality. Before `langc` opens OUT, the in-process check
`cir_check` evaluates each constraint on the built witness. A constraint
that does not hold gives `CIRCUIT_UNSAT`, and `langc` writes no output.
An advice cell, an AIR trace column or a witness binder that no
constraint uses gives `CIRCUIT_UNCONSTRAINED`. `build/sattool`
(`test/sattool.c`) is an independent checker of the printed JSON. It
evaluates each witness against each printed constraint and prints `ok`
or one code: `SAT_JSON`, `SAT_IR`, `SAT_GATE`, `SAT_LOOKUP`, `SAT_COPY`,
`SAT_BOUNDARY` or `SAT_TRANSITION`.

S7 adds two targets for the FHE and MPC groups (Q-S7-1 to Q-S7-4):
`--fhe OUT` and `--mpc OUT`. These targets do not use the run IR or the
CIR. Each lowering is by evaluation: it applies the entry to fresh
variables and reads the stuck result. OUT is one JSON file. A refusal
writes no output.

- FHE op graph (`src/fhe.h`, `src/front/fhe.c`, `src/fhe.c`): an entry
  is a definition whose type is a function to `Ct` with 1 binder or
  more, and each binder type is `Bk` or `Ct`. `--fhe OUT` writes the
  `notary-fhe` v1 JSON (`params` is `tfhe-128-bin-v1`): for each graph
  the inputs, the typed DAG nodes (`input`, `const`, `bk`, `not`, `and`,
  `or`, `xor`, `mux`, `boot`), the outputs and the plain witness bits.
  An explicit `boot` node follows each `and`, `or`, `xor` and `mux`
  node. The limits are 16 inputs, 4096 nodes and 16 outputs (an entry
  gives 1 output). The codes are `FHE_ENTRY` (the entry shape, or no
  entry), `FHE_LOWER` (the body or a limit), `FHE_NOISE` (E-5) and
  `FHE_CHECK`.
- MPC circuit (`src/mpc.h`, `src/front/mpc.c`, `src/mpc.c`): an entry is
  a definition whose type is a function to `Sum Abort (F p)` with 1
  binder or more. The binder types are `MacKey p n` (exactly 1),
  `Triple p n`, `Share p n` and `Bool` (a public bit), and the result
  is an `mpcOpen` with that key. `--mpc OUT` writes the `notary-mpc` v1
  JSON: for each circuit the field (`bn254-fr` or `goldilocks`), the
  party count `n`, the arithmetic SPDZ gates (`input`, `add`, `sub`,
  `scale`, `mul`, `corrupt`, `select`), the witness rows with the MAC
  trace, and the outputs (`ok` or `abort`). A circuit with `Bool`
  binders has a `bristol` section also: the Bristol Fashion listing of
  the boolean sub-part (`XOR`, `AND`, `INV`, `EQ`, `EQW`). Each `select`
  gate reads one output wire of that section (O18). One triple is for
  one `mul` gate only. The codes are `MPC_ENTRY`, `MPC_LOWER`,
  `MPC_PARTIES` (binders with different party counts) and `MPC_CHECK`.

The noise obligation (E-5, Q-S7-1): before `langc` opens OUT, the
in-process check `fhe_check` checks the structure of the DAG, then the
one-gate noise bound, then each witness row against `eval`. A gate with
an argument of gate depth 1 or more, or a gate with no `boot` node,
gives `FHE_NOISE`. The MAC obligation (E-6, Q-S7-2): the in-process
check `mpc_check` checks the party count (`2 <= n <= 8`), the
structure, the Bristol section and then each witness row. For each row
it computes the MAC trace and the output again from the gates. The
output gate opens `v = sum(x_i)`. It gives `abort` when
`sum(m_i) != alpha * v`, or when a `mul` gate found a bad MAC (the
`bad` flag stays set). A difference from `eval` gives `MPC_CHECK`.
`build/fhetool` (`test/fhetool.c`) and `build/mpctool`
(`test/mpctool.c`) are independent checkers of the printed JSON. Each
tool parses the file, does the same checks and evaluates each witness
row. `build/fhetool` prints an `ok` line or one code: `FHE_JSON`,
`FHE_NOISE` or `FHE_CHECK`. `build/mpctool` prints an `ok` line or one
code: `MPC_JSON`, `MPC_PARTIES` or `MPC_CHECK`. It does the field
arithmetic on u64 words with no 128-bit integers. The S7 operations
stay refused on the S5 targets (`REFUSE_LOWER`) and on the S6 circuit
targets (`CIRCUIT_LOWER`).

The RISC-V zkVM target (S8, O13, Q-S8-1 to Q-S8-4): `langc build PROG
--riscv OUT` writes one static RV64IM ELF64 image for SP1 `v6.3.1`
(commit `6a674dddf`) from the same no-trap IR as the S5 targets. A
build takes one target option. `langc` replaces `OUT` after the complete
image has been written and closed. A failed build preserves any previous
output. The S4 and S7 operations stay refused (`REFUSE_LOWER`). The writer
(`src/riscv.c`) gives one of these codes: `REFUSE_LOWER`, `RISCV_DEPTH`
(the IR nests deeper than `RV_DEPTH_MAX = 200` levels), `RISCV_LIMIT`
(an entry frame of more than `RV_LOCALS_MAX = 255` locals, more than
`RV_INST_MAX = 1 << 22` instructions, a jump outside the `jal` range
`RV_JAL_RANGE = 1 << 18`, or a heap above
`IR_HEAP_WORDS_MAX = 1 << 27` words), `OOM` or `IO`.

The image has the ELF64 header (`ELFCLASS64`, `ELFDATA2LSB`,
`e_type = 2` (`ET_EXEC`), `e_machine = 243` (`EM_RISCV`), no section
headers) and 4 program headers. `e_entry` is a 4-byte aligned address
in `.text`.

| Program header | Type | Content |
|---|---|---|
| `.text` | `PT_LOAD`, R+X (5) | at `0x78001000`; 1 to `1 << 22` instruction words |
| `.rodata` | `PT_LOAD`, R (4) | 288 bytes: the SHA-256 `K[64]` and `IV[8]` words |
| `.bss` | `PT_LOAD`, R+W (6) | `p_filesz = 0`, `p_memsz = 272 + 8 * max(1, max_heap_words)`: `OUT_BUF` (16 bytes), `SHA_W` (256 bytes), then `HEAP` |
| `NOTARY` | `PT_NOTE`, `p_vaddr = 0`, `p_align = 4` | the version 1 entry table: for each entry the name, the parameter kinds and the result kind |

SP1 does not read the `NOTARY` note, because the note name is not
`SUCCINCT`. The stack is below `0x78000000`. The hint page is one
4 KiB page above `.bss`, at `bss_vaddr + up4096(bss_bytes)`. The hint
page is in no `PT_LOAD` segment, thus it is not in the SP1
`program.memory_image`. The host gives one hint of 8-byte words: the
entry index, then one word for each argument
(`8 * (1 + max_params)` bytes at most, and not more than 2048). The
page also has room for the 8 bytes that SP1 writes after a hint
(`minimal/hint.rs:41`).

The guest uses 6 SP1 syscalls and no other `ecall` (E-7). The code and
the return value are in `t0` (`x5`). The arguments are in `a0` to `a2`
(`x10` to `x12`).

| Syscall | Code | Use |
|---|---|---|
| `HALT` | `0x00` | the exit, with the code 0 |
| `WRITE` | `0x02` | to fd 13 (`FD_PUBLIC_VALUES`): the 16 public-value bytes `[status u64 LE, value u64 LE]` |
| `COMMIT` | `0x10` | 8 words: word `i` is `u32::from_le_bytes(sha256[4i..4i+4])` of the public-value bytes |
| `COMMIT_DEFERRED_PROOFS` | `0x1A` | 8 words of 0 |
| `HINT_LEN` | `0xF0` | the hint length (`u64::MAX` when there is no hint) |
| `HINT_READ` | `0xF1` | reads the hint to the 8-byte aligned hint page |

`_start` calls `HINT_LEN`, checks the length, calls `HINT_READ` and
jumps to the entry. The status is 0 (a result, with its value), 1
(`Refused`, a `Flag` word above 1; the value is 0) or 2 (a bad host
call: a bad hint length or a bad entry index; the value is 0).

The E-7 check (Q-S8-3): `build/rvtool` (`test/rvtool.c`, with
`src/base/sha256.c`) is an independent checker and emulator of the
image. Its modes are `--check`, `--run`, `--no-hint` and
`--raw-hint HEX`. Each mode first checks the ELF and then each `.text`
word against an allowlist of 30 instruction forms: the 29 forms that
the writer emits (`lui`, `jal` with `rd = x0`, `beq`, `bne`, `bgeu`,
`ld`, `lbu`, `lwu`, `sw`, `sd`, `addi`, `slli`, `sltiu`, `xori`,
`andi`, `addiw`, `slliw`, `srliw`, `add`, `sub`, `sltu`, `xor`, `or`,
`and`, `mul`, `divu`, `remu`, `addw` and `ecall`) and `bltu`. Each
`jal` target and each branch target must be a 4-byte aligned address in
`.text`. Each `ecall` must have `addi t0, x0, CODE` before it, with one
of the 6 codes. A run has a limit of 20,000,000 instructions, a stack
of 1 MiB and a limit of 256 MiB for the segments. The tool refuses a
`HINT_READ` to an address in `.bss`, an unaligned hint buffer and a
hint that does not leave the 8 guard bytes. It computes the SHA-256 of
the public-value bytes again and compares the 8 `COMMIT` words, and it
requires `HALT` with the code 0. `build/rvtool` prints a result or one
code: `RV_ELF`, `RV_OPCODE`, `RV_ECALL`, `RV_MEM`, `RV_FUEL`,
`RV_COMMIT` or `RV_EXIT` (exit 1), or `USAGE` (exit 2).
`build/rvchecktool` (`test/rvchecktool.c`, with `src/riscv.c`) gives 28
check rows of the writer.

The Governance target (S9, O11, O12, O15, O19, Q-S9-1 to Q-S9-4): the
Governance types are core types in C (`VIS_GUEST`): `Model bytes
max_tok`, `Prompt`, `Genome`, `Fitness`, `Seed`, `GovProof` and
`GovRefusal`. The 16 surface operations are `mkModel`, `mkPrompt`,
`promptBytes`, `mkGenome`, `genomeBytes`, `genomeName`, `seedFromRoot`,
`infer`, `score`, `govSelect`, `govCrossover`, `govMutate`, `govEvolve`,
`govProve`, `govVerify` and `govAmend`. The surface name is `govAmend`
because `kernel/dao.lang` defines `amend`. In the evaluator, `govAmend`
gives a `Sum` value: the left side is a refusal (a bad proof, or a
score below the floor) and the right side is the new root. IR lowering
refuses each of the 30 governance operations of the host
(`REFUSE_LOWER`), so the run targets and the S6, S7 and S8 targets do
not get them.

The checker applies the static limits E-8 and E-9 before `langc` reads
a model file:

| Limit | Range | Code |
|---|---|---|
| model bytes (`GOV_MODEL_BYTES_MAX`) | 1 to 3,000,000,000 | `GOV_MODEL_SIZE` |
| `max_tok` (`GOV_MAX_TOKENS`) | 1 to 256 | `GOV_LIMIT` |
| population (`GOV_POP_MAX`) | 1 to 32 | `GOV_LIMIT` |
| generations (`GOV_GENS_MAX`) | 1 to 64 | `GOV_LIMIT` |
| name bytes (`GOV_NAME_MAX`) | 1 to 255 | `GOV_LIMIT` |
| peak memory (`GOV_PEAK_MEM_MAX`) | at most 4,000,000,000 bytes | `GOV_MEM` |

A candidate source has at most 4096 bytes (`GA_SRC_MAX`). The peak
memory is the closed form `model + 1,048,576 + (4097 + max_tok) *
229,376 + pop * 16,384 + 1,048,576` bytes. With `max_tok = 256` and
`pop = 32`, the largest model that passes has 2,998,904,832 bytes (peak
4,000,000,000). A model of 2,998,904,833 bytes gets `GOV_MEM`.

The run time obeys the closed form. `nmod_load_file` reads the model in
chunks of at most 65,536 bytes (`NMOD_IO_CHUNK_BYTES`) into one buffer
and feeds a streaming SHA-256, so the live heap at load is the model
plus at most 64 KiB. No second copy of the file exists. `nmod_infer`
gives the key cache, the value cache and the weight row `kv_seq = n_in
+ out_n` positions, and `kv_seq` is at most `4096 + max_tok`. The
inference scratch, the 64 MiB validity arena and the 128 MiB proof
arena have disjoint lifetimes. No run needs more than 4 GB.

`NMOD` v1 (`src/gov/model.{h,c}`) is the model file format. It has a
44-byte little-endian header (`"NMOD"`, version 1), `int8` weights, and
`int32` biases and scales. The header limits are `dim <= 4096`,
`hidden_dim <= 16384`, `n_layers <= 64`, `n_heads <= 64`, `dim %
n_heads == 0`, `vocab_size == 256`, `seq_len` 2 to 4353, `quant_shift
<= 31`, `n_layers * dim <= 57,344`, each layer scale 1 to 65536, and an
expected size that is equal to the file size. A bad model file gets
`GOV_MODEL_FMT`. The forward pass is integer C99 only: no `float`, no
`double`, no libm and no `__int128`. `infer` is greedy: it takes the
argmax, the lowest token id wins a tie, and `max_tok` is static. The
fixture `test/gov/fixture.nmod` has 6,924 bytes. The repository has no
3 GB model.

`SCORER` v1 (`src/gov/ga.{h,c}`) is the distilled scorer of O12. It has
a 16-byte header (`"NSCR"`, version 1, `D_in` 1 to 64, `H` 1 to 64) and
an exact size of `16 + H * D_in + 3 * H + 2` bytes, at most 4306. It is
a 2-layer integer ReLU network on `D_in` bag-of-bytes features, each 0
to 127. A bad scorer file gets `GOV_SCORER`. The fixture
`test/gov/fixture.scorer` has 62 bytes.

The genetic algorithm is deterministic. `seedFromRoot` gives a `Seed`
from a `Root h`, and the seed drives a SHA-256 counter DRBG. The model
guides `govMutate` and `govCrossover`. Selection is an elitist argmax
on the valid candidates, and the lowest index wins a tie. The run keeps
a SHA-256 trace of each generation.

The `GovProof` (Q-S9-1, O19) is one BN254 `notary-plonkish` v1 circuit
(`src/gov/proof.{h,c}`): 3 advice columns, 13 fixed columns, 9 gates
and 3 lookups of 12 bits. It proves the scorer evaluation of each of
the `pop` candidates, the argmax selection with the lowest-index
tie-break, and the commit gate (`winner_score >= floor` and `r4_ok ==
1`). The floor is at most 2^34 = 17,179,869,184. The row count is
exactly `pop * (H * (D_in + 4) + 10) + 5`. It must be at most 65,530
(`GOV_PROOF_ROWS_MAX`: 65,536 minus 6 blinding rows, `k <= 16`). The
public count is `pop * D_in + pop + 4`. The measured points:

| `D_in` | `H` | `pop` | Rows | Result |
|---|---|---|---|---|
| 8 | 4 | 4 | 237 | the fixture; `k = 13` |
| 64 | 29 | 32 | 63,429 | the largest `H` that passes at this `D_in` and `pop`; `k = 16` |
| 64 | 30 | 32 | 65,605 | `GOV_PROOF`, before an allocation |

`cir_check`, `build/sattool` and `build/govtool` each accept the proof
circuit.

`langc --model PATH --scorer PATH build PROG --gov OUT` is the 10th
build target. It writes a 3-line `notary-gov` v1 JSON bundle, and line
2 holds the `notary-plonkish` v1 proof circuit. `langc` writes a
temporary file and renames it to `OUT`, and a failed build removes the
temporary file. `langc [--db PATH] --model PATH --scorer PATH amend
PROG` does steps 1 to 3 of the amendment before it opens the database.
Step 4 is one R4 transaction: `store_add` and `add_recheck` commit the
winner, or the transaction rolls back and `langc` prints a JSON fault
line and `GOV_AMEND`. `--model` and `--scorer` are necessary for `build
--gov` and for `amend`, and `langc` refuses them on other commands
(`USAGE`).

The codes are `GOV_MODEL_SIZE`, `GOV_MODEL_FMT`, `GOV_LIMIT`,
`GOV_MEM`, `GOV_SCORER`, `GOV_PROOF`, `GOV_AMEND`, `REFUSE_LOWER`,
`USAGE` (exit 2) and `IO` (exit 2). `build/govtool` (`test/govtool.c`)
is an independent verifier of a bundle: it links only `sha256.c`,
`fr.c`, `field.c` and `front/base.c`. `build/govchecktool`
(`test/govchecktool.c`) gives 60 checks, and 25 check rows with
`--check-rows`.

The targets of `docs/PLAN.md` section 7, with the slice of each:

| Target | Form | Slice |
|---|---|---|
| Wasm | the kit writer, with no trap opcode | S2 (Q-S2-1) |
| C99, native | portable source with unsigned fixed-width words; `langc build --native` compiles it with libtcc | S5 |
| ES module | `BigInt` words, no `throw` | S5 |
| PLONKish, AIR | one constraint IR, two printers | S6 |
| FHE op graph | a DAG of TFHE operations with explicit `boot` nodes (`notary-fhe` v1 JSON) | S7 |
| MPC circuit | an arithmetic SPDZ circuit over `F p` with a Bristol Fashion section for the boolean sub-parts (`notary-mpc` v1 JSON, O18) | S7 |
| RISC-V zkVM ELF | a static RV64IM ELF64 for SP1 `v6.3.1` (`--riscv`, O13, Q-S1-13) | S8 |
| Governance bundle | a 3-line `notary-gov` v1 JSON with one `notary-plonkish` v1 `GovProof` circuit (`--gov`, O12, O19) | S9 |

An instance is a top-level definition whose type is a data type (F14).

| Type | Encoding |
|---|---|
| `Nat` | u64 in an i64 |
| `Flag` | 0 or 1 in an i64 |
| A data type | the heap form of `docs/host/README.md` |
| A definition hash | 32 bytes, big-endian (`docs/PLAN.md` section 3) |
| The base types of section 5 | S4 gives check and eval only; S4 types are not entry types on any target (non-`Nat`/`Flag` definitions are skipped during lowering), and IR lowering (`src/front/lower.c`, `REFUSE_LOWER`) refuses any residual S4 operation inside a lowered `Nat`/`Flag` entry, for each S5 target (Q-S5-2); S6 gives the circuit encodings of `F p`, `Bool`, `U32`, `U64` and `Prod` inside a `zkProve` relation (Q-S6-1); S7 gives the FHE op graph of a function to `Ct` and the MPC circuit of a function to `Sum Abort (F p)` (Q-S7-3); S9 gives check and eval of the Governance types and the `notary-gov` v1 bundle of `build --gov`, and IR lowering refuses each governance operation (`REFUSE_LOWER`) |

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
`db rows: 21 checked`. The S1 probe baseline above (`foreign_keys 0`) does
not change: the probe opens a connection without the pragma.

S5 changes the host build of `build/langc` only (Q-S5-3). The libtcc
archive `libtcc.a` holds Mach-O objects, and a TinyCC link of it fails.
Thus `$(CC)` links `build/langc` with `libtcc.a` and
`build/probe/sqlite3-cc.o` (the same SQLite amalgamation, compiled by
`$(CC)`). All other tools stay on TinyCC.

Each Wasm module in the differential gate (`test/gate.sh`) passes
`wasm-validate`, `wasm-objdump -x` and the opcode scan in
`build/notraptool`. Each C99 module passes `build/ubtool` and builds
with `cc -std=c99 -Wall -Wextra -Werror` and `tcc -std=c99 -Wall -Werror`.
One clang UBSan build of each C99 module runs the grid. Each ES module
passes `build/esmtool`. On each case, the results of the 6 columns
(`wasm`, `c99-cc`, `c99-tcc`, `c99-ubsan`, `native`, `esm`) must agree
with the evaluator. A trap, a signal, a `throw` or a nonzero exit fails
the gate. Kit rule R2 prohibits
programs from declaring axioms.

S6 adds two tools on TinyCC: `build/sattool` (`test/sattool.c`) and
`build/cirtool` (`test/cirtool.c`). `build/langc` keeps the `$(CC)` link
of S5. The circuit rows of `test/gate.sh` are: 2 circuit lowerings, 16
circuit refusals (`test/circuit-bad/`), 6 PLONKish circuits and 6 AIR
circuits with each witness `ok` in `build/sattool`, 14 sat bad rows
(`test/satcheck/`), 15 air bad rows (`test/aircheck/`), the guest grid
of 16 witnesses x 2 printers (`test/circuit-grid/`), 2 witnesses x 2
printers with more public scalars than base AIR rows, where the AIR
trace grows to hold them (`test/circuit-pub/`), 4 pinned hashes of
the JSON output bytes and 8 negative E-4 witness rows in
`build/cirtool`.

S7 adds three tools on TinyCC: `build/fhetool` (`test/fhetool.c`),
`build/mpctool` (`test/mpctool.c`) and `build/s7checktool`
(`test/s7checktool.c`). The S7 rows of `test/gate.sh` are: 1 FHE
lowering, 11 FHE refusals (7 in `test/fhe-bad/` and 4 usage rows), 13
FHE graphs with 111 plain evals `ok` in `build/fhetool`, 25 fhe bad
rows (21 in `test/fhecheck/` and 4 usage rows), the FHE guest grid of
38 cases (`test/fhe-grid/`), 1 MPC lowering, 19 MPC refusals (15 in
`test/mpc-bad/` and 4 usage rows), 32 MPC circuits with 288 plain evals
`ok` in `build/mpctool`, 48 mpc bad rows (44 in `test/mpccheck/` and 4
usage rows), the MPC guest grid of 39 cases x 2 fields
(`test/mpc-grid/`), 2 pinned hashes of the JSON output bytes and 44
negative E-5 and E-6 rows in `build/s7checktool` (13 FHE and 31 MPC).
S7 adds 2 circuit refusals also (`test/circuit-bad/fhe.lang`,
`test/circuit-bad/mpc.lang`), so the gate has 18.

The agent surface (S10, Q-S10-1 to Q-S10-4):

- `langc fmt [--check] PROG` prints the one canonical text of a
  program. The printer works on the surface syntax tree. The definition
  hash does not change: `langc add` gives the same hashes for a file
  and for its formatted text. With `--check`, a file that is not
  canonical gets `FMT_DIFF` and exit 1.
- `langc [--kit] check --json PROG` prints one JSON line of the schema
  `notary-check-v1`: `schema`, `ok`, `counts` (`parsed`, `typed`,
  `laws`) and `diagnostics` (`code`, `def`, `message`, `hint`). Each of
  the 84 diagnostic codes has one hint. A later version can add fields
  only (`docs/CHECK-JSON.md`).
- `langc [--db PATH] query FORM ARG` has 8 read-only forms: `name`,
  `hash`, `refs`, `dependents` and `history` (S3), and `callers HEX`,
  `type HEX` and `find-by-signature ARG` (S10). `find-by-signature`
  accepts a 64-hex type hash or a closed type expression.
- `langc [--kit] [--db PATH] mcp` is an MCP server on stdin and stdout
  (newline-delimited JSON-RPC 2.0, protocol version `2025-11-25`). Its
  7 tools are read-only: `check`, `fmt`, `query`, `callers`,
  `dependents`, `type` and `find_by_signature`. The limits are 1 MiB
  for each line, a JSON depth of 32, 16 MiB of query output and a 64
  MiB arena for each request.
- `SKILL.md` teaches the language with 5 graded examples that the gate
  checks (`examples/skill/`). `AGENTS.md` gives the rules for an agent.
- `docs/TOKENS.md` compares 4 tasks in notary-lang, Python and Rust.
  `build/toktool` counts pieces with a documented ASCII pre-tokenizer,
  and the gate verifies the table.

The discovery, funding and paid endpoint surface (S11, Q-S11-1 to
Q-S11-3):

- `langc [--kit] [--db PATH] serve (--stdio | --port N) [--config FILE]`
  runs the HTTP/1.1 server (`src/serve.h`, `src/serve.c`). `--stdio`
  uses stdin and stdout. `--port N` binds `127.0.0.1:N` only (`N` = 0
  gives an ephemeral port), accepts one connection at a time, replies
  with `Connection: close`, gives 408 after a 5 s read deadline, has no
  TLS, no threads and no fork, and ignores `SIGPIPE`. The fail-closed
  limits are: `GET` and `POST` only (405 with `Allow`), `HTTP/1.1` and
  `HTTP/1.0` only (505), a request line of at most 2048 bytes (414), at
  most 32 headers in a header block of at most 8192 bytes (431), no
  `Transfer-Encoding` (400), one valid decimal `Content-Length` for each
  `POST` (400), a body of at most 1 MiB (413), a JSON depth of 32, a 64
  MiB arena for each request, and 404 for an unknown path or a query
  string.
- `--config FILE` goes through `src/jsonin.c` and refuses an unknown
  key, a missing or wrong `schema`, an empty `facilitator`, a price with
  a leading zero and an invalid CAIP-2 or hex value (`SERVE_CONFIG`,
  exit 2). With no `--config`, the defaults are the placeholder values
  of `docs/serve.example.json`.
- The 3 free `GET` routes come from assets that the build embeds
  (`gen/embed_assets.c` writes `build/serve_assets.c`): `/openapi.yaml`
  (`application/yaml`), `/llms.txt` (`text/plain; charset=utf-8`) and
  `/.well-known/ai-donate.json` (`application/json`).
- The 3 paid `POST` routes are `/v1/check-circuit` (`"50000"` atomic
  units, 0.05 USD; `circuit_lower_program` and `cir_check`),
  `/v1/query-laws` (`"10000"`, 0.01 USD; `query_run_env`) and
  `/v1/verify-record-proof` (`"20000"`, 0.02 USD; `mmr_verify_inclusion`
  and `mmr_verify_consistency`, with a proof path limit of 64). In M0
  each paid route fails closed with `402 Payment Required` and makes no
  facilitator call and no network call, also when the config has
  `"placeholder": false`.
- The x402 v2 wire format (`src/x402.h`, `src/x402.c`): the
  `PAYMENT-REQUIRED` header is the strict RFC 4648 base64 text of the
  JSON body, and the body is the same JSON (`x402Version` 2, `scheme`
  `exact`, `network` `eip155:84532`, `asset`
  `0x036CbD53842c5426634e7929541eC2318f3dCF7e`, `payTo` the zero
  address, `maxTimeoutSeconds` 60 and `extra.placeholder` true). The
  server validates a `PAYMENT-SIGNATURE` header through a ladder of 8
  statuses and all 6 `accepted` fields; a v1 `X-PAYMENT` header gets a
  hint to use v2, and a duplicate `PAYMENT-SIGNATURE` header gives 400.
- The 5 discovery and funding files are `server.json` (MCP registry
  schema `2025-12-11`, name `io.github.MavenRain/notary-lang`, `version`
  `s10`, stdio metadata in `_meta`), `docs/openapi.yaml` (OpenAPI
  `3.1.0` as JSON text, which is valid YAML 1.2; 3 free and 3 paid
  routes with the 402 response, headers and schemas), `llms.txt` (each
  link names a file of the repository; placeholder and x402 notices),
  `funding.json` (schema `v1.1.1`, placeholder entity, `licenses`
  `spdx:MIT` and `spdx:Apache-2.0`, placeholder channels and plans) and
  `.well-known/ai-donate.json` (`version` 1, `placeholder` true,
  `policy.agents` `welcome`). The repository has no
  `.github/FUNDING.yml`: `MavenRain/.github/FUNDING.yml` stays the one
  sponsor channel for humans (Q-S11-3). `build/disctool` checks the 5
  files offline against 17 negative fixtures in `test/disc-bad/`.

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
  most (Q-S1-11 (a)). DONE in S9: the checker refuses a larger model
  (`GOV_MODEL_SIZE`) and a peak memory above 4,000,000,000 bytes
  (`GOV_MEM`; section 7).
- O12. The ZK proof of governance. RULED 2026-11-30 (USER): the
  `GovProof` proves the inference of a small distilled scorer only
  (Q-S1-12 (c)). DONE in S9 (Q-S9-1): the single PLONKish proof of
  section 7.
- O13. The zkVM. RULED 2026-11-30 (USER): SP1; S8 pins the release
  (Q-S1-13 (b)). CLOSED 2026-12-07 (S8): SP1 `v6.3.1` (commit
  `6a674dddf`), RV64IM ELF64 (section 7). Limits of the source check:
  the sources of the crates `elf` 0.7.4 and `rrs-succinct` 0.2.0 are
  not on disk, and there is no end-to-end SP1 prover run. Slice S8.
- O14. The funding files and the paid endpoint. RULED 2026-11-30 (USER):
  the account-wide `FUNDING.yml` and a native `langc serve` with
  placeholders (Q-S1-14 (a)). CLOSED 2026-12-08 (S11, Q-S11-1 to
  Q-S11-3): `langc serve` in x402 v2 placeholder mode and the 5
  discovery and funding files (`server.json`, `docs/openapi.yaml`,
  `llms.txt`, `funding.json`, `.well-known/ai-donate.json`, section 8).
  The repository has no `.github/FUNDING.yml`; the account file
  `MavenRain/.github/FUNDING.yml` stays the one sponsor channel for
  humans. Slice S11.
- O15. The host form of each base type (a core type in C or a domain
  family) and the run-time form of the record tree. RULED 2026-12-02
  (USER) for S4 (Q-S4-1 to Q-S4-6): the Words, Field, Record and ZK types
  are core types in C (`VIS_GUEST`), and `Log` is an opaque Merkle
  mountain range of at most 64 peak digests with no `fold`. FHE and MPC
  types: RULED 2026-12-06 (USER) for S7 (Q-S7-1, Q-S7-2): `Pk`, `Sk`,
  `Bk`, `Ct`, `Share p n`, `MacKey p n`, `Triple p n` and `Abort` are
  core types in C (`VIS_GUEST`). Governance types: RULED 2026-12-07
  (USER) for S9 (Q-S9-2): `Model`, `Prompt`, `Genome`, `Fitness`, `Seed`
  and `GovProof` are core types in C (`VIS_GUEST`), and S9 adds
  `GovRefusal`.
- O16. The Poseidon2 instance (Q-S3-1). RULED 2026-12-01 (USER): the
  paper instance (Q-S3-1 (a)). The BN254 scalar field, width 3, R_F 8,
  R_P 56, S-box x^5, external matrix circ(2, 1, 1), internal matrix
  diag(1, 1, 2) plus the all-ones matrix, round constants from the Grain
  LFSR. The sponge has rate 2. The input is a version element 1, a length
  element (the byte count), then the bytes as 31-byte big-endian chunks.
  The KAT is `permute(0, 1, 2)` of the HorizenLabs reference. Slice S3.
- O17. The SPDZ offline phase (`docs/PLAN.md` section 10, Q-S7-1). RULED
  2026-12-06 (USER, answer (a), in the S7 session ruling Q-S7-2): the
  dealer constructors `mpcMacKey` and `mpcTriple` are in `langc` for
  eval and the test grid only. The host has no offline protocol.
  Slice S7.
- O18. The MPC circuit form (`docs/PLAN.md` section 10, Q-S7-2). RULED
  2026-12-06 (USER, answer (a), in the S7 session ruling Q-S7-2): an
  arithmetic SPDZ circuit over `F p` plus a Bristol Fashion listing for
  the boolean sub-parts. Slice S7.
- O19. The scorer bound and the rest of the `GovProof` statement
  (Q-S9-1). RULED 2026-12-07 (USER, Q-S9-1 (a)): one static PLONKish
  proof within `k <= 16` (65,530 usable rows) covers the integer scorer
  inference, the argmax selection, the fitness floor and the R4 commit
  gate. Measured in S9: `D_in 64`, `H 29`, `pop 32` gives 63,429 rows
  and passes; `H 30` gives 65,605 rows and gets `GOV_PROOF` (section 7).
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
timeout of 1000 ms. `test/gate.sh` has 16 S3 db rows, and the 8 mutants of
`notary-lang-work/s3/u5-mutants.md` each turn a row red (8 of 8 killed).

Status 2026-12-03: S4 is complete. The USER ruled O15 for S4 and Q-S4-1
to Q-S4-6. The base signature (Words, Field, Record, ZK) is core in C
with check and eval. The RFC 9162 SHA-256 golden vectors pass in eval.
`src/db/export.c` `ex_next` also calls `ex_ready` on `defs[j].type` so a
definition waits for its type dependencies. The 14 mutants of
`notary-lang-work/s4/u5-mutants.md` each turn a row red (14 of 14 killed).
The gate gives 35 examples, 21 parse refusals, 207 check refusals, 193
evals, 38 wasm rows, 2001 differential rows with 0 failures and 21 db rows.

Status 2026-12-04: S5 is complete. The USER ruled Q-S5-1 to Q-S5-4. The
current IR has 4 run targets: Wasm (`-o`), C99 (`--c99`), native
(`--native`, libtcc in process) and ES module (`--esm`). `build/ubtool`
and `build/esmtool` scan the C99 and ES module text, and one clang UBSan
build of each C99 module gives 0 reports. The differential grid gives
2001 cases x 4 targets with 0 mismatches. The S4 base types stay refused
on each target. Of the 28 mutants of `notary-lang-work/s5/u5-mutants.md`,
27 turn a row red and 1 (`M1`, `nl_add` without `BigInt.asUintN`) is
equivalent on each lowered program, because `OP_NAT_ADD` requires
`AddFits` evidence. The gate gives 35 examples, 21 parse refusals, 207
check refusals, 193 evals, 38 wasm rows, 38 c99 modules, 38 ubtool
modules, 38 ubsan modules, 38 native builds, 38 esm modules, 21 ub bad
rows, 13 esm bad rows and 21 db rows.

Status 2026-12-05: S6 is complete. The USER ruled Q-S6-0 to Q-S6-4. One
constraint IR (`src/cir.h`, `src/front/circuit.c`) has two printers:
PLONKish (`--plonkish`, BN254, `notary-plonkish` v1 JSON) and AIR
(`--air`, Goldilocks, `notary-air` v1 JSON). The E-4 check `cir_check`
runs in process before `langc` writes, and `build/sattool` checks each
printed witness independently. `build/cirtool` gives 8 negative E-4
witness rows. Of the 17 mutants of `notary-lang-work/s6/u5-mutants.md`,
14 turn a row red and 3 (`M07`, `M07b`, `M07c`) are equivalent: each
removes one of the redundant `CIRCUIT_UNCONSTRAINED` layers, and the
two-site mutants `M07+M07b` and `M07+M07c` each turn a row red. The gate
gives 37 examples, 21 parse refusals, 207 check refusals, 193 evals, 40
wasm rows, 40 c99 modules, 40 ubtool modules, 40 ubsan modules, 40
native builds, 40 esm modules, 2001 differential cases x 4 targets with
0 mismatches, 21 ub bad rows, 13 esm bad rows, 21 db rows, 2 circuit
lowerings, 16 circuit refusals, 6 PLONKish circuits and 6 AIR circuits
with each witness `ok`, 14 sat bad rows, 15 air bad rows, the circuit
grid of 16 witnesses x 2 printers with 0 failures, 4 pinned circuit
outputs with 0 mismatches and 8 cir unsat rows. S7 is next.

Status 2026-12-06: S7 is complete. The USER ruled Q-S7-1 to Q-S7-4
(O15 for S7, O17 and O18). The host has 35 FHE and MPC core enumerators
with check and eval. Two printers give the FHE op graph (`--fhe`,
`notary-fhe` v1 JSON, `tfhe-128-bin-v1`) and the MPC circuit (`--mpc`,
`notary-mpc` v1 JSON over BN254 and Goldilocks, plain SPDZ with a
Bristol Fashion section). The E-5 check `fhe_check` and the E-6 check
`mpc_check` run in process before `langc` writes, and `build/fhetool`
and `build/mpctool` check each printed witness row independently.
`build/s7checktool` gives 44 negative E-5 and E-6 rows. Each of the 19
mutants of `notary-lang-work/s7/u5-mutants.md` turns a row red. The gate
gives 41 examples, 21 parse refusals, 217 check refusals, 242 evals, 44
wasm rows, 44 c99 modules, 44 ubtool modules, 44 ubsan modules, 44
native builds, 44 esm modules, 2001 differential cases x 4 targets with
0 mismatches, 21 ub bad rows, 13 esm bad rows, 22 db rows, 2 circuit
lowerings, 18 circuit refusals, 6 PLONKish circuits and 6 AIR circuits
with each witness `ok`, 14 sat bad rows, 15 air bad rows, the circuit
grid of 16 witnesses x 2 printers with 0 failures, 4 pinned circuit
outputs with 0 mismatches, 8 cir unsat rows, 1 FHE lowering, 11 FHE
refusals, 13 FHE graphs with 111 plain evals `ok`, 25 fhe bad rows, the
FHE grid of 38 cases with 0 mismatches, 1 MPC lowering, 19 MPC
refusals, 32 MPC circuits with 288 plain evals `ok`, 48 mpc bad rows,
the MPC grid of 39 cases x 2 fields with 0 mismatches, 2 pinned S7
outputs with 0 mismatches and 44 s7 check rows. S8 is next.

Status 2026-12-07: S8 is complete. The USER ruled Q-S8-1 to Q-S8-4
(O13). `langc build PROG --riscv OUT` writes a static RV64IM ELF64 for
SP1 `v6.3.1` (`6a674dddf`) with a `NOTARY` note, an unmapped hint page
and a SHA-256 commit of the 16 public-value bytes. `build/rvtool`
checks each image against the E-7 allowlist and runs it, and
`build/rvchecktool` gives 28 check rows of the writer. The check
against the SP1 source found the mismatches M1, M1b and M2a to M2c, and
each has a fix. Each of the 24 mutants of the S8 kill suite turns a row
red. The gate gives 41 examples, 21 parse refusals, 217 check refusals,
242 evals, 44 wasm rows, 44 c99 modules, 44 ubtool modules, 44 ubsan
modules, 44 native builds, 44 esm modules, 44 riscv modules, 2001
differential cases x 5 targets with 0 mismatches, 21 ub bad rows, 13
esm bad rows, 22 db rows, the S6 and S7 counts of the status of
2026-12-06 with no change, 44 riscv emit modules, 7 riscv refusals, 2
pinned riscv outputs with 0 mismatches, 71 riscv bad rows and 28 riscv
check rows. The open items H1, H2, H3 and O1 are in `docs/STATUS.md`.

Status 2026-12-07: S9 is complete. The USER ruled Q-S9-1 to Q-S9-4
(O15 for Governance and O19; O11 and O12 are done). The host has the
Governance core types and operations, the `NMOD` v1 integer engine, the
`SCORER` v1 scorer, the deterministic genetic algorithm and the single
`GovProof` circuit within `k <= 16`. `langc build PROG --gov OUT` is
the 10th build target, and `langc amend PROG` commits a winner in one
R4 transaction. The source audit found F1 and F2, and each has a fix:
the model load keeps one copy of the file, and the KV cache has
`kv_seq` positions. Each of the 42 mutants of the S9 kill suite turns a
row red. The gate gives 42 examples, 21 parse refusals, 239 check
refusals, 10 kit-only refusals, 265 evals, 42 ir lowerings, 10 ir
refusals, 45 wasm rows, 45 c99 modules, 45 ubtool modules, 45 ubsan
modules, 45 native builds, 45 esm modules, 45 riscv modules, 2001
differential cases x 5 targets with 0 mismatches, 21 ub bad rows, 13
esm bad rows, 23 db rows, 45 riscv emit modules, 7 riscv refusals, 2
pinned riscv outputs with 0 mismatches, 71 riscv bad rows, 28 riscv
check rows, 60 gov model checks, 3 gov emit modules, 2 bit-exact repeat
runs, 2 good amendments and 5 refused amendments, 20 gov refusals, 3
valid gov bundles (`govtool` and `sattool`), 2 pinned gov outputs with
0 mismatches, 32 gov bad rows and 25 gov check rows. The S6 and S7 rows
pass with 0 failures. The decisions D3 (the surface name `govAmend`)
and D10 (the single-copy model load) are not USER rulings, and they are
in `docs/STATUS.md` with the open items of S8.

Status 2026-12-08: S10 is complete. The USER ruled Q-S10-1 to Q-S10-4.
The host has the canonical formatter (`langc fmt`), the
`notary-check-v1` JSON diagnostics with a hint for each of the 84
codes, the query forms `callers`, `type` and `find-by-signature`, the
stdio MCP server with 7 read-only tools, `SKILL.md`, `AGENTS.md` and
`docs/TOKENS.md` (section 8). The source audit found 12 findings, and
each has a fix and a regression test. Each of the 28 mutants of the S10
kill suite turns a row red. The S10 gate rows: the `fmt` fixed point on
43 examples and 321 tests with 0 diffs, the `fmt` hash invariance on 38
fixtures with 0 mismatches, 14 `check --json` rows, 87 `query` checks,
43 MCP requests, 5 skill examples and a token table of 4 tasks x 3
languages with 0 drift. The rows of S1 to S9 pass with 0 failures. The
S10 decisions that are not USER rulings are in `docs/STATUS.md`.

Status 2026-12-08: S11 is complete, and milestone M0 is complete (slices
S1 to S11). The USER ruled Q-S11-0 to Q-S11-4 (O14 is closed). The host
has the HTTP/1.1 server `langc serve` in x402 v2 placeholder mode,
`docs/serve.example.json`, build-time embedded assets
(`gen/embed_assets.c` -> `build/serve_assets.c`), the 5 discovery and
funding files (`server.json`, `docs/openapi.yaml`, `llms.txt`,
`funding.json`, `.well-known/ai-donate.json`), `build/servetool` and
`build/disctool` (section 8). The Q-S11-0 fact-check found no document
that disagrees with the printer: an atomic Sigma body prints as
`Sigma (x : A) B`, and a non-atomic body in a full-term position prints
as `(x : A) * B`. The S11 source audit fixed its findings, each with a
test, and each of the 37 mutants of the S11 kill suite turns a row red
(37/37 killed, 0 survived). The S11 gate rows: `serve http` (3 free, 3
paid-402, 20 limit checks), `serve x402` (48 wire checks, 26 tool
handler checks), `serve loopback` (7 socket checks), `discovery files`
(5 valid, 17 bad refused) and `serve assets` (3 routes byte-identical).
The 23 `check-clang` groups give 0 warnings, the `build` target makes 22
binaries (`langc` and 21 TinyCC tools), and all prior slice rows pass
with 0 failures. The S11 decisions that are not USER rulings (D-U3-1 to
D-U3-4, D-U4-1 and D-U5-1) are in `docs/STATUS.md`.

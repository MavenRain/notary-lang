# notary-lang status

The build implements slices S1 to S4 of `docs/PLAN.md` section 9. S4 (the
base signature: words, field, record and ZK, with check and eval) is
complete on 2026-12-03. Slice S5 (the C99, native and ES module targets)
is not started.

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

## Remaining M0 work

1. S5: the C99, native and ES module targets. It needs the S5 survey and rulings.
2. S6: the PLONKish and AIR printers for the ZK group.
3. S7: the FHE and MPC groups (O17, O18 open).
4. S8 to S11: the zkVM ELF, governance (O19 open) and the funding files.

## Known limits

- `langc eval` has a step limit (`EVAL_FUEL`, 20000000) and a depth limit
  (`EVAL_DEPTH`, 2000). These are host tool limits (`SPEC.md` O20).
- A fold over a run-time tree refuses with `REFUSE_RUNTIME_TREE`, and a
  function value at run time refuses with `REFUSE_RUNTIME_CLOSURE` (host).
- S4 types are not Wasm entry types (non-`Nat`/`Flag` definitions are
  skipped during lowering), and IR lowering (`src/front/lower.c`,
  `REFUSE_LOWER`) refuses any residual S4 operation inside a lowered
  `Nat`/`Flag` entry. Check and eval accept them.
- `Log` holds at most 64 peak digests, so it holds at most 2^64 - 1
  leaves. `BYTES_MAX` bounds the index of `Bytes n`.

## Internal boundaries

`src/front/` holds the lexer, the parser, the checker (`check.c`), the
evaluator (`eval.c`) and the Wasm lowering (`lower.c`). `src/base/` holds
the field arithmetic (`field.c`), SHA-256 (`sha256.c`) and the Merkle
mountain range (`merkle.c`); the `BASE` group of the `Makefile` also links
`src/db/fr.c`, `src/db/poseidon2.c` and `src/db/tree.c`. `src/db/` holds
the database verbs (`db.c`, `store.c`, `export.c`, `query.c`).
`test/gate.sh` checks the example, parse, check, eval, ir, wasm,
differential and db tables. A program cannot use `Nat` arithmetic in guest
mode (`REFUSE_KIT`).

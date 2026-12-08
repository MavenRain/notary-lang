---
name: notary-lang
description: Write, check, format, query, and build notary-lang programs for total off-chain append-only content-hash records with ZK, FHE, MPC, and governance. Do not use it for general IO, unbounded loops, floating point, or on-chain EVM contracts.
---

# notary-lang

notary-lang is a total domain-specific language for an off-chain, append-only public record of content hashes, with ZK, FHE, MPC, and governance. The compiler refuses every program that can cause a runtime error. A codebase is one SQLite database of hash-keyed checked definitions (`notary.db` by default).

## When to use

Use notary-lang when the task requires one or more of these:

- Total computation with no runtime trap, overflow, division by zero, or out-of-bounds slice.
- An append-only SHA-256 or Poseidon2 log (`Log`, `Root`, `verifyInclusion`, `verifyConsistency`).
- One source compiled to Wasm, C99, native binary, ES module, PLONKish circuit (BN254), AIR (Goldilocks), FHE op graph (TFHE), MPC circuit (SPDZ), SP1 RV64IM ELF64, or a governance bundle.
- Hash-addressed codebase queries and transactional updates (`add`, `rename`, `query`, `mcp`, `amend`).

Use a different language for quick throwaway scripts, unbounded loops, general IO, floating point, UI code, or on-chain EVM smart contracts.

## The loop

Build the compiler once with `make build`. Then repeat for each edit:

1. Edit `PROG` in guest mode (do not pass `--kit` for user programs).
2. Run `build/langc check --json PROG`. It writes one `notary-check-v1` JSON line to stdout.
3. If `ok` is `false`, inspect `diagnostics[0].code`, `def`, `message`, and `hint`, fix the named definition, and return to step 2.
4. Run `build/langc fmt PROG` and save its output so `build/langc fmt --check PROG` exits 0.
5. Commit checked definitions to the SQLite codebase with `build/langc [--db PATH] add PROG`, or emit an artifact with `build/langc build PROG TARGET`.

## Commands

All verbs live in `build/langc` (`src/main.c`):

- `langc check [--json] PROG`: type-check a guest program (add `--kit` only for kit tests).
- `langc fmt [--check] PROG`: print canonical source, or exit 1 (`FMT_DIFF`) if not canonical.
- `langc eval PROG NAME [ARGS...]`: normalize and print a definition.
- `langc ir PROG` and `langc abi PROG`: print lowered IR or ABI.
- `langc build PROG TARGET`: emit one of the 10 build targets:
  - `-o OUT [--runtime]` (Wasm), `--c99 OUT` (C99), `--esm OUT` (ES module), `--native OUT` (native binary)
  - `--plonkish OUT` (BN254 PLONKish), `--air OUT` (Goldilocks AIR)
  - `--fhe OUT` (TFHE op graph), `--mpc OUT` (SPDZ MPC circuit)
  - `--riscv OUT` (SP1 RV64IM ELF64), `--gov OUT` (governance bundle, requires `--model PATH --scorer PATH`)
- `langc [--db PATH] add PROG`: check and commit definitions in one SQLite transaction.
- `langc [--db PATH] export DIR` and `langc [--db PATH] rename OLD NEW`: export or rebind names without changing hashes.
- `langc [--db PATH] query FORM ARG`: run one of the 8 read-only query forms: `name`, `hash`, `refs`, `dependents`, `history`, `callers`, `type`, `find-by-signature`.
- `langc [--db PATH] --model PATH --scorer PATH amend PROG`: run deterministic governance evolution and commit the winner transactionally.
- `langc [--db PATH] mcp`: serve JSON-RPC over stdio with 7 tools: `check`, `fmt`, `query`, `callers`, `dependents`, `type`, `find_by_signature`.
- `langc [--db PATH] serve (--stdio | --port N) [--config FILE]`: serve HTTP/1.1 on stdio or `127.0.0.1:N` with 3 free discovery routes (`/openapi.yaml`, `/llms.txt`, `/.well-known/ai-donate.json`) and 3 paid x402 v2 placeholder routes (402 in M0; see `server.json`, `docs/openapi.yaml`, `llms.txt`, `funding.json`).

## Diagnostics

`langc check --json PROG` emits `notary-check-v1` (`docs/CHECK-JSON.md`): `{"schema":"notary-check-v1","ok":bool,"counts":{"parsed":N,"typed":N,"laws":N},"diagnostics":[...]}`.

- Exit `0`: accepted (`ok: true`, `diagnostics: []`).
- Exit `1`: compiler refusal (`ok: false`, one object with `code`, `def`, `message`, `hint`).
- Exit `2`: `IO` / `IO_SIZE` fault (JSON with zero counts) or `USAGE` fault (stderr only).
- Common refusal codes: `TYPE_MISMATCH`, `NAME_UNKNOWN`, `REFUSE_KIT` (avoid kit-only types like `Nat` or `state` in guest code), `REFUSE_TRAP` (use `addFits`, `mulFits`, `sliceFits`, `nonZero`), `REFUSE_PARTIAL`, `REFUSE_REC`, `FMT_DIFF` (run `langc fmt`).

## Examples

1. Total `U64` addition proved safe at compile time with `fits`.
File: `examples/skill/g1.lang`

```notary
def sum42 : U64 :=
  u64Add 40 2 fits
```

2. Checked `U64` addition and nonzero division returning `Option U64`.
File: `examples/skill/g2.lang`

```notary
def safeAddDiv : U64 -> U64 -> U64 -> Option U64 :=
  fun (a b c : U64) => bind (addFits a b) (fun (w : AddFits a b) => bind (nonZero c) (fun (d : NonZero U64) => some (u64Div (u64Add a b w) d)))
```

3. Append-only SHA-256 log append, root read, and inclusion verification.
File: `examples/skill/g3.lang`

```notary
def leaf0 : Bytes 1 :=
  0x2a

def log1 : Log Sha256 :=
  logAppend Sha256 1 (logEmpty Sha256) leaf0 fits

def root1 : Root Sha256 :=
  logRoot Sha256 log1

def inc1 : Bool :=
  verifyInclusion Sha256 root1 (mkInclusion Sha256 0 1 (fmUnit (Digest Sha256))) 1 leaf0
```

4. BN254 zero-knowledge relation, statement, witness proof, and verification.
File: `examples/skill/g4.lang`

```notary
def sqRel : F BN254 -> F BN254 -> Type 0 :=
  fun (p w : F BN254) => Path (F BN254) (fMul BN254 w w) p

def sqStmt : Stmt (F BN254) :=
  mkStmt (F BN254) 9

def sqProof : Proof :=
  zkProve (F BN254) (F BN254) sqRel sqStmt (mkWitness (F BN254) 3) refl

def sqOk : Bool :=
  zkVerify (F BN254) (F BN254) sqRel sqStmt sqProof
```

5. TFHE bit encryption, homomorphic XOR gate, and decryption.
File: `examples/skill/g5.lang`

```notary
def sk : Sk :=
  fheSk 1

def c1 : Ct :=
  fheEncrypt (fhePk sk) true

def c2 : Ct :=
  fheEncrypt (fhePk sk) false

def gateOut : Bool :=
  fheDecrypt sk (fheXor (fheBk sk) c1 c2)
```

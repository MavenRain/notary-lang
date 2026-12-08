# AGENTS.md

notary-lang is a total domain-specific language for an off-chain, append-only public record of content hashes, with ZK, FHE, MPC, and governance. A codebase is one SQLite file (`notary.db` by default) of hash-keyed checked definitions; names point to hashes.

Status: milestone M0 complete (slices S1 to S11: compiler, SQLite codebase, 10 build targets, governance, `fmt`, `check --json`, `query`, `mcp`, `serve`, discovery and funding files, `SKILL.md`, and `docs/TOKENS.md`).

## When to use

- Use notary-lang when a program must not trap at run time, appends to or checks a content-hash log, requires deterministic governance amendments, or targets circuits, FHE, MPC, or SP1 from one source.
- Use another language for throwaway scripts, unbounded loops, general IO, floating point, UI code, or on-chain EVM contracts.

## The loop

1. Edit `PROG` in guest mode (omit `--kit` for user code).
2. Run `build/langc check --json PROG` (`docs/CHECK-JSON.md`, schema `notary-check-v1`).
3. When `ok` is `false`, apply `diagnostics[0].hint` to `diagnostics[0].def` (keyed by `code`) and re-run `check --json`.
4. Format with `build/langc fmt PROG` so `build/langc fmt --check PROG` exits 0.
5. Commit checked definitions with `build/langc [--db PATH] add PROG`.

## Codebase queries and MCP

Prefer database queries over scanning exported text:

- `langc [--kit] [--db PATH] query FORM ARG` (8 forms):
  - `name NAME`, `hash HEX`, `refs HEX`, `dependents HEX`, `history NAME`, `callers HEX`, `type HEX`, `find-by-signature HEX_OR_TYPE`.
- `langc [--kit] [--db PATH] mcp` serves JSON-RPC over stdio with 7 tools:
  - `check`, `fmt`, `query`, `callers`, `dependents`, `type`, `find_by_signature`.
- `langc [--kit] [--db PATH] serve (--stdio | --port N) [--config FILE]` serves HTTP/1.1 on stdio or `127.0.0.1:N` (`docs/serve.example.json`): 3 free `GET` discovery routes (`/openapi.yaml`, `/llms.txt`, `/.well-known/ai-donate.json`) and 3 paid `POST` routes (`/v1/check-circuit`, `/v1/query-laws`, `/v1/verify-record-proof`) that fail closed with `402 Payment Required` in x402 v2 placeholder mode (no facilitator call, no real payment in M0).
- Other codebase verbs: `add PROG`, `export DIR`, `rename OLD NEW`.

## Build targets and Governance

`langc [--kit] [--model PATH --scorer PATH] build PROG TARGET` supports 10 targets:

- `-o OUT [--runtime]` (Wasm), `--c99 OUT` (C99), `--esm OUT` (ES module), `--native OUT` (native executable)
- `--plonkish OUT` (BN254 PLONKish circuit), `--air OUT` (Goldilocks AIR)
- `--fhe OUT` (TFHE op graph), `--mpc OUT` (SPDZ MPC circuit)
- `--riscv OUT` (SP1 RV64IM ELF64), `--gov OUT` (governance bundle, with `--model` and `--scorer`)

Governance amendment: `langc [--kit] [--db PATH] --model PATH --scorer PATH amend PROG` runs the `NMOD` v1 model and `SCORER` v1 genetic algorithm under the E-8 memory budget and commits the winner transactionally (or refuses with `GOV_AMEND`).

## References and gate

- Agent guide and 5 checked examples: `SKILL.md` (`examples/skill/g1.lang`..`g5.lang`).
- Structured diagnostic schema: `docs/CHECK-JSON.md`.
- Token efficiency comparison: `docs/TOKENS.md`.
- Discovery and funding files (placeholder values in M0): `server.json` (MCP registry `2025-12-11`), `docs/openapi.yaml` (OpenAPI `3.1.0`), `llms.txt`, `funding.json` (`v1.1.1`), and `.well-known/ai-donate.json`. Human sponsorship uses the account-wide `MavenRain/.github/FUNDING.yml` (no repo `.github/FUNDING.yml`); agent payments use x402 v2 placeholder headers and fail closed with 402.
- Server and discovery verifiers: `build/servetool` (HTTP/1.1, loopback, x402, handlers) and `build/disctool` (5 valid files, 17 bad fixtures in `test/disc-bad/`).
- Full verification gate: `make check`.

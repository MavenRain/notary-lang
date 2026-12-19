# notary-lang

notary-lang is a domain-specific language for an off-chain, append-only
public record of content hashes, with ZK, FHE and MPC. An LLM of at most
3 GB governs it, with genetic algorithms for amendments and ZK proofs of
its governance. The compiler refuses each program that can cause a runtime
error. A codebase is one SQLite database of typed, checked definitions.
Each definition has the hash of its syntax tree as its key. Text files are
an input format and an export view.

It comes from lang-template with the tcc-wasm host (TinyCC). Status:
slices S1 to S11 of `docs/PLAN.md` section 9 are complete, and milestone
M0 is complete (`docs/STATUS.md`). `langc build` writes Wasm, C99, a
native executable,
an ES module, a PLONKish circuit (`--plonkish`, BN254), an AIR
(`--air`, Goldilocks), an FHE op graph (`--fhe`, TFHE), an MPC
circuit (`--mpc`, SPDZ over BN254 or Goldilocks), a static RV64IM ELF64
image for SP1 `v6.3.1` (commit `6a674dddf`, `--riscv OUT`) or a
Governance bundle (`--gov OUT`: `notary-gov` v1 JSON with one PLONKish
`GovProof`). These are the 10 build targets. The 5-way
differential grid checks 2001 cases x 5 targets with 0 mismatches, and
`build/rvtool` and `build/rvchecktool` check the E-7 allowlist and writer
invariants (45 modules, 71 bad rows, 28 check rows, 2 pinned outputs).

`langc --model PATH --scorer PATH build PROG --gov OUT` and `langc
[--db PATH] --model PATH --scorer PATH amend PROG` are the Governance
commands (S9). The model is an `NMOD` v1 integer file of at most
3,000,000,000 bytes, and the scorer is a `SCORER` v1 file. The static
E-8 check keeps the peak memory at or below 4,000,000,000 bytes.
`amend` commits the winner of the genetic algorithm in one transaction,
or it refuses with `GOV_AMEND`. `build/govtool` verifies a bundle
independently, and `build/govchecktool` gives 60 checks and 25 check
rows. The gate has 3 emit modules, 2 bit-exact repeat runs, 2 good and
5 refused amendments, 20 refusals, 3 valid bundles, 32 bad rows and 2
pinned outputs for Governance.
`docs/PLAN.md` holds the rulings, the slices and the open questions.

## Building the compiler

`make build` uses TinyCC for the compiler, SQLite and all tools. Use the
`tcc` revision in [PIN](PIN) on your PATH with its header and runtime
installed under `$HOME/.local` (override with `TCC_HOME`).

On Apple Silicon, TinyCC links ELF objects into a native executable.
It needs a matching ELF archive of libtcc. To build it once, start in a
clean checkout of the pinned TinyCC revision and run

```sh
./configure --cc=tcc --prefix="$HOME/.local"
make GITHASH=no ONE_SOURCE=yes libtcc.a
cp -n libtcc.a "$HOME/.local/lib/libtcc-tiny.a"
```

This leaves any existing Mach-O `libtcc.a` in place. To use a different
ELF archive, run `make -B build TCC_LIB=/absolute/path/to/libtcc.a` in
this project and keep `TCC_LIB` set for subsequent builds.

`make check-tcc` checks that the build recipes do not use `CC`.
`make check` also runs independent Clang syntax checks and compares the
generated C99 under TinyCC, Clang and Clang with UBSan.

### Optional Warrant check

After the ordinary checks pass, `make check` runs the trusted sibling
`../warrant-gate/build/warrant-advisory notary` if available. It checks
four C helpers emitted by the Notary compiler. A warning leaves the
consumer result unchanged. `make build` has no Warrant dependency.

For `UNAVAILABLE`, use sibling directories named `errand-lang`, `notary-lang`,
`warrant-lang` and `warrant-gate`. Follow the pinned toolchain instructions
in `../warrant-gate/README.md` and run `make build` in `../warrant-gate`.
For `FAILED or INCONCLUSIVE`, run `build/warrant-gate check notary` there
and inspect the first `BLOCK` or host error. This manual command exits
nonzero on failure.

### Required Warrant check for changes

Run `make check-required` here before submitting changes. It runs the
ordinary suite and advisory first, then uses the sibling Errand compiler
to enforce the [gate's selection rules](../warrant-gate/README.md#required-checks-for-pending-changes)
across the four sibling Git checkouts. Build changed compilers first.
Shared emitter changes require both producers. An unavailable or
inconclusive required check fails Make.

Expect a zero exit and a final `VERIFIED working tree` line for affected
changes. `UNAFFECTED` means no proof ran in the required step. Selection
includes staged, unstaged and nonignored untracked changes against each
local `HEAD`. The result covers the working files only. Resolve mixed
staged and unstaged versions of the same file before running the target.

## When to use notary-lang

| Use it when | Use something else when |
|---|---|
| A program must not fail at run time | Quick scripts where a crash is acceptable (Python) |
| One source must give a circuit, an FHE op graph, an MPC circuit or a zkVM ELF | General systems code (Rust, C) |
| Agents change the code and must see only checked states | The code is not in the notary-lang database |
| The program appends to or verifies a public record of content hashes | On-chain contracts (no EVM target) |
| Governance amendments need a bounded deterministic model and a ZK proof (`--gov`, `amend`) | Unbounded or non-deterministic agent orchestration |
| An agent edits via canonical formatting, JSON diagnostics, codebase queries, or stdio MCP | General-purpose IDE or multi-language workspace tooling |

## Files

- `design/DESIGN.md`: the request, verbatim. It is the only source of the
  core types and the core operations.
- `docs/PLAN.md`: the rulings, the reading, the slices, the open questions.
- `AGENTS.md`: how an agent uses the language.
- `SPEC.md`: the specification. Fill each section.
- `formers/FORMERS.md`: the type formers. `formers/tcc-wasm.md` gives their
  status on the tcc-wasm host.
- `probe/CAPABILITY.md`: the host probe.
- `docs/STATUS.md` and `docs/VALIDATION.md`: the status and the gate results.
- `docs/host/README.md`: how to build and test the host kit, and how to
  replace the sample domain in `domain/`.
- `src/fhe.h`, `src/front/fhe.c` and `src/fhe.c`: the FHE op graph, the
  E-5 check and the `--fhe` printer (S7).
- `src/mpc.h`, `src/front/mpc.c` and `src/mpc.c`: the MPC circuit, the
  E-6 check and the `--mpc` printer (S7).
- `src/riscv.h` and `src/riscv.c`: the `--riscv OUT` writer for a static
  RV64IM ELF64 image for SP1 `v6.3.1` (S8).
- `test/rvtool.c` (`build/rvtool`), `test/rvchecktool.c`
  (`build/rvchecktool`) and `test/rvcheck/expect.txt`: the E-7 checker
  and runner, the 28 writer check rows and the 63 bad-input rows (S8).
- `src/gov/model.{h,c}`, `src/gov/ga.{h,c}`, `src/gov/proof.{h,c}` and
  `src/front/gov.{h,c}`: the `NMOD` v1 integer engine, the `SCORER` v1
  scorer and the genetic algorithm, the `GovProof` circuit, and the
  `--gov OUT` writer with the `amend` steps (S9).
- `test/govtool.c` (`build/govtool`), `test/govchecktool.c`
  (`build/govchecktool`), `test/gov/` and `test/govcheck/`: the
  independent bundle verifier, the 60 checks and the 25 check rows, the
  guest programs with the 2 fixtures, and the bad-input rows (S9).
- `SKILL.md` and `examples/skill/g1.lang`..`g5.lang`: the agent skill
  guide and its 5 checked guest examples (S10).
- `docs/CHECK-JSON.md` and `docs/TOKENS.md`: the `notary-check-v1`
  JSON diagnostic schema and the pre-tokenizer token efficiency table (S10).
- `src/fmt.{h,c}`, `src/check_json.{h,c}`, `src/jsonin.{h,c}` and
  `src/mcp.{h,c}`: the canonical formatter, structured `check --json`
  output and hint table, JSON reader, and stdio MCP server (S10).
- `test/fmttool.c` (`build/fmttool`), `test/mcptool.c` (`build/mcptool`),
  `test/skilltool.c` (`build/skilltool`) and `test/toktool.c`
  (`build/toktool`): the S10 formatter, MCP, skill parity, and token
  table verifiers (S10).
- `src/serve.{h,c}`, `src/x402.{h,c}`, `gen/embed_assets.c`
  (`build/serve_assets.c`) and `docs/serve.example.json`: the HTTP/1.1
  `langc serve` server, x402 v2 placeholder mode, build-time embedded
  discovery assets and placeholder config (S11).
- `server.json`, `docs/openapi.yaml`, `llms.txt`, `funding.json` and
  `.well-known/ai-donate.json`: the 5 discovery and funding files with
  placeholder values (MCP registry `2025-12-11`, OpenAPI `3.1.0`,
  `funding.json` `v1.1.1`; the account file
  `MavenRain/.github/FUNDING.yml` stays the one sponsor channel for
  humans) (S11).
- `test/servetool.c` (`build/servetool`), `test/disctool.c`
  (`build/disctool`) and `test/disc-bad/`: the S11 server loopback, x402
  and tool-handler verifier, and the offline discovery-file validator
  with 17 negative fixtures (S11).

## Codebase verbs

The codebase is a SQLite file: `notary.db` in the current directory, or the
file that `--db PATH` gives. The key of each definition is the hash of its
checked term and its type.

- `langc add PROG`: checks PROG, then writes its definitions, refs and names
  in one transaction. It prints one line of counts.
- `langc export DIR`: writes the program of the database to
  `DIR/program.lang`.
- `langc rename OLD NEW`: gives the definition of OLD the name NEW. The hash
  does not change. The checker reads the renamed program before the commit.
- `langc query FORM ARG`: reads the database. It prints one JSON object on
  each line, in the order of name, then hash (history: in log order). No
  match gives no line and exit 0. The forms:
  - `name NAME`: the hash and the kind of NAME.
  - `hash HEX`: the kind, the type hash and the names of the definition.
  - `refs HEX`: each definition that HEX refers to directly, with its name
    (empty when it has no name).
  - `dependents HEX`: each named definition that refers to HEX, directly or
    through other definitions.
  - `history NAME`: each add or rename row of the log that names NAME.
  - `callers HEX`: each definition that directly references HEX, with its
    name (empty when it has no name).
  - `type HEX`: the type hash and guest surface type text of HEX.
  - `find-by-signature ARG`: each named term definition whose type hash
    matches HEX or the canonical type hash of the closed type expression ARG.
- `langc --model PATH --scorer PATH amend PROG`: does the Governance run
  of PROG and checks the winner again before it opens the database, then
  adds the winner in one transaction (S9). A failure prints one fault
  line and `GOV_AMEND`, and the database does not change.
- `langc fmt [--check] PROG`: prints the one canonical form of PROG, or
  exits 1 (`FMT_DIFF`) with `--check` when the file is not canonical (S10).
- `langc [--kit] check --json PROG`: prints one `notary-check-v1` JSON
  line with `ok`, `counts`, and `diagnostics` including deterministic
  repair hints (`docs/CHECK-JSON.md`, S10).
- `langc [--kit] [--db PATH] mcp`: serves JSON-RPC over stdio with 7
  tools (`check`, `fmt`, `query`, `callers`, `dependents`, `type`,
  `find_by_signature`) against the compiler and database (S10).
- `langc [--kit] [--db PATH] serve (--stdio | --port N) [--config FILE]`:
  runs the HTTP/1.1 server on stdio or `127.0.0.1:N` (`N` = 0 ephemeral)
  with 3 free `GET` discovery routes (`/openapi.yaml`, `/llms.txt`,
  `/.well-known/ai-donate.json`) and 3 paid `POST` routes
  (`/v1/check-circuit`, `/v1/query-laws`, `/v1/verify-record-proof`)
  that fail closed with `402 Payment Required` and x402 v2 placeholder
  headers (defaults match `docs/serve.example.json`, S11).

A fault gives one line `{"fault":VERB,"hash":...,"name":...,"constraint":...}`
and exit 1, and the database does not change. When a different process holds
the write lock for more than 1 s, the constraint is `busy`.

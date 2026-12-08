# notary-lang status

The build implements slices S1 to S11 of `docs/PLAN.md` section 9, and
milestone M0 is complete. S9 (the
Governance target, the pure integer `NMOD` v1 engine, the deterministic
genetic algorithm, the `GovProof` PLONKish circuit and the R4 `amend`
transaction) is complete on 2026-12-07. S10 (the agent surface: `langc
fmt`, `langc check --json`, the 3 new `query` forms, the stdio `langc mcp`
server, `SKILL.md`, `AGENTS.md`, the README table and `docs/TOKENS.md`)
is complete on 2026-12-08. S11 (the discovery and funding files, the
OpenAPI description, the `langc serve` x402 endpoint and the registry
entry) is complete on 2026-12-08.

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
- The canonical formatter (`src/fmt.h`, `src/fmt.c`): a pure printer of
  the surface syntax tree (`DeclList` of `src/front/ast.h`) with the
  print levels L0 to L5, merged binder runs and a loop walk of left
  spines (a spine of 100,000 nodes
  prints). `fmt_decls_equal` compares 2 syntax trees by structure.
  The printer uses `(x : A) * B` when a full-term position lets a
  non-atomic Sigma body print without parentheses.
  `langc fmt [--check] PROG` exits 0 for a canonical file, 1 for a
  refusal or for `FMT_DIFF` with `--check`, and 2 for `IO` or `USAGE`.
  `langc add` gives the same hashes for a file and for its formatted
  text (S10).
- The JSON diagnostic output (`src/check_json.h`, `src/check_json.c`,
  `docs/CHECK-JSON.md`): `langc [--kit] check --json PROG` prints one
  `notary-check-v1` line (`schema`, `ok`, `counts.{parsed,typed,laws}`
  and `diagnostics[0].{code,def,message,hint}`). `check_law_count`
  (`src/front/check.h`, `src/front/check.c`) counts the discharged laws.
  The sorted `HINT_TABLE` has 84 rows, one for each of the 84 diagnostic
  codes in `src/` (`FMT_DIFF` and `QUERY_SIG` included).
  `check_json_string_n` takes a length, and it writes a NUL byte as
  `\u0000` and an invalid UTF-8 byte as `U+FFFD` (S10).
- The S10 `query` forms (`src/db/query.h`, `src/db/query.c`,
  `src/db/export.h`, `src/db/export.c`): `callers HEX`, `type HEX` and
  `find-by-signature ARG` join the 5 forms of S3 (`name`, `hash`, `refs`,
  `dependents`, `history`), which gives 8 read-only forms. `callers` is
  the dual of `refs` (a caller with no name has an empty name). `type`
  prints the type text through `export_type_text` in a read snapshot
  (`BEGIN` and `ROLLBACK`). `find-by-signature` accepts a 64-hex type
  hash or a closed type expression, and it reads `defs` through the
  index `defs_type`. `QueryEnv.out_limit` stops a row stream at a byte
  limit (S10).
- The strict JSON reader (`src/jsonin.h`, `src/jsonin.c`): RFC 8259, a
  depth limit of 32, full UTF-8 and surrogate validation, and a refusal
  of each duplicate key (an FNV-1a hash table for an object of more than
  16 keys) (S10).
- The MCP server (`src/mcp.h`, `src/mcp.c`): `langc [--kit] [--db PATH]
  mcp` reads newline-delimited JSON-RPC 2.0 on stdin and replies on
  stdout. The protocol version is `2025-11-25`, and the server also
  negotiates `2025-06-18`, `2025-03-26` and `2024-11-05`. The 7
  read-only tools are `check`, `fmt`, `query`, `callers`, `dependents`,
  `type` and `find_by_signature`. The limits are 1 MiB for each line, 16
  MiB of query output (`MCP_QUERY_OUT_MAX`) and a 64 MiB arena for each
  request. The server ignores `SIGPIPE` (a broken pipe gives exit 2),
  and it does not create a database that is missing (S10).
- The agent documents: `SKILL.md` with the 5 guest examples
  `examples/skill/g1.lang` to `g5.lang`, `AGENTS.md`, the `README.md`
  sections `## When to use notary-lang`, `## Files` and `## Codebase
  verbs`, and `docs/TOKENS.md` with the 12 comparison files of
  `test/tokens/` (4 tasks in notary-lang, Python and Rust). The token
  table totals are 310 pieces, 951 bytes and 14 lines for notary-lang,
  910 pieces, 3025 bytes and 91 lines for Python, and 1213 pieces, 3486
  bytes and 123 lines for Rust (S10).
- The S10 tools (TinyCC): `build/fmttool` (`test/fmttool.c`),
  `build/mcptool` (`test/mcptool.c`), `build/skilltool`
  (`test/skilltool.c`) and `build/toktool` (`test/toktool.c`). The
  `build` target makes 20 binaries: `langc` and 19 TinyCC tools (S10).
- The S10 gate rows: `fmt fixed point: 43 examples / 321 tests / 0
  diffs`, `fmt hash invariance: 38 fixtures / 0 mismatches`, `check
  json: 2 ok / 4 refused / 8 usage`, `query s10: 87 checks`, `mcp: 43
  requests / 21 tool calls / 22 error checks`, `skill examples: 5
  checked` and `tokens: 4 tasks x 3 langs verified (0 drift)`. The S10
  source audit fixed 12 findings (M-1 to M-4 and L-1 to L-8), each with
  a regression test. Each of the 28 mutants of the S10 kill suite fails
  a gate row (28/28 killed, 0 survived). The 21 `check-clang` groups
  give 0 warnings, and `make check` and `fronttool` pass with 0
  failures (S10).
- The HTTP server (`src/serve.h`, `src/serve.c`): `langc [--kit] [--db
  PATH] serve (--stdio | --port N) [--config FILE]`. `--stdio` uses
  stdin and stdout. `--port N` binds `127.0.0.1:N` only, and `N` = 0
  gives an ephemeral port. The server accepts one connection at a time,
  replies with `Connection: close` and gives 408 after a read deadline
  of 5 s. It has no TLS, no threads and no fork, and it ignores
  `SIGPIPE`. The limits fail closed: only `GET` and `POST` (405 with
  `Allow`), only `HTTP/1.1` and `HTTP/1.0` (505), a request line of at
  most 2048 bytes (414), at most 32 headers in a header block of at most
  8192 bytes (431), no `Transfer-Encoding` (400), one valid decimal
  `Content-Length` for each `POST` (400), a body of at most 1 MiB (413),
  a JSON depth of 32 and a 64 MiB arena for each request. An unknown
  path or a query string gives 404 (S11).
- The 3 free `GET` routes come from assets that the build embeds
  (`gen/embed_assets.c` writes `build/serve_assets.c`): `/openapi.yaml`
  (`application/yaml`), `/llms.txt` (`text/plain; charset=utf-8`) and
  `/.well-known/ai-donate.json` (`application/json`) (S11).
- The 3 paid `POST` routes: `/v1/check-circuit` (price `"50000"` atomic
  units, 0.05 USD; `circuit_lower_program` and `cir_check`),
  `/v1/query-laws` (`"10000"`, 0.01 USD; `query_run_env`) and
  `/v1/verify-record-proof` (`"20000"`, 0.02 USD;
  `mmr_verify_inclusion` and `mmr_verify_consistency`, with a proof path
  limit of 64). In M0 each paid route fails closed with `402 Payment
  Required`. The server makes no facilitator call and no network call,
  also when the config has `"placeholder": false` (S11).
- The x402 v2 wire format (`src/x402.h`, `src/x402.c`): the
  `PAYMENT-REQUIRED` header is the strict RFC 4648 base64 text of the
  JSON body, and the body is the same JSON (`x402Version` 2, `scheme`
  `exact`, `network` `eip155:84532`, `asset`
  `0x036CbD53842c5426634e7929541eC2318f3dCF7e`, `payTo` the zero
  address, `maxTimeoutSeconds` 60 and `extra.placeholder` true). The
  server validates a `PAYMENT-SIGNATURE` header through a ladder of 8
  statuses and all 6 `accepted` fields. A v1 `X-PAYMENT` header gets a
  hint to use v2, and a duplicate `PAYMENT-SIGNATURE` header gives 400
  (S11).
- The server config (`docs/serve.example.json`): `--config FILE` goes
  through `src/jsonin.c`. `SERVE_CONFIG` (exit 2) refuses an unknown
  key, a missing or wrong `schema`, an empty `facilitator`, a price with
  a leading zero and an invalid CAIP-2 or hex value. With no `--config`,
  the defaults are the placeholder values of `docs/serve.example.json`
  (S11).
- The discovery and funding files: `server.json` (MCP registry schema
  `2025-12-11`, name `io.github.MavenRain/notary-lang`, `version` `s10`,
  the stdio metadata in `_meta`), `docs/openapi.yaml` (OpenAPI `3.1.0`
  as a JSON text, which is valid YAML 1.2; the 3 free and 3 paid routes
  with the 402 response, the headers and the schemas), `llms.txt` (each
  link names a file of the repository; a placeholder notice and an x402
  notice), `funding.json` (schema `v1.1.1`, a placeholder entity,
  `licenses` `spdx:MIT` and `spdx:Apache-2.0`, placeholder channels and
  plans) and `.well-known/ai-donate.json` (`version` 1, `placeholder`
  true, `policy.agents` `welcome`). The repository has no
  `.github/FUNDING.yml`: the account file `MavenRain/.github/FUNDING.yml`
  stays the one sponsor channel for humans (ruling Q-S11-3) (S11).
- The S11 tools (TinyCC): `build/servetool` (`test/servetool.c`) and
  `build/disctool` (`test/disctool.c`, with the 17 negative fixtures of
  `test/disc-bad/`). The `build` target makes 22 binaries: `langc` and
  21 TinyCC tools (S11).
- The S11 gate rows: `serve http: 3 free / 3 paid-402 / 20 limit
  checks`, `serve x402: 48 wire checks / 26 tool handler checks`, `serve
  loopback: 7 socket checks`, `discovery files: 5 valid / 17 bad
  refused` and `serve assets: 3 routes byte-identical`. The S11 source
  audit fixed its findings, each with a test: a guard for `now_ms() <
  0`, the refusal of an empty `facilitator`, the `DEF_NOTE` drift, the
  `funding.json` license array (with negative fixture 17), 7 fixes of
  `disctool` and 3 fixes of `servetool`. Each of the 37 mutants of the
  S11 kill suite fails a gate row (37/37 killed, 0 survived). The 23
  `check-clang` groups give 0 warnings, and `make check` and `fronttool`
  pass with 0 failures (S11).

## Remaining M0 work

None. Slices S1 to S11 are complete. The S11 files and `langc serve`
keep placeholder values (the zero `payTo` address, the placeholder
funding entity) until the USER gives the real values (ruling Q-S11-1).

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

## Open S10 items (non-USER decisions)

The USER ruled Q-S10-1 to Q-S10-4 (`docs/PLAN.md` section 8). The USER
also ruled that the S10 source audit is a hand audit. These decisions
are not USER rulings, and the USER can overrule each one.

- D-U2-1: `langc fmt --check` has the new diagnostic code `FMT_DIFF`.
- D-U2-2: `counts.parsed` is 0 after a lex refusal or a parse refusal.
- D-U3-1: `callers` uses a `LEFT JOIN` on the names. A caller with no
  name prints `"name":""`, as in `refs`. The query scans `refs`, there
  is no new index, and `user_version` stays 1.
- D-U3-2: a text signature of `find-by-signature` is closed over the
  domain and the kit. A signature that names a program definition is
  refused (`QUERY_SIG`), and the caller gives the 64-hex type hash.
- D-U3-3: an empty MCP request line gets no reply.
- D-U3-4: the MCP server has no session state. The tools answer before
  `initialize`.
- D-U3-5: a fault in a tool argument is a tool refusal (`isError:
  true`). The error `-32602` is for a bad `params` shape or an unknown
  tool name.
- D-U4-1: the `fmt fixed point` row does not count `examples/skill/` or
  `test/tokens/`. The `skill examples` and `tokens` rows check `fmt
  --check` for those 9 guest files.
- D-U4-2: the `.py` and `.rs` comparison files had one hand syntax
  check outside the gate (`python3 -m py_compile` and `rustc --emit
  metadata`). The repository has no Python or Rust harness.
- D-U4-3: the token column of `docs/TOKENS.md` is a piece count of the
  documented pre-tokenizer. It is a proxy for a `cl100k_base` count and
  a lower bound of it, and `docs/TOKENS.md` says so.
- D-U4-4: the guest examples `g1` to `g3` and the task `t1` use `U64`
  with `u64Add` and `u64Div`, and the guest `Log Sha256`, because guest
  mode refuses `Nat` and `state` with `REFUSE_KIT`.

## Open S11 items (non-USER decisions)

- D-U3-1: `docs/openapi.yaml` is a JSON text, which is valid YAML 1.2,
  so `build/disctool` reads it with `jsonin_parse`.
- D-U3-2: `server.json` has no `packages[]` because no registry holds a
  `langc` package. The stdio `langc mcp` metadata is in `_meta`
  (`io.modelcontextprotocol.registry/publisher-provided`), and `version`
  is `s10`, which is not a semantic version.
- D-U3-3: the free routes keep the content types of the first server
  build (`application/yaml`, `text/plain; charset=utf-8` and
  `application/json`). The S11 plan named `application/yaml;
  charset=utf-8`, `text/markdown; charset=utf-8` and `application/json;
  charset=utf-8`.
- D-U3-4: `funding.json` has an empty `entity.email` and the value
  `other` for `entity.type` and `entity.role`, because the entity is a
  placeholder. A validator that checks the email format can refuse the
  empty string.
- D-U4-1: `langc serve` replies 402 on each paid route in M0, also when
  the config has `"placeholder": false`. M0 has no facilitator call.
- D-U5-1: the S11 kill suite has no mutant of the `--port` parser in
  `src/main.c`, because an accepted port starts the blocking accept
  loop and a gate row would not return.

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
`src/fmt.h` and `src/fmt.c` hold the canonical printer, and
`src/check_json.h` and `src/check_json.c` hold the `notary-check-v1`
writer and the hint table. `src/jsonin.h` and `src/jsonin.c` hold the
JSON reader, and `src/mcp.h` and `src/mcp.c` hold the MCP server.
`test/fmttool.c` checks the printer, the hint table and the JSON string
writer. `test/mcptool.c` drives `langc mcp` over stdin and stdout.
`test/skilltool.c` checks `SKILL.md` against `examples/skill/` byte for
byte, and `test/toktool.c` counts the files of `test/tokens/` and
verifies the table of `docs/TOKENS.md`. `test/gate.sh` also checks the
fmt fixed point, fmt hash invariance, check json, query s10, mcp, skill
examples and tokens tables.
`src/serve.h` and `src/serve.c` hold the HTTP server, and `src/x402.h`
and `src/x402.c` hold the x402 v2 wire format. `gen/embed_assets.c`
writes `build/serve_assets.c` from `docs/openapi.yaml`, `llms.txt` and
`.well-known/ai-donate.json` (`gen/embed.c` does not change).
`test/servetool.c` drives `langc serve` over stdin and stdout and over
a `127.0.0.1` socket, and it calls the 3 paid tool handlers directly.
`test/disctool.c` validates the 5 discovery and funding files and
refuses the 17 files of `test/disc-bad/`. `test/gate.sh` also checks
the serve http, serve x402, serve loopback, discovery files and serve
assets tables.
`test/gate.sh` checks the example, parse, check, eval, ir, wasm, c99, ub,
ubsan, native, esm, riscv, differential and db tables, and the S4 refusal on
each target (`test/ir/s4-op.lang`). A program cannot use `Nat` arithmetic in guest
mode (`REFUSE_KIT`).

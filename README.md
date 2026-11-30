# notary-lang

notary-lang is a domain-specific language for an off-chain, append-only
public record of content hashes, with ZK, FHE and MPC. An LLM of at most
3 GB governs it, with genetic algorithms for amendments and ZK proofs of
its governance. The compiler refuses each program that can cause a runtime
error. A codebase is one SQLite database of typed, checked definitions.
Each definition has the hash of its syntax tree as its key. Text files are
an input format and an export view.

It comes from lang-template with the tcc-wasm host (TinyCC). Status: S0
seed. `docs/PLAN.md` holds the rulings, the slices and the open questions.

## When to use notary-lang (draft)

| Use it when | Use something else when |
|---|---|
| A program must not fail at run time | Quick scripts where a crash is acceptable (Python) |
| One source must give a circuit, an FHE op graph, an MPC circuit or a zkVM ELF | General systems code (Rust, C) |
| Agents change the code and must see only checked states | The code is not in the notary-lang database |
| The program appends to or verifies a public record of content hashes | On-chain contracts (no EVM target) |

## Files

- `design/DESIGN.md`: the request, verbatim. It is the only source of the
  core types and the core operations.
- `docs/PLAN.md`: the rulings, the reading, the slices, the open questions.
- `AGENTS.md`: how an agent uses the language (draft).
- `SPEC.md`: the specification. Fill each section.
- `formers/FORMERS.md`: the type formers. `formers/tcc-wasm.md` gives their
  status on the tcc-wasm host.
- `probe/CAPABILITY.md`: the host probe.
- `docs/STATUS.md` and `docs/VALIDATION.md`: the status and the gate results.
- `docs/host/README.md`: how to build and test the host kit, and how to
  replace the sample domain in `domain/`.

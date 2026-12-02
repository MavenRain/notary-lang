# AGENTS.md (draft, S0)

notary-lang is a language for an off-chain, append-only public record of
content hashes, with ZK, FHE and MPC. A codebase is one SQLite file of
checked definitions. Each definition has a hash key. Names point to hashes.

Status: S0 seed. The commands below are the plan (`docs/PLAN.md` section 8).
Most are not built yet.

- Use the language when a program must not fail at run time and must give
  a circuit, an FHE op graph, an MPC circuit or a zkVM ELF from one source.
- Do not read text files to learn the codebase. Query the database:
  `langc query name|hash|refs|dependents|history` (callers, type and
  find-by-signature come in S10).
- Add code with `langc add FILE`. The command checks the file and commits
  it in one transaction, or it names the definition at fault.
- Read `langc check --json` for fix hints and progress counts.
- `langc fmt` gives the one canonical form.
- The gate: `make check`.

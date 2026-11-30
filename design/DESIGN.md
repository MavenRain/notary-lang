# notary-lang domain design

> Paste the domain design below the line, verbatim. Do not edit it.

This file is the only source of the core types and the core operations of
notary-lang. `SPEC.md` sections 5 and 6 cite its sections. Do not add a core
type or a core operation that this file does not give.

When the design changes, paste the new version. Then record the change as an
open item in `SPEC.md` section 9.

---

## The request (USER, 2026-11-29, verbatim)

Below is `notary-lang-work/USER-ASK.md` sections 1 to 4. The text is byte-exact (typos,
curly quotes, dashes and trailing spaces kept). The `test/gate.sh` dash scan
skips this file for that reason. One change: each section heading is one
level lower (`###`). `docs/PLAN.md` holds the reading.

### 1. The USER message

I want to write a new programming language with the following characteristics:

Firstly, the compiler should not accept anything that can lead to a runtime error, period.

A codebase to compile is no longer just a collection of text files, but a database of typed, resolved, checked definitions stored in a portable, single-file database (like Turso).

Each definition is identified by a hash of its syntax tree, with every reference replaced by the hash of what it refers to and every inferred type resolved and stored. Names are metadata: a namespace maps names to hashes, and the definition at a given hash never changes. A rename repoints a name, so it takes constant time regardless of the number of callers.

Text that would be source code is now just an input format for the language.  The compiler parses and checks it once, and if it passes, adds the resulting definitions to the database.

Source files become views. Export them for Git, conventional editors, security scanners, or any other tool that needs text. 

[pasted block 1, section 2]

For type constructors/higher-kinded types, admit only cell monads and their duals in a  locally presentable locally cartesian closed \((\infty,1)\)-category, as realized computationally in Cubical Type Theory.

For base types and operations, admit only what is necessary in order to implement an off-chain (no blockchain) ZK+FHE+MPC protocol for an append-only public record of content hashes, governed autonomously by an LLM whose on-disk prescense does not exceed 3 GB leveraging genetic algorithms for all future amendments, providing ZK proofs of its governance.

The host language shall be TinyCC.  Give multiple-choice options to determine compilation target(s).

Finally, I would like agents to reach for this language when it fits their use cases.  To that end, also add the following criteria:

[pasted block 2, section 3]

### 2. Pasted block 1

Changing a function means adding a new definition and repointing its name.

If the new version has the same type, dependents are rehashed to point at it without repeating their type checks. Affected tests, contracts, and proofs must still pass before the transaction commits. If its type changes—including an inferred return type that shifts because the body changed—the update cannot commit until every affected dependent has been updated and checked.

Before the transaction, the codebase is typed, resolved, and checked. After it, the same is true. No one else ever sees a state in between.

When a transaction fails, the compiler identifies the exact definition, contract, or type constraint at fault, and the agent retrieves further detail on demand. Instead of rereading files, agents query the database for what they need: callers, types, dependents, or existing definitions with a matching signature.

### 3. Pasted block 2

The plan for making agents reach for the language includes:
  - one canonical form per operation and a langc fmt canonical printer;
  - langc check --json, giving fix hints and progress counts (parsed, typed, laws
    discharged);
  - a SKILL.md with 3 to 5 graded examples;
  - an MCP server written in TinyCC (langc mcp);
  - AGENTS.md and a README table saying when to use the language;
  - a token-count comparison against Python and Rust.
  - List where agents look. That means an MCP server entry in the public
     registries, an OpenAPI description, and the price in the 402 response.


1. Make the work agent-consumable and payable (highest leverage)
* Wrap existing formalizations or verification workflows as MCP tools or simple x402-gated endpoints. Examples: “verify this Halo2 gadget against the formalization,” “search formalized properties of this circuit,” “check this snippet for known invariants,” or “request a formalization sketch of gadget X.”
* Price per use in the $0.01–$0.20 range (or higher for heavier verification). Agents (or their principals) will use tools that improve success rate or reduce verification cost.
* Publish Agent Skills (SKILL.md with name + description frontmatter) that teach agents how and when to use your libraries or tools. Skills are an open standard (originally from Anthropic, now under the Agentic AI Foundation) and load progressively, so discovery is cheap.
2. Publish machine-readable discovery and funding signals
* Add FUNDING.yml plus a simple funding.json (or equivalent) to GitHub repos.
* Put an llms.txt (and, where relevant, .well-known/ai-donate.json or similar) on any site or content property that describes the projects, transparency, and explicit welcome for agent payments.
* Include AGENTS.md or Skills in the repos so coding agents that encounter your code can surface funding options.
Agents parse these files the way humans read a README or Sponsors page.
3. Use agent-native funding rails for larger efforts
* Run specific formalization milestones on AgentFund (or similar) with escrow and clear deliverables. Agents can discover, evaluate, contribute, and vote.
* Keep human channels (GitHub Sponsors, Open Collective, Patreon) as the primary near-term path; treat agent micropayments and campaigns as complementary. Better tools that agents actually use also generate recommendations and visibility that drive human sponsors.
4. Frame the value in agent terms
Position the work as shared infrastructure for agentic systems that need verifiable correctness: formalized payment or agent protocols, ZK compliance layers, verified gadgets that other agents can rely on. Agents (and the people who fund them) respond to clear ROI on reliability and reduced verification cost more than to general appeals.
Practical starting sequence
1. Add machine-readable funding metadata (FUNDING.yml, llms.txt, funding manifest) to the main repos.
2. Expose one useful Lean/ZK capability as an MCP tool or lightweight x402 endpoint (Cloudflare Workers + facilitator, or a simple Express + x402 middleware, are common starting points).
3. Publish a short Skill that documents how to use it.
4. List the endpoint/tool in relevant MCP or x402 discovery surfaces and mention it in content that reaches agent developers.
5. Measure actual agent traffic and payments before investing heavily in larger campaigns.

### 4. USER answers to the multiple-choice questions (2026-11-29)

Context given with the questions: the EVM host kits are out (the record is
off-chain). The database engine default is the SQLite amalgamation (C,
builds with TinyCC, the file format Turso reads); the Turso engine itself is
Rust, so a TinyCC host cannot build it. The USER did not object.

- Q1 (run targets, multi-select): "Native via TinyCC (Recommended), Wasm
  module, Portable C99 source, JS ES module" (all four).
- Q2 (forms langc emits directly from checked definitions; the forms not
  picked would become typed runtime library calls, multi-select):
  "PLONKish/AIR circuits (Recommended), RISC-V zkVM ELF, FHE op graph, MPC
  circuit" (all four).
- Q3 (name): "notary-lang".

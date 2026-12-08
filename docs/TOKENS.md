# Token Efficiency Comparison (`test/tokens/`)

## Purpose

This document compares source compactness across four representative notary-lang domain tasks (`test/tokens/t1-arith`, `t2-log`, `t3-zk`, `t4-gate`) against hand-written Python and Rust baselines that enforce the same runtime safety guards (overflow checks, zero-divisor checks, tree and length bounds checks, BN254 field range checks, and ciphertext key/bit checks).

## Method

Counts are produced offline and deterministically by `build/toktool` (`test/toktool.c`) over pure ASCII inputs (`0x01`..`0x7F`, no NUL bytes).

Each byte belongs to one of four disjoint classes (`NL` is a subset of `S`):

- `L`: ASCII letters `[A-Za-z]`
- `N`: ASCII digits `[0-9]`
- `S`: ASCII whitespace (`0x20`, `\t`, `\n`, `\v`, `\f`, `\r`), with `NL` = `\n` or `\r`
- `P`: every other ASCII byte

At each input position, `toktool` consumes one piece using the first matching rule in this order:

1. `'` followed by `s`, `t`, `m`, `d`, `re`, `ve`, or `ll` (ASCII case ignored).
2. An optional single byte that is not `NL`, not `L`, and not `N`, followed by one or more `L` (a letter at the position starts the run directly).
3. One to three `N`.
4. An optional single space (`0x20`), followed by one or more `P`, followed by zero or more `NL`.
5. The `S` run from the position, cut after its last `NL` (only when the run contains an `NL`).
6. The `S` run of length `k`: all of it at end of file, or `k - 1` bytes when `k >= 2` and a non-`S` byte follows.
7. The remaining single `S` byte before a non-`S` byte.

Every ASCII byte falls into `L`, `N`, `S`, or `P`, so at least one rule matches at every position and every piece has length at least 1.

Important note on `Pieces`: the `Pieces` column is a piece count of the 7-rule pre-tokenizer above, not a BPE token count. Because BPE merges within a piece and can split an infrequent piece into multiple subword tokens, the piece count is a deterministic proxy for and a lower bound of a `cl100k_base` BPE count. No equality with `tiktoken` is claimed.

The `Bytes` column is the exact file size in bytes. The `Lines` column counts non-blank lines (lines containing at least one byte not in `S`).

## Limits

- The `.py` and `.rs` files are hand-written baselines, not generated from a shared specification.
- The `make check` gate type-checks and format-checks the four `.lang` files and verifies the table below against `test/tokens/`, but does not compile or execute the `.py` or `.rs` files.
- The comparison covers four tasks only. On standalone checked integer arithmetic (`t1-arith`), Rust's `checked_add` and `checked_div` take fewer pieces than explicit `AddFits` and `NonZero` proof binders; notary-lang's savings come from built-in total domain primitives for RFC 9162 logs (`t2-log`), BN254 ZK relations (`t3-zk`), and TFHE gates (`t4-gate`).
- Because Rust's standard library does not include SHA-256 or BN254 field arithmetic, `t2-log.rs` and `t3-zk.rs` accept hash and field callbacks rather than re-implementing cryptographic primitives inline.

## Command

Reproduce the table or verify zero drift against this document:

```sh
make build/toktool && build/toktool test/tokens
build/toktool --verify docs/TOKENS.md test/tokens
```

## Table

Caption: Deterministic pre-tokenizer piece counts (`Pieces`, not BPE tokens), file sizes (`Bytes`), and non-blank line counts (`Lines`) for the 4 tasks across `notary`, `python`, and `rust`.

| Task | Language | Pieces | Bytes | Lines |
|---|---|---:|---:|---:|
| t1-arith | notary | 73 | 196 | 2 |
| t1-arith | python | 109 | 329 | 11 |
| t1-arith | rust | 56 | 156 | 4 |
| t2-log | notary | 75 | 266 | 2 |
| t2-log | python | 275 | 947 | 33 |
| t2-log | rust | 506 | 1491 | 46 |
| t3-zk | notary | 113 | 324 | 8 |
| t3-zk | python | 228 | 741 | 19 |
| t3-zk | rust | 327 | 803 | 32 |
| t4-gate | notary | 49 | 165 | 2 |
| t4-gate | python | 298 | 1008 | 28 |
| t4-gate | rust | 324 | 1036 | 41 |
| total | notary | 310 | 951 | 14 |
| total | python | 910 | 3025 | 91 |
| total | rust | 1213 | 3486 | 123 |

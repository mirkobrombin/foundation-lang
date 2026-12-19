# Verification threat model

This page describes what a Language 2 `@proved` or `@total` build guarantees and what it
trusts. Details and known holes are in [threat-model-details.md](threat-model-details.md).

## What a proved build guarantees

Assuming the trusted base below is correct, an obligation discharged by `foundationc`
holds for every input and every execution path covered by the function's specification:
preconditions checked at call sites, postconditions at returns, loop invariants and
measures, specification reads, and the checked operations whose obligations were
discharged. When the LLVM or C11 backend elides a check because its obligation was
discharged, that check could not have failed under the same assumption.

An unannotated Language 2 function, an `assume` statement, an `unsafe` block, or an
`extern c` call has no such guarantee beyond the stated assumption. Language 1 code has
its existing type, ownership, and runtime guarantees and no proof claim.

## Trusted base

- **Front end and obligation generator**: parser, semantic analysis, FIR lowering,
  specification evaluation, formula encoding, and obligation generation. Soundness of the
  generated formulas is assumed.
- **Proof kernel**: the checker in `verify_core.fn` and its bounded rational arithmetic.
  It rechecks every tactic proof term and fails closed on overflow or unsupported input.
- **Code generators**: LLVM, C11, and JavaScript backends and the runtime. A discharged
  obligation only justifies check elision when the backend respects the operation
  semantics.
- **Build seed and toolchain**: the bootstrap seed SDK, LLVM/Clang/LLD, C/C++ compilers,
  and the build system, as described in the compiler reference.
- **Explicit assumptions**: every `assume` before `unsafe` or `extern c` is a trusted
  fact; `unsafe` block internals in verified functions are not verified symbolically and
  are trusted after the assumption.
- **Type ranges**: the machine bounds added for symbols are part of the language model,
  not user assertions.

## What is not claimed

- The kernel implementation is not formally verified and has no machine-checked
  soundness proof. It is small, deterministic, and tested with negative cases.
- 64-bit signed and 64-bit unsigned arithmetic overflow checks, shift checks, and the
  JavaScript backend's runtime checks are retained.
- Floating point, pointer separation logic, quantified formulas, recursive `spec fn`,
  struct literals, member access, method calls, string or sequence equality, general
  `match`, struct destructuring, `for`, `select`, `break`, `continue`, and result-else
  bindings are outside kernel 1 in verified functions and fail closed with `FDN2612`.
- The report is an unsigned JSON artifact. It records what the compiler produced but
  does not provide a cryptographic proof of origin by itself.
- No guarantee is made for code compiled without proofs or for programs that violate an
  explicit `assume`.

## Reporting a soundness issue

If a proof is accepted for a false claim, reduce it to a small Language 2 fixture and
open an issue with the source, the `foundationc` version, and the verdict report. Keep the
fixture in a regression test before fixing the kernel.

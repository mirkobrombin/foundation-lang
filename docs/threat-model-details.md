# Verification threat model details

## Proof kernel

Kernel 1 checks a tree of proof nodes:

- hypothesis references, conjunction introduction and elimination, disjunction
  introduction and elimination, true introduction, and contradiction;
- linear Farkas certificates. The kernel normalizes each atomic hypothesis `left <= right`
  to `right - left >= 0`, adds the negated goal `left - right - 1 >= 0` (integer
  negation), applies non-negative rational weights recomputed from the certificate, and
  accepts only when every symbolic atom cancels and the remaining constant is negative.

Rational arithmetic uses signed 64-bit values with a conservative magnitude bound and
gcd reduction. Any overflow marks the attempt failed; the tactic never supplies an
unchecked shortcut. Formula and certificate nodes are immutable arena entries.

## Obligation generator

The generator runs on the AST after semantic analysis. It uses semantic expression types,
local bindings, call targets, and field information to construct symbolic values:

- integer and boolean symbols receive their declared type ranges; unsigned symbols
  receive `>= 0` and, below 64 bits, `<= max`;
- slice and array values carry a base symbol and a length symbol; length is non-negative
  and fixed arrays are equated with their length;
- indexed reads are interned as opaque atoms keyed by base symbol and the normalized
  linear form of the index;
- opaque calls return fresh symbols with their return type ranges;
- verified calls prove the callee `requires` and may assume `ensures` only when the
  callee is `@proved` or `@total`.

The generator supports a subset of statements and expressions. Anything else reports
`FDN2612` in a verified function and is never silently treated as proved.

## Machine model

The proof model assumes Foundation's documented semantics: mathematical integers for
specifications, panic on failed checked operations, no wrapping arithmetic, and deterministic
value drop. It assumes a correct host compiler, LLVM/LLD, and runtime when emitting and
executing code.

## Known holes

- **Unsafe internals**: `unsafe` blocks inside verified functions are skipped after their
  `assume` condition is recorded. The block may perform arbitrary memory actions.
- **Extern calls**: foreign functions are modeled as returning a fresh symbolic value;
  their real behavior is trusted through the adjacent `assume`.
- **64-bit arithmetic**: range obligations are not generated for 64-bit signed or 64-bit
  unsigned arithmetic; runtime checks stay in place. Non-zero divisor obligations are still
  generated for division and remainder.
- **Non-linear arithmetic**: non-constant multiplication and non-constant division or
  remainder do not emit range obligations and keep their runtime checks in kernel 1.
- **Unannotated functions**: bodies of functions without `@proved` or `@total` are not
  symbolically executed; only well-formedness and open `ensures` warnings are reported.
- **JavaScript backend**: proof-based elision is limited to LLVM and C11.
- **Bounded linear forms**: a linear form holds at most 16 distinct atoms; exceeding the
  bound sets a fault and fails closed.
- **Proof search completeness**: an obligation inside the supported logic can still remain
  open when the tactic does not find a certificate. That is reported as `FDN2605`, never
  as success.
- **State machine invariants**: kernel 1 parses and validates state machine invariant
  clauses and transition `requires` clauses, but full transition invariant obligation
  emission is reserved for a later kernel extension. Language 1 rejects the clause with
  `FDN2601`.
- **Report integrity**: the JSON verdict report has no signature; archive or sign it
  outside the compiler when provenance is required.

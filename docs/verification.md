# Verification and checked specifications

Foundation Language 2 adds optional checked specifications and proof obligations to
`foundationc`. Language 1 source, packages, libraries, and plugins keep their current
grammar, semantics, diagnostics, and ABI. Language 2 is selected by an explicit manifest
change:

```text
format foundation.package/v1
name example.pack
version 1.0.0
language 2
source src
```

## Guarantee levels

A Language 2 function has one of three proof states:

- **Unannotated**: its specifications are checked for well-formedness, and its `ensures`
  clauses are reported as open warnings (`FDN2606`) because its body is not symbolically
  executed. Its `ensures` clauses are not assumed by callers.
- **`@proved`**: every generated obligation in the function is discharged or the build
  fails with `FDN2605`. Its `ensures` clauses are assumed by verified callers.
- **`@total`**: implies `@proved` and also requires loop and recursive termination
  measures through `decreases`.

An unannotated function makes no proof claim beyond Language 1.

## Specification expressions

A specification expression is a pure expression over:

- literals, parameters, `result` in `ensures`, and `old(expression)` in `ensures`;
- `bool`, integer, and slice, array, or string values through length and reads;
- arithmetic, comparison, and logical operators, and constant `if`/`else` conditionals;
- `len(value)` and indexed reads `values[index]`;
- calls to `spec fn` declarations.

Integer expressions in specifications denote mathematical integers. The machine range of a
type is available to the proof kernel. Specification reads `values[index]` are total
mathematical reads; they never execute at run time. Kernel 1 evaluates constant division
and remainder exactly and rejects non-constant division or remainder and division by zero
with `FDN2612`. Non-constant multiplication and bitwise or shift expressions are opaque
atoms without range assumptions; equality covers integer and boolean values.

`spec fn` declares a reusable pure specification. In kernel 1 it has a single expression
body and cannot recurse. It is visible to other packages that import its package and is
recorded in Package Interface IR (PII minor 7).

The current kernel 1 evaluator rejects floating point, struct literals, member accesses,
method calls, string or sequence equality, and general `match` expressions inside
specifications with `FDN2612`.

## Function clauses

`requires` and `ensures` clauses appear between a function or method signature and its
body:

```foundation
@proved
fn clamp(value i32, low i32, high i32) i32
    requires low <= high
    ensures result >= low && result <= high
{
    if value < low {
        return low
    }
    if value > high {
        return high
    }
    value
}
```

`requires` is a precondition proved at each call to a verified function. A call to a
`@proved` or `@total` function with `requires` must occur in verified code; an unverified
caller is rejected with `FDN2605`. `ensures` is a postcondition checked at every return,
with `result` bound to the returned value and `old(expression)` evaluated in the entry
environment.

## Loops and total functions

A `while` loop accepts `invariant` clauses and a `decreases` measure:

```foundation
@total
fn find(values [i32], key i32) usize
    ensures result >= len(values) || values[result] == key
{
    var index usize = 0
    while index < len(values)
        invariant index <= len(values)
        decreases len(values) - index
    {
        if values[index] == key {
            return index
        }
        index += 1
    }
    len(values)
}
```

At entry the invariants are proved. For preservation the kernel introduces fresh symbols
for mutable locals, assumes the invariants and the loop condition, executes the body once,
and re-proves the invariants. A `@total` loop additionally proves the measure non-negative
and strictly decreasing. `@total` recursive functions declare a function-level `decreases`
expression; the current implementation reports `FDN2609` when a recursive call in a total
function lacks a measure.

State machine `invariant` clauses and transition `requires` clauses are parsed and
well-formedness checked in Language 2. Kernel 1 does not yet emit construction and
transition invariant obligations; that extension is tracked as a kernel 2 item and the
clause is rejected in Language 1 with `FDN2601`.

## Intermediate facts and trusted boundaries

`prove expression` creates a proof obligation and, when discharged, adds the formula to
the path conditions. It emits no runtime code.

In a verified function, `assume expression` is accepted only directly before an `unsafe`
block or a statement that calls an `extern c` function, and that boundary needs an
adjacent `// SAFETY:` comment. The expression is recorded in the verdict report and added
to the path conditions. `unsafe` blocks in verified functions are trusted as stated; their
internals are not symbolically executed. An `unsafe` block or `extern c` call without a
preceding `assume` fails with `FDN2607`.

## Proof obligations

For `@proved` and `@total` functions the compiler generates obligations for:

- callee `requires` at call sites;
- `ensures` at every return path;
- slice and array index bounds;
- arithmetic ranges for signed types up to 32 bits and unsigned types narrower than 64
  bits, plus non-zero divisors for division and remainder;
- loop invariants at entry and preservation, and termination measures;
- `prove` statements and `assume` trust boundaries.

For 64-bit signed and unsigned arithmetic the kernel retains the runtime overflow checks
instead of claiming a range proof. Non-constant multiplication and non-constant
division or remainder retain their overflow checks in kernel 1; non-zero divisor
obligations are still generated. Shifts keep their runtime checks.

## Proof kernel and tactics

`compiler/selfhost/src/verify_core.fn` contains the small trusted kernel. It checks proof
terms for propositional connectives, conjunction and disjunction elimination, equality
encoded as integer inequalities, and linear integer arithmetic. Linear goals are proved by
Farkas certificates over rational coefficients; the kernel recomputes the weighted sum of
the referenced atomic hypotheses and the negated goal and accepts only a zero-variable
combination with negative constant. Rational arithmetic is bounded and fails closed on
overflow.

`verify_eval.fn` and `verify_run.fn` contain the untrusted obligation generator and proof
search tactics (`verify_core.fn`'s `vProve`). Every generated proof term is rechecked by
`vCheckProof` before an obligation is recorded as discharged. Kernel rejections fail with
`FDN2612`; they are never downgraded to warnings.

## Verdict report

`foundationc check` and `foundationc build` accept `--report <path>` and write a
deterministic JSON document with schema `foundation.verdict/v1`. The report records:

- toolchain version, language level, target, and `verified` flag;
- each function recorded for verification, with discharged and open counts;
- open obligations with code, kind, message, line, and column;
- assumptions with function, kind, safety status, and location;
- unsafe blocks with safety-comment status and whether they were in verified code;
- `prove` count and runtime checks elided or retained;
- kernel failure count.

The report is deterministic for identical inputs. A failure to write it is reported as
`FDN8015`.

## Check elision

When an index bounds obligation or a supported arithmetic range obligation is discharged,
the compiler marks the source expression and the corresponding FIR expression as proved.
The LLVM, C11 and Forge backends then emit the unchecked operation. Unproved or unsupported
operations keep their runtime checks. The JavaScript backend keeps its runtime checks in
kernel 1.

## Workflow with coding agents

See `skills/foundation/references/verification.md` for the workflow: write specifications, run
`foundationc check`, close open obligations, and never weaken a contract or add `assume`
to make a build pass. If an obligation cannot be proved, report the open goal.

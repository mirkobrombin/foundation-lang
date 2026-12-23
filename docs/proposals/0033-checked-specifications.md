# 0033: Checked specifications and proof obligations

Status: proposed

## User problem

Foundation checks types, ownership, closed workflows, and the C boundary, but it cannot state or
check what a function computes:

- `values[index]` panics on a bad index even when the call site has already checked `index`. The
  compiler has no way to use that fact, and the runtime check stays.
- Checked arithmetic panics on overflow even when the operands are bounded by a caller's guard or
  by a loop invariant. The same holds for division, remainder, and shift counts.
- A `state_machine` checks transitions, but it cannot declare an invariant that every value must
  satisfy. Each transition repeats its own runtime checks.
- There is no way to write a precondition or a postcondition on a function, so callers and reviews
  rely on prose and tests for the meaning of an API. A property that holds for every input cannot
  be distinguished from one that happened to pass a test case.
- `unsafe` blocks require a `// SAFETY:` comment, and `extern c` declarations cross a trust
  boundary, but their assumptions are not collected into anything a build can report or a reviewer
  can audit. A release artifact cannot say which assumptions its correctness depends on.
- Coding agents write an increasing share of Foundation code. They need machine-checkable
  statements, a clear loop for closing proof obligations, and an explicit rule that makes weakening
  a specification to pass the build visible.

The user need is a build that can prove what the code does for the properties the author states,
report every assumption it could not prove, and keep every guarantee it already makes for
Language 1 unchanged.

## Design

The feature is opt-in through a new language level, `language 2`. Language 1 source, packages,
libraries, and plugins keep their current grammar, semantics, diagnostics, and ABI.

### Guarantee levels

A Language 2 function has one of three proof states:

- **Unannotated**: its specifications are checked for well-formedness and its `ensures`
  clauses are reported as open warnings (`FDN2606`). Its body is not symbolically executed
  and its `ensures` clauses are not assumed by callers.
- **`@proved`**: every proof obligation in the function and at its call sites is discharged. A
  `@proved` function's `ensures` clauses may be assumed by verified callers.
- **`@total`**: implies `@proved` and additionally proves termination for every loop and recursive
  call through explicit measures.

A statement proved by the kernel is a mathematical guarantee relative to the trusted base listed
in `docs/threat-model.md`: the specification, the proof kernel, the front end, the code generator,
the runtime, the machine model, and any explicit `assume`. An unannotated function makes no
guarantee beyond Language 1.

### Language 2 manifest

```text
format foundation.package/v1
name example.pack
version 1.0.0
language 2
source src
```

`language 2` is an explicit manifest change, like every future language level. A manifest with
`language 1` never enables the clauses, attributes, keywords, or diagnostics below.

### Specification expressions

A specification expression is a pure expression over:

- literals, parameters, `result` (in `ensures` only), `old(expression)` (in `ensures` only), and
  package constants;
- `bool`, integer, and slice, array, or string values through their length and reads;
- arithmetic, comparison, and logical operators, and constant `if`/`else` conditionals;
- `len(value)` and indexed reads `values[index]` on slices and fixed arrays;
- calls to `spec fn` declarations.

Integer specification arithmetic uses mathematical integers over the bounded kernel representation.
The machine range of a type is available as a fact (for example, an `i32` value is at least
`-2147483648` and at most `2147483647`), and mixed-width integer comparisons compare their
mathematical values. Specification reads `values[index]` are total mathematical reads recorded as
opaque read atoms; they never execute at run time. Kernel 1 evaluates constant division and
remainder exactly and rejects non-constant division or remainder and division by zero with
`FDN2612`. Non-constant multiplication and bitwise or shift expressions are opaque atoms without
range assumptions in kernel 1; equality covers integer and boolean values. General `match`,
member access, struct literals, and floating-point reasoning are outside kernel 1 and report
`FDN2612`.

A specification expression may not call an ordinary function, allocate, mutate, use `unsafe`, call
`extern c`, or read task or thread-local state.

A reusable specification is a package-scope `spec fn`:

```foundation
spec fn inBounds(index usize, values [i32]) bool {
    index < len(values)
}

spec fn within(value i32, low i32, high i32) bool {
    value >= low && value <= high
}
```

A `spec fn` is total, has a single expression body, and cannot recurse in Language 2 kernel 1.
It is visible to other packages that import its package and is recorded in Package Interface IR.
Specification functions are compiled only for specification use; they are not exported in the C
ABI.

### Function clauses

`requires` and `ensures` clauses appear between a function or method signature and its body:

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

- `requires` states a precondition. Every call must establish it. A call to a `@proved` or
  `@total` function with `requires` must occur in verified code; kernel 1 rejects an unverified
  caller with `FDN2605` instead of emitting a runtime check.
- `ensures` states a postcondition on every return path. `result` names the returned value.
  `old(expression)` names the value of a scalar expression on entry; kernel 1 rejects member
  access (`FDN2612`). An `ensures` clause on an `@proved` or `@total` function may be assumed by
  verified callers.
- Multiple clauses are allowed; each is a separate obligation.

An example with checked operations makes the benefit visible:

```foundation
@proved
fn get(values [i32], index usize) i32
    requires inBounds(index, values)
    ensures result == values[index]
{
    values[index]
}
```

The index obligation of `values[index]` is discharged by `requires`, so the LLVM and C11 backends
may omit the runtime bounds check. Without `@proved`, the same body keeps the runtime check and its
unproved postcondition is a warning.

### Loops

A `while` loop accepts repeated `invariant` clauses and, for `@total`, a `decreases` clause:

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

An invariant must hold on entry to the loop and after every iteration when the condition was true.
A `decreases` measure must be a `usize` expression that stays non-negative and strictly decreases
on every iteration that does not exit the loop. `break`, `continue`, and returns inside the body
are covered by the same rules.

`for` loops are checked by lowering to their equivalent `while` form and need no source
annotations. A `decreases` clause on a recursive function declares an argument expression that
strictly decreases at every recursive call.

### State machine invariants

A `state_machine` may declare an `invariant` clause over `self`:

```foundation
state_machine Order
    invariant match self {
        Draft: true
        Submitted(count): count > 0
        Paid(receipt): receipt > 0
        Cancelled(reason): true
    }
{
    state Draft
    state Submitted(count i32)
    state Paid(receipt i32)
    state Cancelled(reason String)

    on Submit(count i32) from Draft to Submitted(count)
    on Pay(receipt i32) from Submitted to Paid(receipt)
    on Cancel($reason String) from Draft, Submitted to Cancelled(reason)
}
```

The invariant must be established at every construction of the machine value and at every
transition. A transition may assume the invariant on its source state. In unverified code the
compiler emits a runtime check at construction and on every transition that panics when the
invariant is false. In `@proved` or `@total` code both checks are obligations and are removed once
discharged. `foundationc emit-fsm` renders the machine as before; the invariant does not change
the state graph. Kernel 1 parses the clause and transition `requires` clauses and rejects them in
Language 1; obligation emission for construction and transition invariants is deferred to kernel
2.

### Assuming a trusted boundary

A verified function may contain an `unsafe` block or an `extern c` call only when an `assume`
statement immediately precedes it:

```foundation
@proved
fn readValue(pointer *const i32, values [i32]) i32
    requires len(values) > 0
    ensures result == values[0]
{
    var first i32 = values[0]
    assume pointerAddress(pointer) == addressOf(first)
    unsafe {
        *pointer
    }
}
```

`assume <expression>` states a fact the kernel accepts without proof. It is allowed only in an
`@proved` or `@total` function, only directly before an `unsafe` block or an `extern c` call, and
requires an adjacent `// SAFETY:` comment. The expression, location, and comment are recorded in
the verdict report. `unsafe` blocks outside verified functions keep today's `// SAFETY:` rule and
are recorded as unchecked in the report.

### Intermediate facts

A verified function may contain a `prove <expression>` statement. It creates a proof obligation
that adds the fact to the following obligations of the function when discharged. It emits no
runtime code. `prove` is the way to state an intermediate equality, range, or state fact that the
automatic tactics do not find on their own.

### Proof obligations

In `@proved` and `@total` functions the compiler generates obligations for:

- every callee `requires` at a call site;
- every `ensures` at every return path, with `result` and `old(...)` bound;
- every slice and array index, checking `0 <= index < len(value)`;
- checked integer arithmetic for add, subtract, multiply, unary minus, divide, and remainder on
  signed types up to 32 bits and unsigned types narrower than 64 bits: overflow/underflow range
  obligations, non-zero divisor obligations for every integer width, and range checks for constant
  division and remainder. Non-constant multiplication and division/remainder retain runtime checks
  in kernel 1; 64-bit range checks and shift checks also stay retained;
- every loop invariant at entry and on preservation, and every `decreases` measure for
  non-negativity and strict decrease; a missing measure in a `@total` loop is `FDN2609`;
- every loop and recursive `decreases` measure for `@total` functions; a missing measure is
  `FDN2609`; state machine invariants at construction and transition destinations are parsed and
  validated in kernel 1, while their obligation emission is deferred to kernel 2;
- recursive calls in `@total` functions require a `decreases` clause (`FDN2609`) and emit
  non-negativity and strict decrease obligations;
- every `prove` statement, and every specification well-formedness condition.

An obligation is discharged when the kernel accepts a proof term for it. When any remains open in
an `@proved` or `@total` function, the build fails with `FDN2605` and prints the obligation kind,
location, the facts available at that point, and the expression to prove. An unannotated Language 2
function reports its open obligations as warnings (`FDN2606`).

### Proof kernel and automation

The compiler contains a small trusted kernel that checks proof terms for Language 2 kernel 1:

- propositional connectives, conjunction and disjunction elimination, contradiction, and
  equality encoded as integer inequalities;
- linear arithmetic over mathematical integers, with facts about each machine type's range where
  linear bounds suffice, checked by Farkas certificates over bounded rational coefficients;
- booleans and constant conditionals;
- slices and fixed arrays through `len` and symbolic indexed reads;
- `old(...)` and `result` in two-state postcondition formulas;
- loop counter relations through `invariant`, `decreases`, and fresh loop-entry symbols; the
  kernel does not provide general induction, congruence closure, or enum/struct/state machine case
  split in kernel 1.

Kernel 1 is quantifier-free and uses bounded signed 64-bit rational arithmetic that fails closed on
overflow. Its specification evaluator supports literals, parameters, `result`, `old(...)`, `len`,
indexed reads, add, subtract, multiply, constant division and remainder, comparison, logical
operators, constant conditionals, and single-expression `spec fn` calls. Floating-point value
reasoning, struct literals, member access, method calls, general `match`, string or sequence
equality, non-constant division or remainder, heap and pointer separation logic, recursive
`spec fn`, and nested or unbounded quantifiers are outside kernel 1 and produce `FDN2612` instead
of an unproven claim. In verified function bodies kernel 1
symbolically executes variable bindings, assignments, returns, `if`, `while`, `prove`, `assume`,
`unsafe`, expression and discard statements; `for`, `select`, `break`, `continue`, result-else
bindings, and struct destructuring fail closed with `FDN2612`. The trusted base, its assumptions,
and its known holes are recorded in `docs/threat-model.md`.

Automatic tactics (range analysis, simplification, linear arithmetic, and proof search) are not
trusted. They may only construct proof terms, and the kernel rechecks every term. No external
solver is trusted. A future integration may use an external prover only if it produces a
certificate the kernel checks, or states an explicit `assume`.

The verification cache, if added later, keys entries by the canonical function, contract, and
dependency digests. A stale or failed cache entry is never used as a proof; the kernel rechecks a
certificate before accepting it.

### Runtime behavior

- In Language 2, an `@proved` or `@total` function may omit runtime checks for index bounds and for
  arithmetic ranges on supported types (signed integers up to 32 bits and unsigned integers narrower
  than 64 bits) whose obligation was discharged. Under kernel soundness the omitted check could
  never have failed, so observable behavior is unchanged. Signed and unsigned 64-bit overflow
  checks, shift checks, and JavaScript backend checks are retained in kernel 1 and counted as
  retained in the report.
- A call to a `@proved` or `@total` function with `requires` must occur in verified code. An
  unverified Language 2 caller is rejected at compile time with `FDN2605`, so no runtime
  precondition check is emitted and no new runtime symbol is required.
- In kernel 1 state machine `invariant` and transition `requires` clauses are parsed and
  well-formedness checked; construction and transition obligation emission and runtime checks are
  deferred to kernel 2 as described above.
- Language 1 emits exactly the same code as before. No new runtime symbol is required by
  Language 1 programs.

### Verdict report

`foundationc check` and `foundationc build` accept `--report <path>` and write a deterministic JSON
document with schema `foundation.verdict/v1`. The report is an output file, not part of the binary,
the C ABI, or Package Interface IR. It records:

- toolchain version, language level, target, `verified` flag, kernel failure count, `prove`
  statement count, and runtime checks elided or retained;
- each recorded Language 2 function, with proved/total flags and discharged and open counts;
- open obligations with code, kind, message, line, and column;
- assumptions with function, kind, safety status, and location;
- each unsafe block with safety-comment status and whether it was inside verified code;
- a top-level `verified` boolean that is true only for Language 2 when every recorded function has
  zero open obligations and the kernel failure count is zero, and no verification error occurred.
  Compiler binary hashes, seed identity, package digests, and build flags are recorded in the release
  provenance manifest rather than in the verdict report.

The schema allows additive keys within major version 1. The report is stable for byte-identical
inputs and does not depend on absolute paths, wall-clock time, or environment ordering.

### SAFETY justification rule

A new opt-in FCS rule `FCS5002` checks every `// SAFETY:` comment on an `unsafe` block or raw
boundary. The comment must start with a category and a justification:

```text
// SAFETY: bounds: the guard above proves index < len(values).
// SAFETY: lifetime: the loan lasts for this call and cannot be stored.
```

The categories are `bounds`, `alignment`, `lifetime`, `exclusivity`, `initialization`, `abi`,
`platform`, and `invariant`. `FCS5002` is Off by default in every profile and is enabled per
project with `fcs_rule FCS5002 warning` or `fcs_rule FCS5002 error`. The finding points at the
comment and lists the accepted categories and the required colon. `FCS5001` keeps its current rule
for the public raw boundary. No existing Language 1 project changes behavior unless it enables the
rule.

### Supporting verification artifacts

The following deliverables support the same goal and do not change the language:

- `docs/threat-model.md` and `docs/threat-model-details.md`: trusted base, assumptions of each
  backend and boundary, known holes, and what a verified build does and does not claim.
  Kernel 1 records unsafe blocks, `assume` sites, and external calls as trusted boundaries;
  `extern c` call sites are reported when they appear in verified functions.
- `docs/verification.md`: the language-level proof model, kernel 1 fragment, tactics, and workflow
  for authors and coding agents.
- `docs/ir-semantics.md`: executable grammar and operational semantics of Foundation IR, so
  backend behavior can be compared to one written model. A differential conformance suite runs
  the same fixtures through LLVM, C11, and JavaScript and compares results and failure behavior.
- `skills/foundation/SKILL.md`: an Agent Skills document teaching the edit, `check`, close open
  obligation, and build loop, with the current kernel 1 specification surface. It requires that an agent never weaken a `requires` or `ensures`
  clause, add an `assume`, lower the FCS profile, or remove `@proved` to get a green build. If an
  obligation cannot be proved, the agent must report the open goal and the facts it has.
- `benchmarks/bench.fn` and `docs/benchmarks.md`: a Foundation benchmark script and raw JSON output for
  check time, JavaScript emission, C11 and LLVM build time, binary size, execution time, and
  incremental cache measurements. `--smoke` is the CI smoke profile; `--full` requests LLVM and
  incremental measurements. Measurements carry the toolchain and must record target, compiler
  version, and flags when published; preliminary numbers are labeled as preliminary.
- Release provenance: an independent bootstrap recheck script
  (`tools/release/recheck-bootstrap.sh`) that rebuilds from the published seed SDK in a fresh
  build directory and checks the fixed point, plus a SHA-256 release manifest
  (`foundation.release-manifest/v1`, `tools/release/release-manifest.sh`) listing the commit,
  workflow run, and SHA-256 of every asset. The manifest is unsigned in kernel 1. The README and
  docs distinguish checksum verification from proofs produced by this feature.

## Compatibility

- **Language 1**: no grammar, semantic, diagnostic, runtime, or library change. A Language 1
  manifest rejects `requires`, `ensures`, `invariant`, `decreases`, `prove`, `assume`, `spec fn`,
  `@proved`, and `@total` with `FDN2601`. Existing valid Language 1 programs continue to compile
  with the same meaning. New syntax is not added to Language 1 by this proposal; it arrives only
  through the explicit `language 2` manifest change.
- **Native library ABI 1, Plugin ABI 1, and Package shared library ABI 1**: unchanged. No exported
  symbol, layout, ownership boundary, SONAME, or runtime entry point changes. Verified functions
  keep the same ABI signatures as their Language 1 equivalents. LLVM and C11 backends may elide a
  runtime check only after the kernel discharges its obligation.
- **Package Interface IR**: schema major 1 allows only added keys. A new optional
  `specifications` key (function clauses and `spec fn` declarations) requires PII minor 7. An
  interface for a package without specifications omits the key and keeps its earlier minor level
  and bytes. Older toolchains reject a `language 2` manifest as an unknown language level;
  Language 1 packages are unaffected.
- **Runtime**: no new required runtime function or data structure and no new runtime check for
  Language 1 or Language 2 kernel 1. Verified callers prove preconditions; unverified callers of
  functions with `requires` are rejected at compile time. Language 1 builds link and behave as
  before.
- **Tooling**: `--report` is additive. `foundationc` existing commands, options, and default
  output are unchanged without it. `foundation-ls` publishes the shared analysis diagnostics for
  Language 2. `foundation-mcp` `project_verify` returns those diagnostics in its combined output;
  existing tools keep their behavior.
- **FCS**: `FCS5002` is Off by default in every profile. Existing projects, including projects on
  `fcs strict`, receive no new finding until they enable it. Advisory FCS findings remain outside
  the Language 1 compatibility promise.
- **Toolchain version**: language levels and toolchain versions are independent. Language 2 is a
  language level, not a toolchain major. Adding it is a minor toolchain release (for example
  `1.6.0`) because Language 1 behavior, ABI 1, and existing packages are unchanged. A toolchain
  `2.0.0` is reserved for a change to toolchain operation, and would still have to accept
  Language 1 and the stable ABI generations.
- **Documentation**: the distinction between checksum verification and kernel proofs is spelled
  out before the feature ships so the compatibility contract and README make the same claim.

## Diagnostics

- `FDN2601`: a Language 2 clause, attribute, or keyword form used in Language 1, or a specification
  clause, `@proved`, `@total`, `prove`, or `assume` on a declaration that cannot carry it.
- `FDN2602`: a specification expression is not pure: it calls an ordinary function, mutates,
  allocates, uses `unsafe` or `extern c`, or references a non-specification item.
- `FDN2604`: a specification boolean expression does not have type `bool`, or a `decreases`
  measure does not have an integer type. (`FDN2603` remains reserved for misplaced `result` or
  `old(...)`.)
- `FDN2605`: an open proof obligation in an `@proved` or `@total` function, or an unverified
  caller of a `@proved` or `@total` function with `requires`. The error prints the obligation kind,
  source location, assumed facts, and the expression to prove.
- `FDN2606`: an open proof obligation in an unannotated Language 2 function (warning only).
- `FDN2607`: an `unsafe` block or `extern c` call in an `@proved` or `@total` function without an
  immediately preceding `assume` statement and adjacent `// SAFETY:` comment.
- `FDN2608`: `assume` or `prove` in a disallowed position, a malformed `assume`, or a second
  `decreases` clause for the same loop or function.
- `FDN2609`: an `@total` function has a loop or recursive call without a `decreases` measure.
- `FDN2610`: reserved for recursive or cyclic `spec fn` declarations in kernel 2; kernel 1 reports
  unsupported specification recursion through `FDN2602` or `FDN2612`.
- `FDN2611`: more than one state machine `invariant` clause on the same declaration. Kernel 1
  parses state machine invariants and transition `requires` clauses; full transition invariant
  obligation emission is deferred to kernel 2.
- `FDN2612`: a proof obligation, expression, statement form, or generated proof term is outside
  kernel 1 or rejected by the kernel. The compiler fails closed; it never downgrades a kernel
  rejection to a warning.
- `FDN2613`: `@proved` or `@total` on an `extern c` declaration or another declaration without a
  body.
- `FDN8015`: `--report` cannot write its output, or the requested location is a directory or an
  unwritable path. The report contains only the fields listed under Verdict report.
- `FCS5002`: a `// SAFETY:` comment lacks a recognized category and justification (Off by default;
  advisory when enabled).
- Runtime panic: kernel 1 emits no runtime panic for `requires` or state machine invariants;
  unverified callers are rejected at compile time and invariant obligations are deferred to kernel
  2. Existing runtime panic diagnostics for retained checked operations are unchanged.

## Implementation

### Stage 0 and self-hosted compiler

- Manifest parsing accepts `language 2` and records the language level in the package digest,
  loaded project, and PII. Existing `language 1` manifests keep their digest and behavior.
- Lexer and parser accept `spec fn`, `requires`, `ensures`, `invariant`, `decreases`, `prove`,
  `assume`, `@proved`, and `@total`. The verification pass rejects these forms in Language 1 with
  `FDN2601`, while existing Language 1 programs and identifiers using the new words keep their
  behavior. The existing Stage 0 comparison suites stay green for Language 1; Language 2
  verification fixtures target the self-hosted compiler.
- A specification checker validates purity, types, well-formedness, and exported summaries.
  The checker runs on the analyzed syntax tree and semantic model before FIR lowering. PII
  minor 7 records the root package's `spec fn` declarations and function clauses.
- `compiler/selfhost/src/verify_core.fn` contains the trusted kernel, proof term representation,
  and untrusted proof search; `verify_eval.fn` and `verify_run.fn` contain the obligation
  generator and symbolic execution over function bodies and loop structure; `verify_report.fn`
  writes the verdict report. The kernel rechecks every tactic output, runs on the analyzed syntax
  tree, and depends on no external binary, solver, network service, or mutable global cache.
- The checker marks discharged expressions on the semantic model and lowering records those marks
  in FIR so backends can skip matching checks. LLVM and C11 backends omit a check only when the
  obligation is discharged; the JavaScript backend keeps its runtime checks in kernel 1. Runtime
  libraries gain no new required entry point.
- `foundationc check` and `foundationc build` accept `--report`; the writer emits deterministic
  JSON with schema `foundation.verdict/v1`. Verification diagnostics flow through the shared
  project analysis used by `foundation-ls` and by `foundation-mcp` `project_verify`, so editor and
  MCP callers see the same `FDN2601`-`FDN2613` diagnostics. The `--report` file remains a compiler
  CLI feature.
- `foundationc emit-pii` adds the optional `specifications` key for Language 2 packages; other
  emitters and all Language 1 outputs are unchanged.

### Tooling and documentation

- Add `docs/verification.md`, `docs/threat-model.md`, `docs/threat-model-details.md`,
  `docs/ir-semantics.md`, `docs/benchmarks.md`, and `skills/foundation/SKILL.md`.
- Extend `docs/language.md` with Language 2 clauses, `docs/compiler.md` with obligations and the
  kernel, `docs/compatibility.md` with the Language 2 compatibility line, and
  `docs/foundation-code-standard.md` with `FCS5002`.
- Update `README.md` to separate checksum verification from formal proof and list the verification
  status labels.
- Add a differential backend job to CI: the same FIR fixtures compiled by LLVM, C11, and
  JavaScript, comparing stdout, exit status, and panic behavior.
- Add a Foundation benchmark script run through the shell with fixed inputs and published raw
  output, and a release provenance job that rebuilds the bootstrap stages from the published seed
  and emits the release manifest.

### Delivery phases

1. **Phase 0, Language 1 compatible**: `--report`, threat model and verification docs,
   `FCS5002`, the agent skill, benchmark harness, bootstrap provenance, and the FIR semantics and
   differential suite. No language syntax changes.
2. **Phase 1, Language 2 kernel 1**: clauses, `spec fn`, `@proved`, `@total`, loop and recursive
   measures, state machine invariant and transition clause parsing, `assume`, `prove`, proof
   kernel, tactics, check elision for LLVM and C11, PII minor 7, language server and MCP
   integration.
3. **Phase 2, wider automation**: quantifiers over finite ranges, recursive `spec fn` with
   termination proofs, external certificate import checked by the kernel, and further backend and
   concurrency invariants. Each addition follows its own proposal and compatibility review.

## Tests

- Language 1 regression: the existing compiler, library, runtime, package, C ABI, plugin, LLVM,
  C11, and JavaScript suites pass unchanged. Language 1 fixtures using the new words as
  identifiers still compile.
- Rejection fixtures under `tests/verification/`: Language 2 forms in Language 1 (`FDN2601`);
  impure specifications (`FDN2602`); type errors (`FDN2604`); open obligations and unverified
  callers (`FDN2605`); missing `assume` or `// SAFETY:` on a trusted boundary (`FDN2607`);
  misplaced `assume` (`FDN2608`); missing measures (`FDN2609`); unsupported kernel fragments and
  kernel rejections (`FDN2612`); attributes on bodyless declarations (`FDN2613`); report write
  failure (`FDN8015`).
- Acceptance fixture `tests/verification/accept`: `spec fn`, `requires`, `ensures`, `@proved`,
  `@total`, loop invariant and decreases, `prove`, `assume` before `unsafe`, slice index
  obligations, and recursive and non-recursive calls.
- Kernel soundness: false postconditions and false `prove` statements are rejected; tactic
  outputs are rechecked by the kernel and rejections fail closed as `FDN2612` or `FDN2605`.
- Backend check elision: `tests/verification/report` and `elision_plain` verify that a discharged
  index drops `fdn_bounds_check_from` in C output while a Language 1 index keeps it; the
  differential suite compares LLVM, C11, and JavaScript output and exit status.
- ABI and PII: Language 1 PII fixtures and golden checks are unchanged; `tests/verification/pii`
  checks PII minor 7 `specifications` for `spec fn` and clauses; `pii_plain` checks that Language
  1 omits the key and keeps its minor level. The existing API, symbol, layout, SONAME, and plugin
  suites are unchanged.
- Verdict report: schema `foundation.verdict/v1`, deterministic bytes for repeated runs,
  `verified` true for the accepted fixture, and `FDN8015` on an unwritable output.
- FCS: `FCS5002` produces no finding by default, fires when enabled for a missing category or
  justification, and is advisory/configurable.
- Differential backends: the fixtures run on LLVM, C11, and JavaScript with matching output and
  exit status.
- Bootstrap and provenance: `tools/release/recheck-bootstrap.sh` rebuilds from a published seed
  and compares stage2 and stage3; `tools/release/release-manifest.sh` emits SHA-256 records for
  the twelve SDK assets; the release workflow publishes the manifest with the release.
- Not covered in kernel 1: state machine construction and transition obligation emission and
  runtime checks (parsed and validated only), `old(...)` over fields and mutable parameters in
  rejection fixtures beyond the accepted scalar case, recursive or cyclic `spec fn`, quantifiers,
  and concurrency invariants. These are deferred to kernel 2.

## Alternatives

- **Full dependent type theory or a bundled proof assistant**: gives expressive proofs but adds a
  new type theory, proof syntax, and large trusted kernel. It does not fit Foundation's application
  users or multi-target product, and most bounds, ownership, and state invariants need only
  first-order arithmetic and case analysis. The kernel is designed so a stronger logic can be
  added by proposal later.
- **Trust an external SMT solver as an oracle**: fast to implement, but every proof then depends on
  the solver's soundness and version. Rejected for kernel 1; a solver may later supply certificates
  the kernel checks.
- **Runtime assertions only**: easy to add, but they do not prove a property for all inputs and
  cannot remove checks. Language 2 keeps runtime checks only where no proof exists.
- **Verification as a separate external tool**: cannot see FIR, package interfaces, or backend
  lowering, and would duplicate type, ownership, and state machine rules. Keeping obligations in
  the compiler lets exported contracts travel through PII and lets the backends use proofs.
- **Changing Language 1 semantics or emitting obligations by default**: breaks the permanent
  Language 1 promise and changes existing programs. Language 2 is explicit, preserves Language 1,
  and keeps existing ABI 1 boundaries untouched.
- **Making `assume` and unproved builds the default**: would let builds silence obligations with a
  keyword. This design rejects `assume` outside verified boundaries, lists every assumption in the
  report, and makes `@proved` fail on open obligations.
- **Reusing a research language and its proof assistant as a dependency**: the available research
  preview targets one platform, requires its own proof assistant and build system, is not
  maintained, and would replace Foundation's compiler and multi-target support. Only the
  verification model and tooling discipline are adopted here, reimplemented on FIR.

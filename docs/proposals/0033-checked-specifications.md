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

- **Unannotated**: its specifications are checked for well-formedness. Its body obligations are
  reported as warnings (`FDN2606`) and its `ensures` clauses are not assumed by callers.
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
- `bool`, integer, enum, state machine, value struct, and slice values;
- arithmetic, comparison, bitwise, and logical operators, `if`/`else`, and `match`;
- `len(value)` and indexed reads `values[index]` on slices and fixed arrays;
- calls to `spec fn` declarations.

`&&` and `||` short-circuit as in executable code. A specification read `values[index]` or a
division is required to be well-defined only where it is evaluated.

Integer expressions in specifications denote mathematical integers. The machine range of a type is
available as a fact (for example, an `i32` value is at least `-2147483648` and at most
`2147483647`), and mixed-width integer comparisons compare their mathematical values. Spec
arithmetic never wraps.

A specification expression may not call an ordinary function, allocate, mutate, use `unsafe`, call
`extern c`, or read task or thread-local state. A specification read of `values[index]` or a
division by zero is a proof obligation of the specification itself; a specification expression
that may not be well-defined on its inputs is rejected where it is written.

A reusable specification is a package-scope `spec fn`:

```foundation
spec fn inBounds(index usize, values [i32]) bool {
    index < len(values)
}

spec fn within(value i32, low i32, high i32) bool {
    value >= low && value <= high
}
```

A `spec fn` is total, has a single expression body, cannot recurse in Language 2 kernel 1, and is
never emitted as runtime code. It is visible in other packages that import its package and is
recorded in Package Interface IR with the same visibility as an ordinary function.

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

- `requires` states a precondition. Every call must establish it. In an unverified function the
  compiler emits a runtime check that panics at the call site when it is false.
- `ensures` states a postcondition on every return path. `result` names the returned value.
  `old(expression)` names the value of an expression on entry, including fields of `&self` and
  `&` parameters. An `ensures` clause on an `@proved` or `@total` function may be assumed by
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
the state graph.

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
- every checked arithmetic operation: add, subtract, multiply, unary minus, divide, remainder, and
  shift, including overflow, underflow, division by zero, and shift count ranges;
- every loop invariant at entry and on preservation, and every `decreases` measure for
  non-negativity and strict decrease;
- every state machine invariant at construction and at transition destinations, assuming it on the
  source state;
- every recursion `decreases` measure for strict decrease;
- every `prove` statement, and every specification well-formedness condition.

An obligation is discharged when the kernel accepts a proof term for it. When any remains open in
an `@proved` or `@total` function, the build fails with `FDN2605` and prints the obligation kind,
location, the facts available at that point, and the expression to prove. An unannotated Language 2
function reports its open obligations as warnings (`FDN2606`).

### Proof kernel and automation

The compiler contains a small trusted kernel that checks proof terms for Language 2 kernel 1:

- propositional connectives, equality and congruence closure;
- linear arithmetic over mathematical integers, with facts about each machine type's range and
  bit-vector widths where linear bounds suffice;
- booleans, enums, value structs, and state machine variants with case split;
- slices and fixed arrays through `len` and indexed reads;
- `old(...)` and `result` in two-state postcondition formulas;
- induction on loop counters and natural-number measures from `invariant` and `decreases`.

Kernel 1 is quantifier-free. Floating-point value reasoning, heap and pointer separation logic,
string-content reasoning beyond length and equality, and nested or unbounded quantifiers are
outside kernel 1 and produce `FDN2612` instead of an unproven claim. The trusted base, its
assumptions, and its known holes are recorded in `docs/threat-model.md`.

Automatic tactics (interval and range analysis, simplification, linear arithmetic, congruence
closure, case split, and loop induction) are not trusted. They may only construct proof terms,
and the kernel rechecks every term. No external solver is trusted. A future integration may use an
external prover only if it produces a certificate the kernel checks, or states an explicit
`assume`.

The verification cache, if added later, keys entries by the canonical function, contract, and
dependency digests. A stale or failed cache entry is never used as a proof; the kernel rechecks a
certificate before accepting it.

### Runtime behavior

- In Language 2, an `@proved` or `@total` function may omit runtime checks for operations whose
  obligation was discharged. Under kernel soundness the omitted check could never have failed, so
  observable behavior is unchanged.
- An unverified Language 2 caller checks callee `requires` at runtime and panics at the call site
  when false. A verified caller proves them and emits no check.
- A state machine invariant is checked at runtime at construction and transitions outside verified
  contexts, as described above.
- Language 1 emits exactly the same code as before. No new runtime symbol is required by
  Language 1 programs.

### Verdict report

`foundationc check` and `foundationc build` accept `--report <path>` and write a deterministic JSON
document with schema `foundation.verdict/v1`. The report is an output file, not part of the binary,
the C ABI, or Package Interface IR. It records:

- toolchain version, compiler binary SHA-256, seed SDK identity, package and lock digests, source
  digests, language level, target triple, CPU, features, backend, FCS profile, and build flags;
- each `@proved` and `@total` function and its discharged obligations;
- each `prove` statement and each `assume`, with location, expression, and adjacent `// SAFETY:`
  text;
- each `unsafe` block and `extern c` call, with its `// SAFETY:` status and whether it was inside
  verified code;
- runtime checks retained and elided by kind and count;
- open obligations with their diagnostic codes;
- output artifacts with SHA-256 digests;
- a top-level `verified` boolean that is true only when every `@proved` and `@total` function has
  zero open obligations and no undeclared assumption is present.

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
project with `fcs_rule FCS5002 warning` or `fcs_rule FCS5002 error`. The verdict report includes
the category and text for every comment. `FCS5001` keeps its current rule for the public raw
boundary. No existing Language 1 project changes behavior unless it enables the rule.

### Supporting verification artifacts

The following deliverables support the same goal and do not change the language:

- `docs/threat-model.md` and `docs/threat-model-details.md`: trusted base, assumptions of each
  backend and boundary, known holes, and what a verified build does and does not claim.
- `docs/verification.md`: the language-level proof model, kernel 1 fragment, tactics, and workflow
  for authors and coding agents.
- `docs/ir-semantics.md`: executable grammar and operational semantics of Foundation IR, so
  backend behavior can be compared to one written model. A differential conformance suite runs
  the same fixtures through LLVM, C11, and JavaScript and compares results and failure behavior.
- `skills/foundation/SKILL.md`: an Agent Skills document teaching the edit, `check`, close open
  obligation, and build loop. It requires that an agent never weaken a `requires` or `ensures`
  clause, add an `assume`, lower the FCS profile, or remove `@proved` to get a green build. If an
  obligation cannot be proved, the agent must report the open goal and the facts it has.
- `benchmarks/` and `docs/benchmarks.md`: reproducible scripts and published raw data for
  edit-to-binary latency in incremental mode, cache hit behavior, build time on LLVM, C11, and
  JavaScript, binary size, and a fixed runtime workload. Measurements carry the toolchain, target,
  compiler version, and flags; preliminary numbers are labeled as preliminary.
- Release provenance: an independent bootstrap recheck that rebuilds stage1 from the published seed
  SDK, stage2 from stage1, and checks the fixed point, plus a signed release manifest listing the
  commit, workflow run, and SHA-256 of every asset. The README and docs distinguish checksum
  verification from proofs produced by this feature.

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
  `specifications` key (function clauses and `spec fn` declarations) and the recorded
  `languageLevel: 2` require PII minor 6. An interface for a package without specifications omits
  the key and keeps its earlier minor level and bytes. Older toolchains reject a `language 2`
  manifest as an unknown language level; Language 1 packages are unaffected.
- **Runtime**: no new required runtime function or data structure. State machine invariants and
  unverified precondition checks lower to existing panic paths with the active source location.
  Language 1 builds link and behave as before.
- **Tooling**: `--report` is additive. `foundationc` existing commands, options, and default
  output are unchanged without it. `foundation-ls` may publish obligations and assumptions as
  diagnostics for Language 2 only. `foundation-mcp` adds report information to
  `project_verify`; existing tools keep their behavior.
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
- `FDN2603`: `result` or `old(...)` used outside an `ensures` clause.
- `FDN2604`: a `requires`, `ensures`, `invariant`, or `prove` expression does not have type `bool`,
  or a `decreases` measure does not have an unsigned integer type.
- `FDN2605`: an open proof obligation in an `@proved` or `@total` function. The error prints the
  obligation kind, source location, assumed facts, and the expression to prove.
- `FDN2606`: an open proof obligation in an unannotated Language 2 function (warning only).
- `FDN2607`: an `unsafe` block or `extern c` call in an `@proved` or `@total` function without an
  immediately preceding `assume` statement and adjacent `// SAFETY:` comment.
- `FDN2608`: `assume` or `prove` in a disallowed position, a malformed `assume`, or a second
  `decreases` clause for the same loop or function.
- `FDN2609`: an `@total` function has a loop or recursive call without a `decreases` measure.
- `FDN2610`: a specification references a recursive `spec fn`, an unexported or cyclic
  specification, or an unknown contract name.
- `FDN2611`: a state machine `invariant` clause on a declaration that is not a `state_machine`, or
  an invariant expression that cannot read the machine value.
- `FDN2612`: a proof obligation or generated proof term is outside kernel 1 or rejected by the
  kernel. The compiler fails closed; it never downgrades a kernel rejection to a warning.
- `FDN2613`: `@proved` or `@total` on an `extern c` declaration or another declaration without a
  body.
- `FDN8015`: `--report` cannot write its output, or the requested location is a directory or an
  unwritable path.
- `FCS5002`: a `// SAFETY:` comment lacks a recognized category and justification (Off by default;
  advisory when enabled).
- Runtime panic: a failed `requires` check at an unverified call site or a failed state machine
  invariant check names the source location and the failing specification. Runtime panic text is
  not a stable compatibility surface, matching existing checked-operation diagnostics.

## Implementation

### Stage 0 and self-hosted compiler

- Manifest parsing accepts `language 2` and records the language level in the package digest,
  lock, PII, and debug metadata. Existing `language 1` manifests keep their digest and behavior.
- Lexer and parser accept `spec fn`, `requires`, `ensures`, `invariant`, `decreases`, `prove`,
  `assume`, `@proved`, and `@total` only for Language 2 packages. A Language 1 parser path produces
  the same syntax tree and diagnostics as today. Stage 0 and self-hosted compilers share the
  conformance fixtures so diagnostics stay byte-identical where documented.
- A specification type checker validates purity, types, well-formedness obligations, and exported
  summaries. Summaries are stored in FIR and exported through PII minor 6.
- A new `compiler/selfhost/src/proof/` module contains the trusted kernel, proof term
  representation, and the untrusted tactic layer. The obligation generator runs on FIR: function
  summaries, call graph, loop structure, state machine graph, and CFG edges produce proof
  obligations. The kernel rechecks every tactic output. The kernel depends on no external binary,
  solver, network service, or mutable global cache.
- Lowering records discharged obligations in FIR so backends can skip the matching check emission.
  LLVM and C11 backends omit a check only when the obligation is discharged; the JavaScript
  backend follows the same rule for emitted checks. Runtime libraries gain no new required entry
  point.
- `foundationc check` and `foundationc build` accept `--report`; the JSON writer validates the
  schema, sorts keys deterministically, and writes the artifact. `foundation-ls` maps obligations
  and assumptions to diagnostics and hover. `foundation-mcp` returns the report path and
  `verified` flag from `project_verify`.
- `foundationc emit-fsm`, `emit-metadata`, `emit-pii`, `emit-c-header`, and the SDK generators
  preserve their existing output for Language 1 and add the optional specification fields for
  Language 2.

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
- Add a benchmark job with fixed inputs and published raw output, and a release provenance job
  that rebuilds the bootstrap stages from the published seed and emits the release manifest.

### Delivery phases

1. **Phase 0, Language 1 compatible**: `--report`, threat model and verification docs,
   `FCS5002`, the agent skill, benchmark harness, bootstrap provenance, and the FIR semantics and
   differential suite. No language syntax changes.
2. **Phase 1, Language 2 kernel 1**: clauses, `spec fn`, `@proved`, `@total`, loop measures,
   state machine invariants, `assume`, `prove`, proof kernel, tactics, check elision for LLVM and
   C11, PII minor 6, language server and MCP integration.
3. **Phase 2, wider automation**: quantifiers over finite ranges, recursive `spec fn` with
   termination proofs, external certificate import checked by the kernel, and further backend and
   concurrency invariants. Each addition follows its own proposal and compatibility review.

## Tests

- Language 1 regression: the complete existing compiler, library, runtime, package, C ABI, plugin,
  LLVM, C11, and JavaScript suites pass with unchanged output. Language 1 fixtures using the new
  words as identifiers still compile.
- Rejection fixtures: each Language 2 form in Language 1 (`FDN2601`); impure specifications
  (`FDN2602`); misplaced `result` and `old` (`FDN2603`); type errors (`FDN2604`); misplaced
  `assume` and `prove` (`FDN2608`); missing measures (`FDN2609`); unsupported kernel fragment
  (`FDN2612`); attributes on bodyless declarations (`FDN2613`).
- Acceptance fixtures: `clamp`, guarded slice index, bounds-checked loop with invariant and
  decreases, state machine invariant established and rejected paths, `assume` around `unsafe` and
  `extern c`, `prove` intermediate facts, `spec fn` across packages, and `old(...)` over mutable
  parameters and fields. Each has a matching rejected case.
- Kernel soundness: negative fixtures for false postconditions, false invariants, overflow that
  wraps in machine arithmetic but violates the mathematical statement, and unsound induction. The
  kernel must reject all of them. Mutation tests corrupt proof terms and check that rechecking
  fails closed.
- Backend check elision: verified and unverified variants of the same program produce the same
  results; disassembly or IR inspection confirms an eliminated check only for discharged
  obligations; a program with an unproved guard still panics at the expected location.
- State machine runtime behavior: unverified construction and transitions panic on invariant
  violation; verified transitions prove and elide; `emit-fsm` output matches the graph unchanged.
- ABI and PII: an ABI 1 library built by an older toolchain links and runs with a Language 2
  proved consumer; symbol, layout, SONAME, and plugin checks are unchanged; PII without
  specifications keeps its previous minor level and byte-identical output; PII minor 6 round-trips
  specifications and older generators tolerate the added key.
- Verdict report: schema validation, deterministic bytes for identical inputs, absolute-path and
  time independence, `verified` true only when no open obligation or undeclared assumption exists,
  and `FDN8015` on unwritable output.
- FCS: `FCS5002` produces no finding by default, accepts each category, rejects missing
  justification, and appears in the report with category and text.
- Differential backends: the FIR semantics fixtures run on LLVM, C11, and JavaScript with matching
  results and failure behavior.
- Provenance: the release workflow rebuilds stage1 and stage2 from the published seed, checks the
  byte-identical fixed point, and verifies the release manifest hashes all assets.
- Benchmarks: fixed fixtures produce parseable results and fail the job on a regression threshold
  agreed in the job definition.
- Self-host bootstrap: stage0 and self-hosted compilers agree on Language 2 diagnostics and
  accepted fixtures, and the self-hosted stage2 and stage3 builds remain byte-identical.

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

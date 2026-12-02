# 0021: Variant names in payload patterns

Status: accepted

## User problem

A payload pattern is an identifier that binds the payload:

```foundation
match fs.Kind(path) {
    Ok(Directory): {}
    _: return .None
}
```

This reads as "the result is `Ok` and the kind is `Directory`". It actually binds a new variable
named `Directory` and accepts every `Ok`, so a missing path, a file, and a symbolic link all take
the first arm. The compiler accepts it without a warning. The self-hosted compiler itself
contained thirteen such checks. As a result, the package cache accepted entries that did not
exist, and `package fetch` failed on an empty cache.

## Design

### Rule

In a payload pattern `Variant(name)`, `name` must not be the name of a variant of the payload's
enum type, when the payload type is an enum. Such a pattern is rejected with `FDN2550`. The message
says that the arm binds a variable, and shows both correct forms:

```text
error[FDN2550]: `Directory` names a variant of EntryKind; this pattern binds a variable
  and matches every `Ok`. Match the payload in a nested match:
      Ok(kind): match kind { Directory: ..., _: ... }
  or bind it with a lower-case name.
```

A binding that only looks like a variant name, but whose payload is not an enum with that variant,
is accepted unchanged.

### Naming lint

The linter rule `FCS8001` reports any payload binding that starts with an upper-case letter.
Foundation reserves upper case for exported declarations and types, so an upper-case local binding
is always misleading, even when no variant has that name.

### Nested patterns

Matching a variant of the payload directly in the outer pattern (for example `Ok(.Directory)`) is
not part of this proposal. It needs its own design, covering nesting depth, guards, exhaustiveness,
and moves out of nested payloads. This proposal only removes the trap, so that code which reads as
a nested check cannot compile with a different meaning.

## Compatibility

The change rejects code that compiles today. It is accepted for a minor release because every
rejected pattern runs a different branch from the one its text describes. There are no correct
uses to preserve: a binding named after a variant is always either a bug or a confusing name, and
renaming it keeps the behaviour. Before release, the standard library, the SDK packages, and every
package in the public registry are compiled with the rule. Each hit is fixed, and the count is
recorded in the release notes.

## Diagnostics

- `FDN2550`: a payload binding named after a variant of the payload's enum type.
- `FCS8001` (lint, warning under Standard): a payload binding whose name starts with an
  upper-case letter.

## Implementation

- Stage0 and the self-hosted compiler: the check in match arm resolution, where the payload type
  is known.
- Linter: the naming rule.
- The thirteen self-hosted compiler sites were corrected in 1.0.2, through the shared
  `isRealDirectory` and `isRegularFile` helpers.

## Tests

- `Ok(Directory)` over `Result<EntryKind, E>` is rejected with `FDN2550`, on both compilers.
- `Ok(kind)` followed by a nested match is accepted.
- `Some(Value)` over `Option<i32>` is accepted by the compiler and reported by the linter.
- The registry sweep compiles every published package and lists the hits.

## Alternatives

- Make the pattern match the variant. Rejected for this release: it silently changes the meaning
  of code that compiles today, and the semantics of nested patterns need their own proposal.
- Lint only. Rejected: the wrong arm runs at run time, so the failure must be a compile error.

# 0045: Match on values and guards

Status: accepted

## User problem

`match` works only on enums. A choice between numbers or texts is a chain of comparisons that names
the value every time. A condition on the content of a variant needs an `if` inside the arm, and the
other case has to be written twice.

## Design

`match` compares an integer, a `bool`, or a `String` with values:

```foundation
match code {
    200 | 204: "ok"
    limits.Missing: "missing"
    _: "unknown"
}
```

An arm may list several values with `|`, and a constant may stand for one. The matched expression
is evaluated once. `_` is required unless both `bool` values are there.

A guard is a condition after the pattern of an enum:

```foundation
match result {
    Ok(size) if size > 5: print(f"big ${size}")
    Ok(size): print(f"${size}")
    Err(error): print(error)
}
```

A guard reads the content and cannot move it. An arm with a guard does not count when the compiler
checks that every variant is covered.

Rejected:

```foundation
match code { 1: "a" }              // FDN2040
match code { 1: "a" 1: "b" _: "" } // FDN2039
match 1.5 { _: "" }                // FDN2037
```

## Compatibility

A `match` on these types was rejected with `FDN2037`, and a guard was a syntax error. No accepted
program changes its meaning. The ABI does not change.

## Diagnostics

- `FDN2037` also names the types that `match` compares.
- `FDN2039` also reports a value that appears twice.
- `FDN2040` also reports a missing `_`.
- `FDN2210` also reports a pattern that is not a value.
- `FDN2256`: the text stands in a place that a call finds, as in `names[next()]`, and needs a name
  first.

## Implementation

The semantic analysis turns the arms into comparisons in the order in which they are written. An
arm with a guard that fails goes on with the next one. No backend has a new instruction.

## Tests

`tests/forms/options.fn` runs on every native backend. `tests/forms/reject` covers a repeated
value, a missing `_`, a `f64`, an enum pattern on a number, and a value moved by a guard.

## Alternatives

- Leaving `_` optional and doing nothing for other values hides cases that the program forgot.
- A match on `f64` compares numbers for equality, which rounding makes fragile.

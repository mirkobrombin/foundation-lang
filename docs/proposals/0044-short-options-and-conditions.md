# 0044: Short forms for options, results and conditions

Status: accepted

## User problem

Passing an error on takes a block for every call. Using a value only when there is one takes a
`match` with two arms. A chain of conditions is indented once more for each of them.

## Design

`value?` gives the content of an `Option` or a `Result`. When there is none, the function returns
`.None` or the same error:

```foundation
fn total(a String, b String) Result<i64, String> {
    .Ok(half(a)? + half(b)?)
}
```

The function returns an `Option` for an `Option`, and a `Result` with the same error type for a
`Result`. What it owns is dropped as with `return`.

`if const` runs a block with the content:

```foundation
if const name = lookup() { print(name) } else { print("nobody") }
```

After `else` in a declaration a plain value may stand without braces, and `else if` continues a
choice:

```foundation
const port = parse.I64(word) else 8080
if port < 1024 { print("system") } else if port < 49152 { print("known") } else { print("free") }
```

Rejected:

```foundation
fn main() i32 { const size = measure()? 0 }  // FDN2255, main returns no Option or Result
if const size = 3 {}                         // FDN2254
```

## Compatibility

All four forms were syntax errors, so no accepted program changes its meaning. The ABI does not
change.

## Diagnostics

- `FDN1070`: a name is missing after `if const`.
- `FDN1071`: `=` is missing after that name.
- `FDN2254`: the value is neither an `Option` nor a `Result`.
- `FDN2255`: the function cannot return the missing value or the error.

## Implementation

Each form becomes a construction that existed: a `match`, a `return`, or a nested `if`. Moves and
drops follow from it, and no backend has a new instruction.

## Tests

`tests/forms/options.fn` and `conditions.fn` run on every native backend, with values that own
memory on both paths. `tests/forms/reject` covers the diagnostics, a value used after it was
opened, and a chain that is too long.

## Alternatives

- Converting one error type to another in `?` hides a call. A program that needs it writes the
  conversion.
- A keyword such as `try` before the call reads against the order in which a chain of calls runs.

# 0046: Struct comparison, changed copies and short fields

Status: accepted

## User problem

Comparing two structs takes one comparison for every field, and a field added later is forgotten. A
copy with one changed field names all the others. A literal repeats every local that has the name
of its field.

## Design

`==` and `!=` compare two values of a struct field by field:

```foundation
if here == Spot { x = 1 y = 2 } { print("arrived") }
```

Every field must be a number, a `bool`, a `String`, an enum without payloads, a raw pointer, or a
struct made of these. The comparison only reads.

`with` gives a struct with the same fields except those that it names:

```foundation
const moved = here with { x = 9 }
```

When the struct copies, the first value stays usable. When it does not, its fields move to the new
one and the first value is gone. The fields that it replaces are dropped.

An initializer may leave out a value that has the name of its field:

```foundation
const spot = Spot { x y = 2 }
```

Rejected:

```foundation
const same = file == other          // FDN2012, a field has no equality
const changed = 3 with { x = 1 }    // FDN2257
const twice = here with { x = 1 x = 2 }  // FDN2026
```

## Compatibility

Comparing structs was rejected with `FDN2012`, and the other forms were syntax errors. `with` was a
reserved word before. No accepted program changes its meaning. The ABI does not change.

## Diagnostics

- `FDN2012` also names the field that has no equality, or that is private to another package.
- `FDN2257`: `with` follows a value that is not a struct.
- `FDN2025` and `FDN2026` report an unknown and a repeated field, as in a literal.

## Implementation

A comparison becomes one comparison for each field. `with` becomes a literal that reads or moves
the other fields. No backend has a new instruction.

## Tests

`tests/forms/structs.fn` runs on every native backend, with structs that own texts.
`tests/forms/reject` covers the diagnostics and a value used after `with` moved it.

## Alternatives

- Comparing the bytes of a struct gives wrong results for padding, texts, and decimal numbers.
- An attribute that allows equality would be needed on nearly every small struct. Rejecting the
  fields that cannot be compared is enough.

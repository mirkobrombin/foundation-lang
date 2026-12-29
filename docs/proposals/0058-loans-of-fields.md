# 0058: Loans of single fields

Status: accepted

## User problem

A call could not edit one field of a value while it used another one:

```foundation
struct world {
    points array.Array<i64>
    total i64
}

spread(&place.points, &place.total)   // FDN2073
```

The two fields never share memory, but a loan covered the whole binding. Programs copied a field,
took it out with `replace` and put it back, or passed the whole struct to a function that needed two
of its fields. A loop that edits a list of a struct could not read the other fields either.

## Design

A loan covers the place that is lent, up to its last field. Two loans conflict when one place lies
in the other, or when they are the same place.

```foundation
spread(&place.points, &place.total)
place.first.Take(&place.second.count)
place.total += feed(&place.points, place.total)

for &point in place.points {
    point += place.offset
    place.total += point
}
```

This holds for arguments, for the receiver of a method, for the sequence of a loop, for `replace`,
and for the target of an assignment such as `+=`.

Rejected as before:

```foundation
swap(&place.total, &place.total)      // FDN2073
fill(&place.inside, &place.inside.x)  // FDN2073
swap(&place.grid[0], &place.grid[1])  // FDN2073
take(&place.total, $place)            // FDN2067
```

A place ends at the first index, because two indexes can name the same element. It also ends at a C
union, whose fields share their storage, and at a raw pointer. A closure that captures a binding
still lends all of it.

## Compatibility

Every program that compiled still compiles and does the same. The rule only accepts more programs.
Ownership does not change: each value has one owner, and an edit is the only access to its place for
as long as it lasts. The ABI does not change.

## Diagnostics

No new codes. `FDN2067`, `FDN2073`, and `FDN2075` are reported when the places overlap.

## Implementation

The semantic analysis keeps a list of lent fields next to the loan of each binding. The language
server uses the same analysis. No backend changes.

## Tests

`tests/forms/field-loans.fn` runs on every native backend. `tests/forms/reject/field-loans-*.fn`
cover equal places, a place inside another one, two elements, a union, the whole binding, a method,
a loop, a closure, a move, and `+=`.

## Alternatives

- Naming the fields in the type of a parameter would let a method lend only some fields of its
  receiver. It needs new syntax, and a function would show its inner parts to its callers.
- Comparing constant indexes would accept `grid[0]` and `grid[1]` together, but not `grid[i]` and
  `grid[j]`. One rule for every index is easier to learn.

# 0040: Read a number while updating it

Status: accepted

## User problem

`n += n * 2` is an error (`FDN2073`), and so is `counter.total += counter.step`. A compound
assignment holds an exclusive edit loan on the root of its place, and the value may not even read
that root. The program needs a constant with no meaning of its own, or the longer
`n = n + n * 2`, which the compiler accepts.

## Design

While a compound assignment updates a place that holds a number, its value may read the root of
that place:

```foundation
n += n * 2
counter.total += counter.step
values[i] += values[i + 1]
```

- The place is still evaluated once, before the value.
- The value sees the numbers from before the assignment.
- The value may not edit or transfer the root. Both stay errors.
- Places with any other type keep the exclusive loan. `name += name` for a `String` stays an error.

Rejected:

```foundation
n += change(&n)               // FDN2073
counter.count += counter.next() // FDN2073 when next takes &self
holder.count += take($holder) // FDN2067
```

## Compatibility

No accepted program changes its meaning. Ownership, moves, and drops stay as they are: a number has
no owner, and nothing can change the root between the read and the write.

## Diagnostics

None are new. The codes above keep their meaning.

## Implementation

The semantic analysis takes a shared loan in place of the exclusive one when the updated place
holds a number. Nothing changes in the lowered program or in a backend.

## Tests

One program on every native backend updates locals, edit borrows, fields, elements, and an index
from their own values. Rejected programs cover an edit borrow, an edit receiver, a transfer, and a
`String` in the value.

## Alternatives

- Keeping the rule for all types is simpler to state, but the error protects nothing where the
  value only reads numbers.
- Allowing reads for every type would let a value borrow text that the assignment then replaces.

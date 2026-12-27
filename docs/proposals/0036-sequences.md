# 0036: Index a library type

Status: proposed

## User problem

Only fixed arrays and slices have `value[index]`, `len`, and `for`. A growable array from a library
needs a function value to show an element, because a loan cannot be returned.

## Design

`@sequence(items, count)` on a struct names a `*T` field with the first element and a `usize` field
with the number of elements:

```foundation
@sequence(items, count)
struct Array<T> {
    items *T
    count usize
    room usize
}
```

A place of that type then works as a fixed array does:

- `values[index]` is a place with a bounds check, and nested sequences chain: `rows[1][2]`.
- `len(values)`, `!values`, and `for value in values` read it. `for &value in values` edits it.
- `values` and `&values` lend the elements to a `[T]` parameter.

The ownership rules do not change. The elements are lent for one expression, one call, or one loop,
and the sequence is borrowed for as long. An assignment opens the place after its value is ready, so
`values[0] = next(&values)` stays correct when `next` moves the block.

A temporary sequence can be lent to a call, to `len`, and to a loop, which keep it until they end.
An index into one is rejected, because the element could outlive it.

A `*const T` field lends the elements for reading only: an assignment, `for &value`, and a loan to
`&[T]` are rejected.

The type promises that `count` values are alive from `items` onward.

## Compatibility

`sequence` becomes a compiler attribute. No accepted program changes its meaning.

## Diagnostics

- `FDN2551`: the attribute is not on a struct, or does not name two fields of the right types.
- `FDN2552`: an index or an edit reaches into a temporary sequence, which nothing keeps.
- `FDN2073`: an index, a loop body, or another argument edits the sequence.

## Tests

One program on every native backend changes a sequence from its own assignment, replacement, and
argument, grows it while a loop reads it by index, and nests sequences in records. Rejected programs
cover each diagnostic.

## Alternatives

- Returning a loan from a method would add lifetimes to function signatures.
- A contract with an indexing method would need the same returned loan.

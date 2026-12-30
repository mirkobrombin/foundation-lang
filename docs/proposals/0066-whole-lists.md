# 0066: Work on whole lists

Status: accepted

## User problem

`array.Array` adds one value at a time. A program that joins two lists of bytes writes a loop, and
that loop takes about 20 times as long as one copy. The same goes for comparing two lists and for
looking for a value.

## Design

In `std.array`:

```foundation
fn Append<T generic.Copy>(&to Array<T>, values [T]) void
fn CopyOf<T generic.Copy>(values [T]) Array<T>
```

`Append` makes room once and adds all values at the end. `CopyOf` makes a new list with the same
values.

In `std.sequence`, beside `ContainsValue`:

```foundation
fn FindValue<T generic.Equal>(values [T], wanted T) Option<usize>
fn CountValue<T generic.Equal>(values [T], wanted T) usize
fn SameValues<T generic.Equal>(left [T], right [T]) bool
```

An empty list adds nothing. An array that lends its own values to `Append` is FDN2073, because the
values move when it grows; `CopyOf` makes the list to add. `Reserve` keeps its interface, and a block
that grows gets at least twice the room.

`FindValue` gives the position of the first equal value. `SameValues` is true when both lists have
the same length and equal values.

```foundation
var page = array.CopyOf(header)
array.Append(&page, body)
const end = sequence.FindValue(page, 10) else { len(page) }
```

## Compatibility

Only new names.

## Diagnostics

None. A type that does not fit the contract is refused as in every other generic function.

## Implementation

`Append` and `CopyOf` copy one block of memory. The other three are plain loops, later over
`Vector`. The compiler does not know any of these names.

## Tests

Empty lists, one value, lengths around 16, 32 and 64, structs, texts, and a list that is added to a
copy of itself.

## Alternatives

- `Append` as a method would also have to exist for lists of values that cannot be copied, and
  could only stop the program there.

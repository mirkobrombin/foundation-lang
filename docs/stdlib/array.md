# `std.array`

`std.array.Array<T>` keeps values of any type in one block of memory that grows. It works as a fixed
array does: index it, take its length, loop over it, and lend it to a `[T]` parameter.

```foundation
import std.array

var names = array.New<String>()
names.Push("Ada")
names.Push("Grace")
names[0] = "Ada Lovelace"
for name in names { print(name) }
```

The public surface is:

```foundation
fn New<T>() Array<T>
fn Filled<T>(count usize, $value T) Array<T>
fn Dense<T>(count usize, $value T) Array<T>
fn Len(self) usize
fn IsEmpty(self) bool
fn Reserve(&self, more usize) void
fn Push(&self, $value T) void
fn Pop(&self) Option<T>
fn Insert(&self, index usize, $value T) void
fn Remove(&self, index usize) T
fn SwapRemove(&self, index usize) T
fn Swap(&self, left usize, right usize) void
fn Truncate(&self, length usize) void
fn Clear(&self) void

fn Sort<T>(&values [T], compare fn(T, T) i32) void
```

`Filled` returns an array that starts with `count` copies of a value, so
`array.Filled<i64>(1000, 0)` is a table of a thousand zeros. The value has to be one that copies: a
number, a `bool` or a struct of them. For other values it panics.

`Dense` returns the same array and says that the program goes on to write it almost everywhere. Use
it for tables of many megabytes. Where Linux hands out huge pages on request, a block of 4 MB or
more then asks for them. Writing it takes less time, but one place in use takes the whole page
around it, often 2 MB. A table with few places in use, far from each other, can take its whole size
that way: use `Filled` for it. An array that outgrows its block asks by itself when the new one has
4 MB or more.

An index past the end panics. `Push` is amortized constant time. `Insert` and `Remove` move the
values after the position, while `SwapRemove` puts the last value in the free place.

A list, a fixed array or a slice of numbers or texts also has `values.Sort()`, without a function that
compares. `values.Contains(value)` tells whether an element equals the value. `values.First()` and
`values.Last()` give an `Option` with a copy of the element, empty when there is none.

`Sort` works on every slice, a fixed array included. Values that compare equal keep their order. It
takes O(n log n) comparisons and a spare block as large as the values.

An array can move to another thread when its values can.

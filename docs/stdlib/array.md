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

An index past the end panics. `Push` is amortized constant time. `Insert` and `Remove` move the
values after the position, while `SwapRemove` puts the last value in the free place.

`Sort` works on every slice, a fixed array included. Values that compare equal keep their order. It
takes O(n log n) comparisons and a spare block as large as the values.

An array can move to another thread when its values can.

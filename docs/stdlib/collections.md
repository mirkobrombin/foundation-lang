# `std.collections`

`List<T>` keeps values with the newest one first:

```foundation
fn NewList<T>() own List<T>
fn Len(self) i32
fn IsEmpty(self) bool
fn PushFront(&self, $value T) void
fn PopFront(&self) Option<T>
fn Clear(&self) void
```

`PushFront` and `PopFront` take constant time, seen over many calls. `Clear` is linear in the number
of elements. The values lie in one block that grows, and any type can be a value, also one that only
moves. `PopFront` returns `.None` for an empty list.

`Sort($list, compare)` consumes a list and returns it in ascending comparator order. Entries that
compare equal stay in their original order. Sorting takes O(n log n) comparisons and a spare block as
large as the values.

`Queue<T>` gives its values back in the order of their arrival:

```foundation
fn NewQueue<T>() own Queue<T>
fn Len(self) i32
fn IsEmpty(self) bool
fn Enqueue(&self, $value T) void
fn Dequeue(&self) Option<T>
fn Clear(&self) void
```

`Enqueue` transfers its value into the queue. `Dequeue` transfers the oldest value back to the
caller and returns `.None` when empty. The values lie in one block that grows and that is used from
its start again when they reach its end, so both take constant time, seen over many calls.

Use [`std.array`](array.md) for indexed access and [`std.map`](map.md) for access by key.

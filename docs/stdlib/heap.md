# `std.heap`

`std.heap` gives values back in the order of their priority, the lowest first. Values with the same
priority come out in the order in which they were added.

```foundation
import std.heap

var queue = heap.New<String>()
discard queue.Push("later", 9)
const ticket = queue.Push("sooner", 5)
discard queue.Change(ticket, 1)
const first = queue.Pop() else { return }
print(first)
```

```foundation
struct Ticket

struct Heap<T> {
    fn Len(self) usize
    fn IsEmpty(self) bool
    fn Push(&self, $value T, priority i64) Ticket
    fn Pop(&self) Option<T>
    fn Peek(self, visit fn(T, i64) void) bool
    fn Has(self, ticket Ticket) bool
    fn Remove(&self, ticket Ticket) Option<T>
    fn Change(&self, ticket Ticket, priority i64) bool
    fn Clear(&self) void
}

fn New<T>() Heap<T>
```

`Push` returns a ticket. With it `Change` moves a value and `Remove` takes it out, wherever it is. A
ticket stays without effect after its value has left, even when the memory is used again. `Push`,
`Pop`, `Change` and `Remove` take time with the logarithm of the size.

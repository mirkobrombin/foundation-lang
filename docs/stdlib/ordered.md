# `std.ordered`

`std.ordered` has a map that keeps its keys in order. Use `std.map` when the order does not matter,
because it is faster.

```foundation
import std.format
import std.ordered

var ages = ordered.NewText<i32>()
discard ages.Set("Ugo", 40)
discard ages.Set("Ada", 36)
ages.Each(fn(name String, age i32) void { print(name + " " + format.I32(age)) })
```

```foundation
struct Map<K, V> {
    fn Len(self) usize
    fn IsEmpty(self) bool
    fn Has(self, key K) bool
    fn Set(&self, $key K, $value V) Option<V>
    fn Visit(self, key K, visit fn(V) void) bool
    fn Edit(&self, key K, change fn(&V) void) bool
    fn Get(self, key K, copy fn(V) V) Option<V>
    fn Remove(&self, key K) Option<V>
    fn RemoveAt(&self, position usize) Option<V>
    fn Rank(self, key K) usize
    fn VisitAt(self, position usize, visit fn(K, V) void) bool
    fn First(self, visit fn(K, V) void) bool
    fn Last(self, visit fn(K, V) void) bool
    fn Floor(self, key K, visit fn(K, V) void) bool
    fn Ceiling(self, key K, visit fn(K, V) void) bool
    fn Each(self, visit fn(K, V) void) void
    fn EachPart(self, from usize, end usize, visit fn(K, V) void) void
    fn EachBetween(self, from K, end K, visit fn(K, V) void) void
    fn Clear(&self) void
}

fn New<K, V>($compare transferable fn(K, K) i32) Map<K, V>
fn NewText<V>() Map<String, V>
fn NewNumbers<V>() Map<i64, V>
```

A map can also be reached by position: `Rank` gives the position of a key, or the one that it would
get, and `VisitAt` lends the entry there. `Floor` lends the last entry that is not above a key and
`Ceiling` the first that is not below it. `EachBetween` leaves its end out.

`New` takes a comparison that returns a negative number, zero, or a positive number. Every operation
takes time with the logarithm of the size.

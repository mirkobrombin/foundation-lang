# `std.map`

`std.map.Map<K, V>` finds values by key. Keys and values can have any type.

```foundation
import std.map

var counts = map.NewText<i32>()
const at = counts.Place("red", 0)
counts[at] += 1

counts.Each(fn(word String, count i32) void { print(word) })
```

A position gives access to the value without a copy and without a callback. `Find` returns the
position of a key, and `Place` adds the key when it is missing. A position stays valid until a
removal. The values work as an array does: `counts[at]`, `len(counts)`, and `for count in counts`.

The public surface is:

```foundation
fn NewText<V>() Map<String, V>
fn New<K, V>($rule Keys<K>) Map<K, V>
fn Len(self) usize
fn IsEmpty(self) bool
fn Has(self, key K) bool
fn Find(self, key K) Option<usize>
fn Place(&self, $key K, $value V) usize
fn Set(&self, $key K, $value V) Option<V>
fn Get(self, key K, copy fn(V) V) Option<V>
fn Remove(&self, key K) Option<V>
fn Each(self, visit fn(K, V) void) void
fn KeyAt(self, at usize, visit fn(K) void) void
fn Reserve(&self, more usize) void
fn Clear(&self) void
```

Entries keep the order in which they were added. `Remove` puts the last entry in the free place.

## Keys

`map.Text()`, `map.Words()`, and `map.Numbers()` are the rules for `String`, `u64`, and `i64` keys.
Another type needs a hash and a test for equal keys. Keys that are the same must have the same hash:

```foundation
struct cell {
    column i64
    name String
}

fn hashCell(value cell, seed map.Seed) u64 {
    map.HashWord(map.HashText(value.name, seed) ^ map.HashNumber(value.column, seed), seed)
}

fn sameCell(left cell, right cell) bool {
    left.column == right.column && left.name == right.name
}

var cells = map.New<cell, i32>(map.Rule<cell>(hashCell, sameCell))
```

Each process draws a seed at random, so that input from outside cannot be chosen to make a map slow.
The hash of a text is SipHash-1-3 with that seed. A number is hidden with a secret word of the seed and
multiplied by a constant, and both halves of the product are joined, so which numbers meet depends on
the secret. A freestanding program has no source of random numbers and uses a fixed seed.

A map can move to another thread when its keys and values can. Use `std.safemap` to share one.

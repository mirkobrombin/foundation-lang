# `std.random`

`std.random` draws random numbers for games, tests and simulations. The same seed gives the same
whole numbers on every system.

```foundation
import std.format
import std.random

var source = random.New(7)
var cards = [1, 2, 3, 4, 5]
random.Shuffle(&source, &cards)
print(format.Bool(source.Below(6) < 6))
```

```foundation
struct Random {
    fn Next(&self) u64
    fn Fork(&self) Random
    fn Below(&self, limit u64) u64
    fn Between(&self, first i64, last i64) i64
    fn Float(&self) f64
    fn Chance(&self, chance f64) bool
    fn Normal(&self, mean f64, deviation f64) f64
    fn Exponential(&self, rate f64) f64
    fn Poisson(&self, mean f64) u64
    fn Sample(&self, count usize, limit u64) array.Array<u64>
    fn Weighted(&self, weights [f64]) usize
}

fn Shuffle<T>(&source Random, &values [T]) void
fn New(seed u64) Random
fn FromSystem() Result<Random, String>
```

Do not use this module for keys, passwords or tokens: whoever sees some numbers can compute the
others. Take those from `bytes.Random`.

`FromSystem` draws the seed from the system. `Fork` gives a second source for work done side by
side. `Below` and `Between` give every number the same chance. `Sample` draws different numbers
without memory for the whole range.

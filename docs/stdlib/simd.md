# `std.simd`

`std.simd` handles several numbers as one value. `Vector<T, N>` holds `N` numbers of the type `T`:

- `T` is `u8`, `i8`, `u16`, `i16`, `u32`, `i32`, `u64`, `i64`, `f32` or `f64`.
- `N` is 2, 4, 8, 16, 32 or 64.

Each number is a lane. Lane 0 is the first element. A comparison gives a mask: a vector with as many
lanes, whose type is the integer with a sign of the same size. The mask of `Vector<u8, 16>` is
`Vector<i8, 16>`, the one of `Vector<f64, 4>` is `Vector<i64, 4>`.

```foundation
import std.simd

// Counts the line feeds of a text.
fn Lines(text [u8]) usize {
    const feed = Vector<u8, 16>.Splat(10)
    var count usize = 0
    var at usize = 0
    while at + 16 <= len(text) {
        count += Vector<u8, 16>.Read(text, at).Equal(feed).Count()
        at += 16
    }
    while at < len(text) {
        if text[at] == 10 { count += 1 }
        at += 1
    }
    count
}
```

`M` stands for the type of the elements of the mask. The complete surface is:

```foundation
methods Vector<T, N> {
    fn Splat(value T) Vector<T, N>
    fn FromArray(values [N]T) Vector<T, N>
    fn ToArray(self) [N]T
    fn Read(values [T], at usize) Vector<T, N>
    fn Write(self, &values [T], at usize) void
    fn Load(source *const T) Vector<T, N>
    fn Store(self, target *T) void
    fn Select(mask Vector<M, N>, chosen Vector<T, N>, other Vector<T, N>) Vector<T, N>
    fn SelectedFirst(self, mask Vector<M, N>) Vector<T, N>
    fn Min(self, other Vector<T, N>) Vector<T, N>
    fn Max(self, other Vector<T, N>) Vector<T, N>
    fn Add(self, other Vector<T, N>) Vector<T, N>
    fn Subtract(self, other Vector<T, N>) Vector<T, N>
    fn Multiply(self, other Vector<T, N>) Vector<T, N>
    fn Equal(self, other Vector<T, N>) Vector<M, N>
    fn NotEqual(self, other Vector<T, N>) Vector<M, N>
    fn Less(self, other Vector<T, N>) Vector<M, N>
    fn LessEqual(self, other Vector<T, N>) Vector<M, N>
    fn Greater(self, other Vector<T, N>) Vector<M, N>
    fn GreaterEqual(self, other Vector<T, N>) Vector<M, N>
}
```

Vectors of up to 16 lanes also have these, with one argument for each lane. For four lanes:

```foundation
methods Vector<T, 4> {
    fn Of(a T, b T, c T, d T) Vector<T, 4>
    fn Shuffle(
        self, other Vector<T, 4>, first usize, second usize, third usize, fourth usize
    ) Vector<T, 4>
}
```

Vectors of integers:

```foundation
methods Vector<T, N> {
    fn And(self, other Vector<T, N>) Vector<T, N>
    fn Or(self, other Vector<T, N>) Vector<T, N>
    fn Xor(self, other Vector<T, N>) Vector<T, N>
}
```

Vectors of integers with a sign, which are the masks. `Bits` gives a `u64` with 64 lanes:

```foundation
methods Vector<M, N> {
    fn Bits(self) u32
    fn Any(self) bool
    fn All(self) bool
    fn Count(self) usize
    fn First(self) usize
}
```

Vectors of floats. `ToI64` needs `f64`:

```foundation
methods Vector<T, N> {
    fn Divide(self, other Vector<T, N>) Vector<T, N>
    fn Sqrt(self) Vector<T, N>
    fn Truncate(self) Vector<T, N>
    fn ToI64(self) Vector<i64, N>
}
```

Functions without `self` are called on the type, as in `Vector<f64, 4>.Splat(1.0)`. The name
`Vector` is written without an alias, in files that import `std.simd`. `FDN2541` rejects other
element types and numbers of lanes.

## Meanings

- Every operation works lane by lane. Floats round in each lane on its own. Nothing is fused.
- `Add`, `Subtract` and `Multiply` of integers keep the lowest bits of a result that does not fit.
  They do not panic.
- Comparisons are ordered. With a NaN all of them are false, except `NotEqual`, which is true.
- `Min` is `a if a < b else b` and `Max` is `a if a > b else b`, with `self` as `a`. For a NaN or
  two zeros both give `b`.
- A comparison gives -1 for true and 0 for false in each lane.
- A lane of a mask is selected when it is negative. `Select` takes that lane from `chosen`.
- `Bits` puts lane 0 in bit 0. `Count` counts the selected lanes. `First` is the first selected
  lane, or the number of lanes when there is none.
- `SelectedFirst(mask)` gives the selected lanes first, then the others, both in their old order.
- `Read(values, at)` takes the elements from the index `at` on, and `Write` puts them there. Both
  panic when the slice ends before the last lane.
- Each index of `Shuffle` picks a lane: those below the number of lanes from `self`, the next ones
  from `other`. A larger literal is a compile-time error (`FDN2541`). A larger computed index
  panics.
- `ToI64` drops the fraction. It panics when a lane is NaN or when the result lies outside `i32`,
  because that is the range of the conversion instruction of processors with 256-bit vectors but
  without AVX-512.

## Targets

`Sqrt`, `Truncate`, `ToI64`, `Load`, `Store`, `Read` and `Write` need a native target. `std.simd` is
not part of the `freestanding` set.

`Load` and `Store` are `unsafe` for the caller. The pointer must cover all lanes and needs no
alignment.

Every shape gives the same answers on every target. In memory a vector is the array of its lanes.

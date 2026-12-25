# `std.simd`

`std.simd` handles four `f64` or four `i64` as one value. `F64x4` holds the numbers and `I64x4`
holds integers and the masks that comparisons give. Lane 0 is the first element.

```foundation
import std.simd

// Sets one bit for each of the four points that lies within reach of the origin.
fn Near(x [4]f64, y [4]f64, reach f64) u32 {
    const across = simd.F64x4.FromArray(x)
    const down = simd.F64x4.FromArray(y)
    const square = across.Multiply(across).Add(down.Multiply(down))
    square.LessEqual(simd.F64x4.Splat(reach * reach)).Bits()
}
```

The complete surface is:

```foundation
methods F64x4 {
    fn Splat(value f64) F64x4
    fn Of(a f64, b f64, c f64, d f64) F64x4
    fn FromArray(values [4]f64) F64x4
    fn Load(source *const f64) F64x4
    fn Store(self, target *f64) void
    fn ToArray(self) [4]f64
    fn Select(mask I64x4, chosen F64x4, other F64x4) F64x4
    fn Add(self, other F64x4) F64x4
    fn Subtract(self, other F64x4) F64x4
    fn Multiply(self, other F64x4) F64x4
    fn Divide(self, other F64x4) F64x4
    fn Sqrt(self) F64x4
    fn Min(self, other F64x4) F64x4
    fn Max(self, other F64x4) F64x4
    fn Truncate(self) F64x4
    fn Equal(self, other F64x4) I64x4
    fn NotEqual(self, other F64x4) I64x4
    fn Less(self, other F64x4) I64x4
    fn LessEqual(self, other F64x4) I64x4
    fn Greater(self, other F64x4) I64x4
    fn GreaterEqual(self, other F64x4) I64x4
    fn ToI64(self) I64x4
    fn Shuffle(self, other F64x4, first usize, second usize, third usize, fourth usize) F64x4
}

methods I64x4 {
    fn Splat(value i64) I64x4
    fn Of(a i64, b i64, c i64, d i64) I64x4
    fn FromArray(values [4]i64) I64x4
    fn Load(source *const i64) I64x4
    fn Store(self, target *i64) void
    fn ToArray(self) [4]i64
    fn Select(mask I64x4, chosen I64x4, other I64x4) I64x4
    fn And(self, other I64x4) I64x4
    fn Or(self, other I64x4) I64x4
    fn Xor(self, other I64x4) I64x4
    fn Bits(self) u32
    fn Any(self) bool
    fn All(self) bool
    fn Count(self) usize
    fn First(self) usize
    fn SelectedFirst(self, mask I64x4) I64x4
    fn Shuffle(self, other I64x4, first usize, second usize, third usize, fourth usize) I64x4
}
```

Functions without `self` are called on the type, as in `simd.F64x4.Splat(1.0)`.

## Meanings

- Every operation works lane by lane and each lane rounds on its own. Nothing is fused.
- Comparisons are ordered. With a NaN all of them are false, except `NotEqual`, which is true.
- `Min` is `a if a < b else b` and `Max` is `a if a > b else b`, with `self` as `a`. For a NaN or
  two zeros both give `b`.
- A comparison gives -1 for true and 0 for false in each lane.
- A lane of a mask is selected when it is negative. `Select` takes that lane from `chosen`.
- `Bits` puts lane 0 in bit 0. `Count` counts the selected lanes. `First` is the first selected
  lane, or 4 when there is none.
- `SelectedFirst(mask)` gives the selected lanes first, then the others, both in their old order.
- Each index of `Shuffle` picks a lane: 0 to 3 from `self`, 4 to 7 from `other`. A larger index
  panics.
- `ToI64` drops the fraction. It panics when a lane is NaN or when the result lies outside `i32`,
  because that is the range of the conversion instruction of processors with 256-bit vectors but
  without AVX-512.

## Targets

`Sqrt`, `Truncate`, `ToI64`, `Load` and `Store` need a native target. `Sqrt`, `Truncate` and
`ToI64` call the C library, and `Load` and `Store` copy raw memory. `std.simd` is not part of the
`freestanding` set.

`Load` and `Store` are `unsafe` for the caller. The pointer must cover four numbers and needs no
alignment.

The package is ordinary Foundation code. With `--cpu x86-64-v3`, Forge keeps a value in one 256-bit
register and writes most functions as a few instructions, with the same answers. `FromArray`,
`Count`, `First` and `SelectedFirst` still handle the lanes one by one, and so does a `Shuffle`,
unless its indexes are constants that pick two whole halves, as in `0, 1, 4, 5`, or one lane of
each pair of `self` and `other` in turn, as in `0, 4, 2, 6`. `ToI64` does so only when a lane is at
the lowest `i32` or does not fit.

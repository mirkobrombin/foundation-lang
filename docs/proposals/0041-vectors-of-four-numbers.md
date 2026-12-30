# 0041: Vectors of four numbers

Status: accepted

## User problem

Proposal 0026 accepts `std.simd` with a `Vector<T, N>` for every machine numeric type and six
widths. No part of it exists yet, so loops over positions, distances, and ranges still leave
Foundation for C when they need four numbers at a time. These loops use two element types and one
width. They also need operations that 0026 does not name, such as reading a mask as bits.

This proposal implements that part of 0026. It states what the operations return in the cases that
0026 leaves open, what it adds, and what is still missing.

## Design

### Two types

`Vector<f64, 4>` holds four numbers. `Vector<i64, 4>` holds four integers. It is also the mask that
a comparison returns.

```foundation
import std.simd

// Sets one bit for each of the four points that lies within reach of the origin.
fn Near(x Vector<f64, 4>, y Vector<f64, 4>, reach f64) u32 {
    const square = x.Multiply(x).Add(y.Multiply(y))
    square.LessEqual(Vector<f64, 4>.Splat(reach * reach)).Bits()
}
```

The compiler knows the name `Vector`, so it is written without an alias, like `Option`. It has this
meaning only in a file that imports `std.simd`. A file that passes values on without writing their
type needs no import. A type parameter `Vector` and a declaration `Vector` of the same package come
first. Such a package cannot write the vectors of `std.simd`.

A vector stands wherever a type stands: in bindings, parameters, results, fields, arrays, slices,
payloads, function types, and type arguments. It copies like the numbers in it. It has no fields
that programs can name, no literal, and no operators.

```foundation
Vector<f32, 4>                    // rejected: element type
Vector<f64, 8>                    // rejected: width
Vector<T, 4>                      // rejected: type parameter
simd.Vector<f64, 4>               // rejected: written without the alias
value.Shuffle(value, 0, 1, 2, 8)  // rejected: a literal index above 7
```

### An integer as type argument

Only `Vector` takes an integer between the angles. In an expression, `Vector<f64, 4>` is a type when
`.` follows it, or when it is itself a type argument. These calls keep their meaning:

```foundation
f(a < b, 4 > (c))          // two comparisons
f(Vector < b, 4 > (c))     // two comparisons
f(p < q, r < s, 4 >> (t))  // two comparisons and a shift
```

One call changes, and only where a variable has the name `Vector`. `f(a < c, Vector < b, 4 >> (d))`
passed two comparisons and a shift. It now reads as a call of `a<c, Vector<b, 4>>` and is rejected.
Parentheses around a comparison bring the old meaning back, as for `a < b > (c)`.

### Operations

Every operation works lane by lane. Lane 0 is the first element.

- `Splat` puts one value in every lane, `Of` takes four values, and `FromArray` and `ToArray`
  convert a `[4]f64` or a `[4]i64`.
- `Load` and `Store` copy four elements behind a raw pointer. They are `unsafe` for the caller. The
  pointer needs no alignment.
- `Add`, `Subtract`, `Multiply`, `Divide`, and `Sqrt` give the IEEE result, each lane rounded on its
  own. Nothing is fused.
- `Min` is `a if a < b else b` and `Max` is `a if a > b else b`, with `self` as `a`. For a NaN and
  for two zeros both give `b`.
- `Truncate` drops the fraction. It keeps a NaN, an infinity, and the sign of a zero.
- `Equal`, `Less`, `LessEqual`, `Greater`, and `GreaterEqual` give -1 for true and 0 for false. With
  a NaN they are false. Both zeros are equal. `NotEqual` is the opposite of `Equal`.
- `And`, `Or`, and `Xor` combine the bits of `i64` lanes.
- A lane of a mask is selected when it is negative. `Select(mask, chosen, other)` takes the selected
  lanes from `chosen` and the rest from `other`.
- `Bits` sets one bit for each selected lane, lane 0 in the lowest. `Any`, `All`, and `Count` ask
  about the selected lanes. `First` is the first of them, or 4.
- `SelectedFirst(mask)` gives the selected lanes, then the others, both in their old order.
- `Shuffle(other, i, j, k, l)` takes a lane for each index: 0 to 3 from `self`, 4 to 7 from `other`.
- `ToI64` drops the fraction. It panics for a NaN and for a result outside `i32`, the range of the
  conversion that x86-64 has for four numbers below AVX-512.

The sign and the payload of a NaN that an operation computes are not specified.

### Differences from 0026

These parts of 0026 are still missing:

- the other element types and widths;
- construction from a slice and storing to a slice, with a bounds check;
- integer arithmetic and integer comparisons;
- `Sum`, `Product`, `ReduceMin`, `ReduceMax`, and `FusedMultiplyAdd`;
- conversions other than `ToI64`;
- LLVM vector types and the vector extensions of C.

`Of`, `Load`, `Store`, `Truncate`, `Bits`, `Any`, `All`, `Count`, `First`, and `SelectedFirst` are
additions to 0026. There is no `AndNot`: `Select` with a zero vector does the same for a mask.

0026 rejects an index of `Shuffle` that is not constant. This proposal allows one, because `Shuffle`
is an ordinary function, and panics when it is above 7.

### Backends

`std.simd` is ordinary Foundation code over four scalars. Backends compile it without any change,
and the answers are the same everywhere. On x86-64 with AVX2, Forge keeps a vector in one 256-bit
register and writes most operations as a few instructions. Without `--cpu x86-64-v3` (0015) the
program asks the processor. That changes the speed and nothing else.

`Sqrt`, `Truncate`, `ToI64`, `Load`, and `Store` need a native target. The `freestanding` set does
not contain `std.simd`, because the first three call the C library.

## Compatibility

Additive, except for the one call above that needs a variable with the name `Vector`. The name is
not reserved, so packages that declare it keep compiling, also when they import `std.simd`. An
integer between the angles of a type list was a syntax error. A later step towards 0026 can accept
more types without a change to programs that use these two.

## Diagnostics

- `FDN2541`: a `Vector` with anything but `f64` or `i64` and the width 4, or a literal index of
  `Shuffle` above 7. The code is the one that 0026 reserves.
- `FDN3009`: a `Vector` with a width in a file that does not import `std.simd`, or one written
  behind the alias of `std.simd`.
- `FDN1063` stays the answer to an integer between the angles of any other type, also of a declared
  `Vector`.

## Implementation

- The self-hosted parser takes the integer after `Vector`, and the formatter shares its lookahead.
  Stage0 does not know the type.
- Linking a project replaces the written type by a private struct of `std.simd` with four fields.
  Later stages see that struct. Messages, documentation, and the language server print the written
  type. A debugger shows the struct.
- `foundationc imports` keeps an import that only a written `Vector` needs.
- `docs/language.md` and `docs/stdlib/simd.md` describe the types.

## Tests

- `vector-types` puts the type in every position and keeps the comparisons above, on every backend.
  `vector-declared` and `vector-function` declare their own `Vector` beside the import, and the
  project `vectors` passes values between packages.
- Rejected fixtures cover each line of the diagnostics with its exact text.
- `vectors`, `vectorlife`, and `vectorpanic` compare every operation with scalar code, also for NaN,
  both zeros, and infinities, on the C and LLVM backends and on Forge with and without
  `--cpu x86-64-v3`.
- Formatter, import, and language server tests read the type back.

## Alternatives

- A type kind in the compiler, as 0026 describes. It is the way to LLVM vector types, but every
  stage and backend must learn it before the first program runs, and many of them have a default
  case that would treat it wrongly without a message. A struct works on every backend today.
- `simd.F64x4` and `simd.I64x4` as public types. They need no integer argument, but they would stay
  as a second spelling once more of 0026 exists.
- `simd.Vector<f64, 4>`. It looks like a declaration of `std.simd`, and a package cannot declare a
  type with an integer argument. 0026 writes the name without an alias.
- An integer after any type name. No other type has a use for it, and `f(p < q, r < s, 4 >> (t))`
  would change its meaning.

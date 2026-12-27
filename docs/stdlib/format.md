# `std.format`

`std.format` converts primitive values to owned Strings.

```foundation
fn Bool(value bool) String
fn I8(value i8) String
fn I16(value i16) String
fn I32(value i32) String
fn I64(value i64) String
fn Isize(value isize) String
fn U8(value u8) String
fn U16(value u16) String
fn U32(value u32) String
fn U64(value u64) String
fn Usize(value usize) String
fn F32(value f32) String
fn F64(value f64) String
fn U64Base(value u64, base u32) String
fn Fixed(value f64, decimals u32) String
fn General(value f64, digits u32) String
fn Shortest(value f64) String
```

Integer output is decimal, locale-independent, and covers the complete primitive range. Floating
output uses 9 significant digits for `f32` and 17 for `f64`, enough to recover the original binary
value. It uses `.` regardless of the process locale and spells special values `NaN`, `Infinity`, and
`-Infinity`.

`U64Base` writes a base from 2 to 36 with small letters. `Fixed` keeps a number of digits after the
point, and `General` a number of significant digits without trailing zeros. `Shortest` writes the
fewest digits that read back as the same number, so 0.1 gives `0.1`.

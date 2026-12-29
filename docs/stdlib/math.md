# `std.math`

`std.math` has the mathematical functions on `f64`, with `Min`, `Max` and `Clamp` for every type of
number.

```foundation
import std.format
import std.math

print(format.Fixed(math.Hypot(3.0, 4.0), 1))
print(format.I64(math.ToI64(math.Round(2.5))))
```

```foundation
fn Pi() f64
fn Tau() f64
fn E() f64
fn Radians(degrees f64) f64
fn Degrees(radians f64) f64
fn Abs(value f64) f64
fn Min<T generic.Number>($left T, $right T) T
fn Max<T generic.Number>($left T, $right T) T
fn Clamp<T generic.Number>($value T, $low T, $high T) T
fn Round(value f64) f64
fn Floor(value f64) f64
fn Ceil(value f64) f64
fn Trunc(value f64) f64
fn Sqrt(value f64) f64
fn Exp(value f64) f64
fn Log(value f64) f64
fn ToI64(value f64) i64
fn FromI64(value i64) f64
fn FromU64(value u64) f64
fn Bits(value f64) u64
fn FromBits(bits u64) f64
fn IsNaN(value f64) bool
fn IsFinite(value f64) bool
fn Sin(value f64) f64
fn Cos(value f64) f64
fn Tan(value f64) f64
fn Asin(value f64) f64
fn Acos(value f64) f64
fn Atan(value f64) f64
fn Sinh(value f64) f64
fn Cosh(value f64) f64
fn Tanh(value f64) f64
fn Asinh(value f64) f64
fn Acosh(value f64) f64
fn Atanh(value f64) f64
fn Exp2(value f64) f64
fn ExpM1(value f64) f64
fn Log2(value f64) f64
fn Log10(value f64) f64
fn Log1P(value f64) f64
fn Cbrt(value f64) f64
fn Gamma(value f64) f64
fn LogGamma(value f64) f64
fn Erf(value f64) f64
fn Erfc(value f64) f64
fn Atan2(y f64, x f64) f64
fn Pow(base f64, power f64) f64
fn Hypot(left f64, right f64) f64
fn Mod(value f64, by f64) f64
fn Next(value f64, towards f64) f64
fn MulAdd(left f64, right f64, add f64) f64
```

`Min` and `Max` accept two or more numbers of one type, as in `math.Min(a, b, c)`, and `Clamp` keeps a
number between two bounds.

Angles are in radians. A result outside the domain is not a number, as in `Sqrt(-1.0)`, and `IsNaN`
finds it. `Round` sends a half away from zero.

`ToI64` drops what follows the point and stays at the nearest number that fits. `FromI64` and
`FromU64` are exact up to 2 to the 53rd. `ExpM1` and `Log1P` keep their digits near zero, and
`MulAdd` rounds only once.

The last digit of the functions that the C library computes can differ between systems. `Sqrt`,
`Floor`, `Ceil`, `Trunc`, `Round`, `Abs`, `Mod`, `Next` and `MulAdd` are exact everywhere.

# `std.bits`

`std.bits` does arithmetic on 64-bit words that drops what does not fit, and moves and counts bits.
Plain `+` and `*` panic on overflow, which is what most programs want.

```foundation
import std.bits
import std.format

print(format.U64(bits.Add(18446744073709551615, 2)))
print(format.U64(bits.Left(1, 65)))
print(format.U64(bits.Ones(255)))
```

```foundation
struct Wide {
    High u64
    Low u64
}

struct Division {
    Quotient u64
    Rest u64
}

fn Add(left u64, right u64) u64
fn Sub(left u64, right u64) u64
fn Mul(left u64, right u64) u64
fn Add32(left u64, right u64) u64
fn Mul32(left u64, right u64) u64
fn MulWide(left u64, right u64) Wide
fn DivWide(high u64, low u64, by u64) Division
fn Left(value u64, by u64) u64
fn Right(value u64, by u64) u64
fn Left32(value u64, by u64) u64
fn Right32(value u64, by u64) u64
fn Ones(value u64) u64
fn LeadingZeros(value u64) u64
fn TrailingZeros(value u64) u64
fn Swap(value u64) u64
fn Reverse(value u64) u64
fn Log2(value u64) u64
```

`Add32`, `Mul32`, `Left32` and `Right32` work on the lowest 32 bits. `MulWide` returns the whole
product, and `DivWide` divides 128 bits by 64. `Left` and `Right` rotate. `LeadingZeros` and
`TrailingZeros` give 64 for zero. `Log2` is an estimate multiplied by 256.

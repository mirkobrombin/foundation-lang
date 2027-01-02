# `std.compiler`

`std.compiler` holds the attribute with which the standard library says what a function does, so
that a backend can write an instruction in place of a call:

```foundation
import std.compiler

@compiler.Operation(.Multiply)
fn Mul(left u64, right u64) u64 {
    const low = (left & 0xFFFFFFFF) * (right & 0xFFFFFFFF)
    const crossed = ((left >> 32) * (right & 0xFFFFFFFF) & 0xFFFFFFFF) +
        ((left & 0xFFFFFFFF) * (right >> 32) & 0xFFFFFFFF) + (low >> 32)
    ((crossed & 0xFFFFFFFF) << 32) | (low & 0xFFFFFFFF)
}
```

```foundation
enum Work {
    Add
    Subtract
    Multiply
    Divide
    And
    Or
    Xor
    Min
    Max
    Ones
    LeadingZeros
    TrailingZeros
    Swap
    Sqrt
    Magnitude
    Floor
    Ceiling
    Truncate
    Convert
    ToI64
    Equal
    NotEqual
    Less
    LessEqual
    Greater
    GreaterEqual
    Splat
    FromArray
    ToArray
    Load
    Store
    Select
    Shuffle
    SelectedFirst
    Bits
    Any
    All
    Count
    First
    HashWord
    SameBytes
    MultiplyHigh
}

attribute Operation(work Work) targets(fn, method)
```

A function still has a body, or names a C function. A backend without an instruction for the work
uses that one, so both must give the same results.

The signature says which numbers the work takes. A method of `Vector` does it for all lanes, and any
other function for one number of 64 bits. `Add`, `Subtract` and `Multiply` of integers wrap around.

A package that declares `sqrt`, `fabs`, `floor`, `ceil` or `trunc` of C itself, for one `f64`, gets the
same instructions without the attribute.

`FDN2553` rejects `Operation` in packages outside the standard library. `FDN2554` rejects a signature
that does not fit the work.

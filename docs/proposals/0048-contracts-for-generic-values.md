# 0048: Contracts for generic values and operations of lists

Status: accepted

## User problem

A generic function cannot compare or add its values. `math.Min` exists only for `f64`, and a
program writes its own for every other number. Sorting a list of numbers asks for a function that
compares two numbers.

## Design

`std.generic` has three contracts that the compiler knows. No type implements them:

```foundation
contract Equal {}
contract Copy {}
contract Number extends Equal, Copy {}
```

- `Equal` allows `==` and `!=`: numbers, `bool`, `String`, enums without payloads.
- `Copy` allows a value to be copied out of a list: numbers, `bool`, structs and arrays of them.
- `Number` also allows `<`, `<=`, `>`, `>=`, `+`, `-`, `*` and `/`. Overflow stops the program.

```foundation
fn largest<T generic.Number>(values [T], $start T) T {
    var best = start
    for value in values { if value > best { best = value } }
    best
}
```

A plain parameter of type `T` is still a borrow. A function that keeps the value takes it with `$`.

`math.Min`, `math.Max` and `math.Clamp` work for every type of number. `Min` and `Max` accept two
or more.

Arrays, slices, and lists of `std.array` get four operations. `values.Sort()` orders numbers or
texts. `values.Contains(value)` compares with `==`. `values.First()` and `values.Last()` give an
`Option` with a copy of the element. In a list of `f64`, values that are not numbers come last.

`std.bits` reads numbers from bytes, the lowest byte first, with `ReadU16`, `ReadU32`, `ReadU64`,
`ReadF32` and `ReadF64`. They panic when the data ends before the number does. `fs.ReadArraySync`
reads a whole file into a list of bytes.

Rejected:

```foundation
owners.Contains(owner)       // FDN2251, the type has no equality
math.Min("a", "b")           // FDN2251
fn low<T generic.Number>(value T) T { value % 2 } // FDN2011
```

## Compatibility

`math.Min`, `math.Max` and `math.Clamp` were functions on `f64`, and their calls keep their
meaning. A method that a type declares comes before an operation of the compiler. The ABI does not
change.

## Diagnostics

No code is new. `FDN2251` reports a type that does not fit a contract, and `FDN2011` an operation
that the contract does not allow.

## Implementation

The semantic analysis answers which types fit. Generic functions are compiled for each type, as
before. The operations are Foundation code in `std.sequence`, which the compiler calls. The reads
check the bounds once and then load the bytes in one instruction where the processor allows it.

## Tests

`tests/forms/generics.fn` and `lists.fn` run on every native backend. `tests/forms/panic` covers
overflow in a generic function and a read after the end. `tests/forms/reject` covers types that do
not fit.

## Alternatives

- Contracts with methods such as `Add` need an implementation for every number and turn an addition
  into a call that the reader has to look up.
- `First` and `Last` could lend the element. A result that lends has no place in the ownership
  rules.

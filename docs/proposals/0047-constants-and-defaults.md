# 0047: Package constants, default parameters and long numbers

Status: accepted

## User problem

A package cannot name a number that several functions use, so programs write a function without
parameters for it. A function with an option that few callers need asks all of them for a value.
`50000000` is hard to read.

## Design

A package may declare constants outside of its functions:

```foundation
const MostUsers = 10_000
const Limit u64 = 1 << 20
const Greeting = "hello"
```

The value is a number, a `bool`, a `String`, or a calculation with these and with other constants.
A calculation needs the type after the name. The order of the declarations does not matter. A
capital letter exports a constant, and another package reads it as `limits.MostUsers`.

A parameter may have a default, which the call evaluates when it leaves the parameter out:

```foundation
fn listen(host String = "localhost", port i32 = 8080) void {}

listen(port = 9000)
```

A default cannot name another parameter. A parameter marked with `&` has none.

An underscore between two digits separates them and does not change the number, as in `50_000_000`.

Rejected:

```foundation
const Now = time.Now()   // FDN1077
const First = Second + 1 // FDN1075, a calculation needs its type
const Odd = 1__0         // FDN0007
```

## Compatibility

All three forms were syntax errors, so no accepted program changes its meaning. A default belongs
to the source of a function and not to its ABI: a compiled caller contains the value that it
passed.

## Diagnostics

- `FDN0007`: an underscore does not stand between two digits.
- `FDN1074`, `FDN1075`, `FDN1076`: the name, the type, or the value of a constant is missing.
- `FDN1077`: the value is not a constant calculation.
- `FDN1245`: a parameter of this kind of function cannot have a default.
- `FDN1246`: a parameter with `&` cannot have a default.
- `FDN2258`: a constant needs its own value.
- `FDN2259`: a constant uses a name that is not a constant.
- `FDN2260`: a constant is called like a function.
- `FDN2261`: a calculation is too long.

## Implementation

The compiler calculates a constant and writes its value where the name stands, so it takes no
memory and needs no initialization. A call receives the expression of a missing default.

`foundationc documentation` lists constants under their own heading. The language server shows the
value of a constant and the default of a parameter, and finds and renames the places that use them.

## Tests

`tests/forms/constants.fn` and `parameters.fn` run on every native backend. `tests/forms/reject`
covers cycles, calls, overflow, missing types, and every place where a default is not allowed.

## Alternatives

- Package variables need an order of initialization and a rule for threads.
- Several functions with one name need rules to choose between them. A default needs none.

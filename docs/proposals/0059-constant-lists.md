# 0059: Lists as package constants

Status: accepted

## User problem

A package constant is one number, one `bool` or one `String`. A program with a fixed table, such as
the names of the months or the symbols of HTML, has to build it inside a function. The program then
fills the table again on every call, or keeps it in a value that every function has to receive.

## Design

A package constant may be a list. Its elements are constants of one type:

```foundation
const Months = ["January", "February", "March"]
const Primes [4]u16 = [2, 3, 5, 7]
```

An element may be a number, a `bool`, a `String`, or a value struct whose fields are the same:

```foundation
struct Symbol {
    Name String
    Code u32
}

const Symbols = [Symbol { Name = "amp" Code = 38 }, Symbol { Name = "euro" Code = 8364 }]
```

An element may also be the name of another constant, a list of the same kinds, or a calculation with
integers that the compiler can finish. `[value; N]` works here too.

The type is a fixed array, as for the same list inside a function. A program reads it with an index,
`len`, `for` and as a loan to a `[T]` parameter:

```foundation
fn main() i32 {
    for month in Months { print(month) }
    print(Months[0])
    0
}
```

An index outside of the list stops the program, as for every list. A capital letter exports the
constant.

Nobody can change a constant list. A program that needs to change one makes its own copy:

```foundation
var mine = Months
mine[0] = "Gennaio"
```

Rejected:

```foundation
Months[0] = "x"            // a constant does not change
const Empty = []           // the type is missing
const Mixed = [1, "two"]   // two types
const Now = [time.Now()]   // a call is not a constant
```

## Ownership

A constant list has no owner to release it. It lives as long as the program, functions borrow it, and
nothing can move out of it. The rules for borrowed values stay as they are.

## Compatibility

A list outside of a function is an error today, so no accepted program changes its meaning. The C ABI
does not change.

## Diagnostics

- `FDN1077`: an element is a call or another expression that no constant can hold.
- `FDN1075`: the list is empty, or starts with a name or a calculation, and its type is missing.
- `FDN2514`: the element has a kind that a list cannot hold yet, such as an enum value, or a
  calculation that the compiler cannot finish.
- `FDN2077` and `FDN2069`: the program assigns to an element or lends the list for a change. The
  message names the constant.

## Implementation

The elements are read-only data of the program, once for each constant, in the C, LLVM and Forge
backends, and only when the program uses it. The program does no work for them when it starts. In JavaScript the constant is one frozen
array. `foundationc documentation` and the language server show the type and the number of elements.

## Tests

The new cases run on every backend: numbers of every size, texts shorter and longer than 23 bytes,
structs, an index outside of the list, a loan to a function, a constant of another package. Rejected
cases cover the four examples above. One test checks that a program with a long list allocates
nothing for it.

## Alternatives

- A function that returns the list builds it again on every call.
- Package variables need an order of initialization and a rule for threads.
- One long `String` with all the values in it works today and is hard to read.

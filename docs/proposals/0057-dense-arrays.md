# 0057: Arrays that a program fills

Status: accepted

## User problem

Linux gives a program its memory in pages of 4 KB, and the first use of each page costs a visit to
the kernel. A program that writes tables of many megabytes can spend a third of its time there. Huge
pages of 2 MB remove that cost, but many systems give them only to programs that ask.

The runtime cannot ask for every table. One place in use takes the whole page around it, so a table
with few places in use, far from each other, can take its whole size. A program that uses 100 places
of a table of 64 MB takes 1.6 MB without huge pages and 65 MB with them. Only the program knows
which kind of table it makes.

## Design

`std.array` has a second function that makes an array with copies of a value:

```foundation
fn Dense<T>(count usize, $value T) Array<T>
```

It returns the same array as `Filled` and takes the same values. The name says that the program goes
on to write almost every place:

```foundation
var points = array.Dense<f64>(3000000, 0)
```

As with `Filled`, a value that does not copy panics:

```foundation
var names = array.Dense<String>(1000, "")
```

For a block of 4 MB or more, the runtime asks Linux for huge pages. The request is a hint. Where the
system refuses, where it has no huge pages, and on other systems, `Dense` does what `Filled` does.

An array that outgrows its block asks without a word from the program when the new one has 4 MB or
more, because a list that grows is written up to its end. New blocks, also those of `Filled` and the
first one of `Reserve`, do not ask.

`std.memory` has `FillDense` for the same request in unsafe code.

## Compatibility

Existing programs keep their meaning. Lists that grow to many megabytes get faster on systems that
give huge pages on request. The memory of such a list can be in use up to its whole room. After
`Push` and `Insert` that is about twice its length at most. A larger `Reserve`, or removed values,
leave more.

The runtime has one more function, `foundation_runtime_memory_fill_dense`. A program that calls
`Dense` needs a runtime that has it.

## Diagnostics

None. The panic of `Filled` for values that do not copy applies to `Dense` too.

## Implementation

The runtime, `std.memory`, and `std.array` with its documentation. The compiler lists the new
function among those that never panic.

## Tests

The runtime test reads from Linux which blocks have asked: new and zeroed ones have not, grown and
dense ones have, and a grown block stays one mapping that can move. The library test compares the
content of dense arrays of several sizes, and lets them grow.

## Alternatives

- Asking for every large block makes sparse tables slower and larger.
- A third parameter of `Filled` would break every call of it.
- A switch for the whole process cannot tell one table from another.
- Leaving it to the C library needs a variable in the environment of each user.

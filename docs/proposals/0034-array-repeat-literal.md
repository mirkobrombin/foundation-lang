# 0034: Repeat an element in an array literal

Status: accepted

## User problem

An array literal names every element. A table of 256 zeros takes 256 literals, and an expression
holds at most 1024 nodes (`FDN1029`), so an array of 2,000 numbers cannot be written at all.
Programs reach for a list, or for raw memory, where a fixed array is the right type.

## Design

`[value; count]` is an array of `count` elements that all equal `value`:

```foundation
var sums = [0.0; 2000]
const grid [3] [4]u8 = [[7; 4]; 3]
const heap = own [false; 1000000]
```

- `count` is an integer literal between 1 and 2147483647, as in the type `[N]T`.
- `value` is evaluated once, before the array is filled.
- The element type must copy. A `String`, an owner, or a type with a `drop` method does not.
- The expected element type applies to `value` as it does to the first listed element.
- The literal is a constant where a listed array of the same constants is one.

A semicolon has no other use. Outside brackets it stays an unexpected character (`FDN0001`).

Rejected:

```foundation
const names = ["a" + "b"; 3] // FDN2085
const none = [1; 0]          // FDN1086
const four [4]i32 = [1; 5]   // FDN2082
```

## Compatibility

No accepted program changes its meaning. The type of the literal is the existing `[N]T`, so the ABI
of packages and native libraries stays the same.

## Diagnostics

- `FDN1086`: the count is not an integer literal in range.
- `FDN2085`: the type of the repeated element does not copy.
- `FDN2082` also reports a count that differs from the expected length.

## Implementation

The lexer produces a semicolon only between brackets. The syntax tree and the lowered program keep
one element and a mark, so the size of a program does not follow the count. C, LLVM, Forge,
JavaScript, and Go source output fill the array from the first element. The formatter puts no space
before the semicolon. The LLVM backend copies arrays above 64 elements in memory instead of moving
them as one value, which it did not finish for large arrays.

## Tests

One program on every native backend covers a single evaluation, records, nested arrays, one
element, 90,000 elements in a local, and 1,000,000 on the heap. Rejected programs cover each
diagnostic and a semicolon that ends a statement.

## Alternatives

- A library function that fills an array needs the array to exist first, and generic code cannot
  name a length.
- Repeating a call for every element suits types that do not copy, but hides how often it runs. A
  loop says it.

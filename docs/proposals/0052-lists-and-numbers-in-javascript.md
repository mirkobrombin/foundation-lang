# 0052: Lists and numbers in JavaScript modules

Status: accepted

## User problem

A module for the browser could not use `std.array` or `std.map`, write a number with decimals, or
read a number from a text. A value with a `drop` method could not be made inside the call that
lends it. Web programs worked around this with fixed arrays and their own parsers.

## Design

`foundationc emit-js` accepts the library modules `std.array`, `std.map`, `std.text`,
`std.format` and `std.parse`. The Foundation source of the lists and maps is the same as for native
targets. In JavaScript a block of memory is an array of cells, and a pointer is a cell in it. One
cell holds one value of any type, so inside the library `sizeOf<T>()` is 1.

Numbers follow the rules of the native runtime: the same digits, the same rounding, and the same
errors for a text that is not a number.

A `[T]` parameter and a `std.array` array cross the module boundary as JavaScript arrays. They are
copied and checked like the other aggregate values.

A temporary value that a call borrows is dropped when the outermost call ends.

An index is computed before the list is looked up when it can change the owner of the list, as in
`shelf.rows[shelf.next()]`. This is what native targets do.

A `match` or an `if` with statements in its arms becomes statements in JavaScript too, so a `return`,
`break` or `continue` inside of it is the one of JavaScript. One that is part of a larger expression
and has only values in its arms becomes a conditional expression.

A case of an enum in which no case holds a value is one object for the whole module. It is not
copied, and a comparison with a case without a value compares two numbers. Dropping a value visits
only the fields that have something to release.

A variable that another function changes is reached through an object of one class, so the engine
sees one shape for all of them.

## Compatibility

Modules that compiled before keep their exports. The runtime parts for numbers, texts and lists are
in the output only when the program uses them.

## Diagnostics

`FDN4150` still reports native C functions. It also reports `sizeOf`, `pointerCast`, `copyMemory`
and `setMemory` outside the library, because a program that counts bytes would get wrong results.

## Implementation

`js_number.fn`, `js_text.fn` and `js_memory.fn` hold the runtime parts and the table from the symbol
of a native function to the part that stands for it.

## Tests

The JavaScript test runs 26 more programs of the native test suite and compares their output. A
module with lists checks sorting, maps with thousands of keys, and values that cross the boundary.
`branch-values.fn` leaves loops and functions from inside a match, natively and in JavaScript.

## Alternatives

- A second version of the lists for JavaScript would have to follow every change of the library.
- Bytes in an `ArrayBuffer` cannot hold a String or a function of JavaScript.

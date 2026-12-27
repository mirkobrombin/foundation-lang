# 0035: Store any value in raw memory

Status: accepted

## User problem

`*T` names only machine scalars, C records, and pointers. A library cannot keep a `String`, an
owner, or a value of a type parameter in one block of memory, so a growable array of any type has to
be a tree or a list. Reading one element then follows several pointers.

## Design

Inside Foundation, `*T` names any type that a field can store. Two builtins move values between raw
memory and the rest of the program, only in `unsafe` (`FDN2213`):

- `moveInto(pointer, $value)` stores a value in memory that holds none. Nothing is dropped there.
- `moveFrom(pointer)` returns the value and leaves memory that holds none.

`*pointer` is a place. It can be read, lent, edited, and assigned, and an assignment drops the value
that was there. A value that does not copy leaves only through `moveFrom`.

`*T` in a C signature, a `@layout(c)` record, or a data symbol still names only types that C knows.

## Compatibility

No accepted program changes its meaning. A package that declares a function named `moveInto` or
`moveFrom` calls its own.

## Diagnostics

- `FDN2078`: a value that does not copy is moved out of `*pointer`.
- `FDN2214`: a C interface names a pointer to a type that C does not know.
- `FDN2507`: the pointer is not mutable or names no value.

## Tests

A growable array of texts, records, numbers, types with a `drop` method, and other arrays runs on
every native backend. Rejected programs cover a move out of a place, a call outside `unsafe`, a C
interface, and a value of another type.

## Alternatives

Copying bytes with `copyMemory` already moves a value, but the compiler cannot see it and would drop
the original too.

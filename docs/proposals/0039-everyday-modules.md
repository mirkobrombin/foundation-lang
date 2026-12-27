# Proposal 0039: everyday modules in the standard library

- Status: proposed
- Language impact: none
- Library impact: `std.buffer`, `std.bits`, `std.encoding`, `std.math`, `std.random`, `std.heap`,
  `std.ordered`, `std.date`, `std.uri`, `std.ip`, `std.sha2`, and `std.cstring`; new functions in
  `std.format`, `std.parse`, and `std.path`
- Affected subsystems: runtime, standard library, tests

## Problem

Square roots, dates, addresses, priority queues, and bytes that change need a package. Most
published packages depend on the same few helpers, so one program can hold several versions of them.

## Proposed solution

The helpers move into the standard library, one module for each subject. A program pays only for the
functions that it calls.

The modules use the names of `std.array` and `std.map`: `Len`, `IsEmpty`, `Push`, `Pop`, `Get`, `Set`,
`Remove`, and `Clear`. A wrong position panics, as an array index does. A read from data that comes
from outside returns an `Option` or a `Result`.

`std.math` calls the C library, so a compiler backend can put one instruction in place of the call.

## Not included

Time zones by name stay in a package, because their rules change more often than a release.

## Compatibility

The new modules use language 1, so every program can import them. The packages stay available.

## Tests

`tests/std` has one program for each module. They run on every native backend and compare the results
with reference data that other implementations produced.

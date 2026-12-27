# Proposal 0037: arrays and maps in the standard library

- Status: accepted
- Language impact: function fields of generic structs accept functions with small parameters
- Library impact: `std.array` and `std.map`
- Affected subsystems: compiler, runtime, standard library

## Problem

The standard library has linked lists and queues. A program that needs contiguous storage, access by
index, or access by key depends on a package, and each package solves memory, hashing, and access in
its own way.

## Proposed solution

`std.array.Array<T>` is a contiguous array that grows, and `std.array.Sort` sorts any slice and keeps
the order of equal values. `std.map.Map<K, V>` finds values by key.

Both are sequences, so `values[index]`, `len`, `for`, and loans to `[T]` work on them and no method
returns a loan. A map gives the position of a key, and the position reaches the value:

```foundation
const at = counts.Place("red", 0)
counts[at] += 1
```

## Hashing

A map takes a rule with a hash and a test for equal keys. The rule is a value and not a contract, so
one key type can have more than one. The hash is SipHash-1-3 with a seed for each process, because a
program often takes its keys from input that somebody else controls.

## Function fields

The field `same fn(K, K) bool` of `rule<u64>` has the type `fn(u64, u64) bool`, and a function
declared with that type is accepted. The compiler used to keep the parameters as borrows.

## Compatibility

Both modules are new. `std.collections` does not change.

## Tests

One program for each module runs on every native backend and with allocation checks. The hash has
fixed vectors. An array of values that cannot move to another thread is rejected as an argument that
must.

## Alternatives

- A contract for keys would need generic constraints on type parameters of structs.
- An unseeded hash is faster by a few instructions and lets input choose colliding keys.
- Methods that lend an element to a callback exist as `Each` and `KeyAt` where a loan has no position.

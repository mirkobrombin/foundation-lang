# 0049: Short strings inside the value

Status: accepted

## User problem

Every String that a program makes asks for memory, also one of three letters. A program that makes
many keys or words spends most of its time there.

## Design

A dynamic String of up to 23 bytes keeps its bytes inside the value. On a 32-bit target the limit
is 11 bytes. A longer one allocates as before. Programs cannot see which of the two they have.

A String takes three words instead of two: 24 bytes, or 12 on a 32-bit target. The last byte says
whether the bytes are inside and how many they are. Ownership does not change: a move takes the
value, a copy is explicit, and the last owner drops it.

## Compatibility

Source programs keep their meaning. `sizeOf<String>()` and the size of structs that contain a
String grow.

ABI 1 for C does not change. C code receives and returns an `fdn_string` with an address and a
length. For a String whose bytes are inside the value, the compiler passes a temporary
`fdn_string`. It lives until the call returns, or until the operation completes for an `@callback`
import.

A shared library that Foundation built with an earlier compiler has another layout for its own
Foundation interface. Its symbols have other names now, so loading it fails instead of reading
wrong memory. It has to be built again.

## Diagnostics

None.

## Implementation

The runtime header defines the layout. The C, LLVM and Forge backends, the wasm32 target, and the
runtime read and write it. The number that starts every symbol hash changes with the layout.

## Tests

The runtime test covers every length around the limit, moves, and embedded zero bytes. A program
passes short and long texts through each kind of C call on every native backend. The compiler
builds itself and gives the same bytes twice.

## Alternatives

- Two words with 15 bytes inside leave no room for the length of a long text on every target.
- Sharing the memory of equal texts needs a counter or a table, and with it a second way to own
  memory.

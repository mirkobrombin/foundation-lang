# Proposal 0038: common text operations

- Status: accepted
- Language impact: none
- Library impact: `std.text`, `std.split`, and `std.unicode`
- Affected subsystems: runtime, standard library

## Problem

Trimming, splitting, replacing, and changing case need a package or a loop over bytes in every
program. Most published packages depend on the same helper package for them.

## Proposed solution

`std.text` gains `FindFrom`, `Trim`, `Cut`, `Lower`, `Upper`, `Replace`, `Repeat`, `PadLeft`, and
`PadRight`. `std.split` holds the functions that return or take arrays.

`std.unicode` reads one character at a time, says what it is under Unicode 17.0, and quotes text for
messages and for JSON. Its tables stay out of programs that do not import it.

`std.text` and `std.split` are separate because the compiler imports `std.text` and is built by the previous
release, which does not know sequences.

## Compatibility

The new functions do not change existing ones. White space and letters are ASCII, as in
`std.text` today.

## Tests

One program covers empty inputs, separators at both ends, separators of more than one byte, and
offsets at the end, on every native backend.

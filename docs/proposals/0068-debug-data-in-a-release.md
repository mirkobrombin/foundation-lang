# 0068: Builds without debug data

Status: accepted

## User problem

LLVM and Forge describe the whole program for debuggers in every build. That description is between
a quarter and a half of the file. A program that is ready to be installed carries it to every
machine, and a package that strips it needs one more tool.

## Design

`build`, `build-library`, `run` and `test` take two options:

- `--release` leaves out the debug data and the symbol table.
- `--symbols` keeps both in a release.

```sh
foundationc build . -o app --release
foundationc build . -o app --release --symbols
```

Without `--release` a build keeps both, so a debugger works at once. `--symbols` alone changes
nothing. An option given twice is an error.

A panic prints the same message and the same trace with files and lines in all three. The compiler
keeps the places a trace needs in the program, apart from the debug data.

All checks stay in a release. Forge applies some optimizations in a release only: those that remove
or join variables which a debugger would show. `--symbols` keeps the variables and leaves these
optimizations out.

## Compatibility

New options only. The output without them stays the same.

## Diagnostics

None.

## Implementation

- Forge does not write the sections for debuggers. Its linker for Linux leaves out those of the
  runtime and of C inputs too, and the symbol table.
- LLVM emits no metadata for debuggers.
- Where the C compiler links, the linker gets `--strip-all`, or `-S` and `-x` on macOS. On Windows
  the program does not hold these tables.
- A static library has no debug data and keeps the names that a linker needs.
- The key of a kept build result includes the choice.
- The command `foundation build` passes both options on.

## Tests

Programs that panic in loops, closures, tasks and matches, built in the three ways with each
backend, with and without a cache. Output, exit status and trace must be equal. A release must have
none of the sections, and the other two must have them.

## Alternatives

- No debug data by default, and an option to get them. The first look at a crash in a debugger would
  then need another build.
- A second file with the debug data. It can come later and `--symbols` keeps its meaning.

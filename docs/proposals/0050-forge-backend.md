# 0050: Forge, a backend that writes machine code directly

Status: accepted

## User problem

LLVM makes fast programs but needs most of the build time. A developer who builds many times a day
waits for optimizations that the next edit throws away.

## Design

Forge is an optional backend inside the compiler. It turns FIR into machine code and writes the
object file itself, without LLVM and without a C compiler for the program's code. On Linux for
x86-64 a linker inside the compiler joins ordinary programs with the runtime and the C library. The
host C driver links everything else. LLVM stays the default, and the C backend stays.

A command selects it by name:

```text
foundationc build program.fn --backend forge -o program
foundationc test . --backend forge
foundationc build-library . --backend forge --kind shared --abi c -o build/library
foundationc emit-native program.fn -o program.o
```

A program has the same meaning with every backend. Forge keeps the checks for overflow, index,
division and shifts, and leaves one out only when it has proved that the check cannot fail. Panics,
exit codes and ownership are the same.

Forge writes for these systems:

| System | Processor | Object format |
| --- | --- | --- |
| Linux | x86-64, ARM64 | ELF |
| Windows | x86-64, ARM64 | COFF |
| macOS | ARM64 | Mach-O |

Any other target stops the command with a message that names the supported systems. The compiler
does not change to another backend on its own. For example, a Mac with an Intel processor is
refused:

```text
$ foundationc emit-native program.fn -o program.o --triple x86_64-apple-darwin
foundationc-selfhost: emit-native requires Linux or Windows on x86-64 or ARM64, or macOS on ARM64
```

On macOS Forge does not support shared Foundation packages (`--kind shared --abi fn`) or
`@section`. It refuses both with a message. On Windows no backend builds shared Foundation packages:

```text
$ foundationc build-library . --backend forge --kind shared --abi fn -o build/package
foundationc-selfhost: package shared libraries require an ELF target
```

`--cpu` names a processor level. Every target accepts `generic`, and x86-64 also accepts `x86-64`
and `x86-64-v3`. Forge has no single features.

`--backend native` is the older name of `--backend forge` and still works.

## Compatibility

Language 1 source does not change. Existing builds do not change either, because the default
backend stays the same.

Forge and LLVM share one binary interface for Foundation packages on Linux, so a program built with
one can load a shared package built with the other. ABI 1 for C is the same with all backends.

## Diagnostics

- `FDN8006`: `--cpu` names a processor that Forge does not know for the target.
- `FDN8007`: `--features` was passed to Forge.

An unsupported target, and what Forge refuses on macOS, are messages without a code, as for the
other backends.

## Implementation

The code generator is in the `native_*.fn` files of the self-hosted compiler. `target.fn` decides
in one place which systems and processors it supports and which object format each system has.
`build`, `run`, `test` and `build-library` take `--backend forge`, and `emit-native` always uses
Forge. Stage0 does not have it. For debuggers Forge writes DWARF 5 on Linux and macOS and CodeView on
Windows.

## Tests

- `compiler.emit.native-object` builds the programs of `tests/native` and checks what they print
  and the machine code of single rules. Other tests compare the output of a program built with C,
  LLVM and Forge.
- `compiler.build.forge-library` builds libraries. It also loads a package that Forge built from a
  program that LLVM built.
- One Linux job of the CI builds the compiler with Forge. `foundation_selfhost_verify` then checks
  that this compiler translates its own source to the same C, byte for byte, as the compiler that
  built it.
- `compiler.emit.native-macos` checks on every system except Windows that the objects for macOS are
  written and that Forge refuses what it does not support. On a Mac with Apple Silicon it also
  builds and runs programs.
- `compiler.emit.native-windows` checks on every system that the objects for Windows are written, with
  their unwind and debug sections. On Windows it also builds and runs programs. Two Windows jobs of the
  CI, for x86-64 and ARM64, build the compiler with Forge and run its tests.

## Alternatives

- LLVM without optimization still has to translate the whole program into its own form first.
- The C backend needs a C compiler for every build.
- Making Forge the default has to wait until it covers every target that LLVM covers.

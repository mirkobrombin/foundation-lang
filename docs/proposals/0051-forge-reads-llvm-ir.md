# 0051: Forge reads LLVM IR

Status: proposed

## User problem

Forge compiles Foundation programs only. A project that also has C code needs LLVM for that part,
so its build is as slow as LLVM is. It is also hard to compare the two: the same algorithm in two
languages gives each compiler another program.

## Design

`foundationc emit-native module.bc -o module.o` turns a module of LLVM IR into an object file with
Forge. The ending `.bc` selects the reader. The result links with any C compiler driver:

```sh
clang -O0 -Xclang -disable-O0-optnone -c -emit-llvm program.c -o program.bc
foundationc emit-native program.bc -o program.o
clang program.o -o program
```

The input is bitcode for Linux on x86-64, from LLVM 5 or later. The tests use the bitcode of
Clang 21. Debug information and summaries for link-time optimization are skipped. Text (`.ll`) is
not read. `llvm-as` turns it into bitcode.

The reader covers what Clang writes for C before it optimizes:

- integers up to 64 bits and of 128 bits, `float`, `double`, and `long double` with 80 bits
- records, arrays, unions, bit fields, thread-local variables, and storage of a size known only at
  run time
- calls with the C convention, also through pointers, with variable arguments and with records
- atomic operations of up to 64 bits, volatile access, `setjmp`, and computed `goto`
- aliases, weak and hidden symbols, sections with names for variables, and functions that run
  before and after `main`

Bitcode that Clang optimized works too as long as it holds no vectors and no intrinsic function that
the reader does not know. `-fno-vectorize -fno-slp-vectorize` keeps most vectors out.

A computation that LLVM leaves undefined, such as a signed overflow marked `nsw`, has no fixed
result here either. Everything else keeps the meaning of the LLVM language reference.

The compiler refuses what it does not know and names the reason and the function. It writes no
object then:

- vectors, and floats of 16 or 128 bits
- intrinsic functions that it does not know, by their name
- integers of other sizes above 64 bits
- atomic access to more than 64 bits by one instruction
- assembly
- exceptions of C++
- calling conventions other than that of C
- functions with a section of their own, and functions that the loader selects (`ifunc`)

Accepted, `twice.c`:

```c
int twice(int n) { return n * 2; }
```

Rejected, `nothing.c`:

```c
void nothing(void) { __asm__("nop"); }
```

```text
cannot compile nothing.bc: the function nothing needs assembly inside of a function
```

## Compatibility

Foundation source, packages and ABI 1 do not change. `emit-native` treated a path that ends in
`.bc` or `.ll` as a Foundation source before and failed. All other input takes the same way as
before and gives the same bytes. LLVM stays the default backend.

## Diagnostics

No language diagnostic changes. The command reports:

- `emit-native reads LLVM IR as bitcode: turn the text into it with llvm-as` for a path that ends
  in `.ll`
- `emit-native reads bitcode for x86-64 only` for another target
- `cannot compile <file>: <reason>` for a module that is damaged, for another system, or that uses
  something from the list above

## Implementation

The reader is part of the self-hosted compiler, in the files that start with `bitcode_`. It builds
the register units that Forge already takes, so all later steps are shared. Forge gains two kinds
of calls, one to a symbol of the module and one that stands for a short row of instructions, and
jumps through a table for a choice between many numbers. Only bitcode uses them so far.

The stage0 compiler, the runtime, the packages and the language server do not change.

## Tests

`compiler.emit.native-bitcode` compiles C programs with Clang to bitcode, and the bitcode with Clang
and with Forge. Both programs must print the same. The programs cover the conversions, numbers that
get wider, calls, records, jumps, threads and sections from the list above. The test also checks the
refusals and files that end too early.

The tests for native objects cover Foundation programs as before.

## Alternatives

- Reading the text form needs a parser for a syntax that LLVM does not keep stable. Bitcode of
  older versions stays readable by its own rules.
- Linking the libraries of LLVM would read every module, but Forge exists to work without them.
- A parser for C inside the compiler would be much larger, and Clang already does that work well.

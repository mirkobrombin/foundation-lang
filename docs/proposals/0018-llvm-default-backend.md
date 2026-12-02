# 0018: LLVM as the default backend, without C

Status: accepted

## User problem

The LLVM backend exists but loses to the C backend on real code. It calls a runtime function for
every checked arithmetic operation, enters and leaves every frame through runtime calls, and links
against a runtime compiled separately, which no optimizer ever sees together with the program. The
C backend, by contrast, lets the C compiler optimize generated code and runtime sources as one unit.
Building with LLVM still requires a system C compiler to compile the runtime and to link. Users who
choose LLVM get slower programs and still depend on a C toolchain.

## Design

### Runtime as bitcode

The SDK ships the runtime precompiled to LLVM bitcode, one archive per supported triple, produced
by the release build with the SDK's Clang:

```text
runtime/bitcode/<triple>/foundation-runtime.bc
```

`build`, `test`, and `build-library` link the program module with the runtime bitcode and run the
LTO pipeline on the combined module at the selected optimization level. Exported runtime
functions keep their ABI 1 definitions. Functions the program never reaches are removed. Code is
generated only after this step, so the runtime's checked arithmetic, string operations, and
allocation paths inline into the program as they do with the C backend today.

A triple without shipped bitcode compiles the runtime C sources once with the SDK's Clang into the
build cache, then proceeds the same way.

### Code generation

The LLVM backend emits what the C backend cannot express:

- **Checked arithmetic** uses `llvm.sadd.with.overflow` and the related intrinsics, with the
  failure branch marked cold. Division and shifts compare inline. No runtime call is emitted for
  arithmetic.
- **Ownership facts become LLVM attributes.**
  - An owned parameter, an exclusive `&` parameter, and an exclusive slice are `noalias`.
  - A read-only borrow is `readonly` and `noalias` when no exclusive alias can exist for the call.
  - An owner is `nonnull` and `dereferenceable` for its pointee size.
  - A loop over a slice carries the slice length as a range fact.
- **Frames and locations** follow 0016 and 0017.
- **Panic paths** are `cold` and `noreturn`, and every panic helper is `noinline`.
- **Strings and arrays** use `memcpy` and `memmove` intrinsics instead of runtime calls for
  copies.

### Debug information

With `--debug`, and by default for `build` without `--release`, the backend emits complete debug
information:
- DWARF 5 on Linux and macOS, CodeView on Windows;
- compile units per source file, subprograms with Foundation names;
- types for structs, enums with variant discriminants, arrays, slices, owners, and Strings;
- local variables and parameters with their scopes, and inlined-at chains.

Debuggers show Foundation types and source, not generated C.

### No C toolchain

With the LLVM backend:

- the runtime comes from bitcode;
- objects are written by LLVM;
- linking uses the SDK's `lld` (0015).

A system C compiler is needed only when a package declares `native_source`, which compiles real C
the package chose to carry. Under 0024 and 0025 that is never required to reach a library or the
kernel.

### Default

`build`, `test`, `run`, and `build-library` use LLVM unless `--backend c` is given. The default
changes only after the gate below passes. Until then the release notes state which benchmark still
favours C and by how much.

`emit-c`, `emit-c-header`, and `--backend c` remain supported for the whole of Language 1: they are
the way to produce C for platforms without LLVM and for C build systems.

### Gate

A benchmark suite is added under `tests/benchmarks/`. Each kernel runs as an executable and from
a shared library loaded with `dlopen`:

- an oscillator that computes one sample per iteration with checked integer and float arithmetic;
- conversion of 64-bit timestamps between clock domains with fixed-point scaling;
- fixed-point mixing of two sample buffers with saturation;
- a radix-2 complex FFT;
- String building and JSON parsing of a 1 MiB document;
- startup time and peak memory of a small daemon that opens a socket and serves one request.

It also measures the stripped size of the suite's executables and the time to build the
self-hosted compiler.

The LLVM backend must match or beat the C backend with whole-program optimization on every one of
these measurements.

Each result is recorded with its raw numbers in the release notes.

## Compatibility

Programs behave identically on both backends: the conformance suite runs on both and compares
outputs. ABI 1 is unchanged. Libraries built with the C backend link with programs built with LLVM
and the other way round. Only the default flips, and `--backend c` restores the previous behaviour.

## Diagnostics

- `FDN8014`: no runtime bitcode for the triple, and no Clang available to build it.
- `FDN8004` keeps reporting LLVM module verification failures, now also after LTO.

## Implementation

- Release workflow: build the runtime bitcode for every shipped triple and include `lld` and the
  Clang driver library.
- Stage0 LLVM backend: the overflow intrinsics, the attribute rules, LTO with the runtime module,
  and complete debug information.
- Self-hosted compiler: the same, emitting objects through the LLVM C API instead of `.ll` text
  passed to an external Clang (0019).
- Driver: the default backend switch after the gate.

## Tests

- The full conformance suite on both backends, with byte-identical program output and panic
  traces.
- Generated objects for checked arithmetic contain no calls to `fdn_*` arithmetic functions.
- A debugger session script stops at a Foundation line, prints a struct, an enum, a String, and a
  slice, and steps into an inlined function.
- Builds with no C compiler on `PATH` succeed for every package without `native_source`.
- The gate benchmarks run in CI and fail the release when LLVM loses.

## Alternatives

- Keep C as the default and improve LLVM in the background. Rejected: LLVM is the only backend
  that can express ownership facts and cross-compile without a C toolchain, so it has to be the
  path the language is tuned for.
- Ship a prebuilt native runtime archive instead of bitcode. Rejected: the runtime could not be
  optimized together with the program, which is the gap this proposal closes.

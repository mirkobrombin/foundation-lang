# Compiler implementation

Status: current repository implementation for Foundation Language 1. Release state is
maintained in the [README](../README.md#status).

The self-hosted compiler in `compiler/selfhost/src`
owns parsing, package resolution, semantic analysis, FIR, application derivation, C11 output,
LLVM output, and native build, run, and test commands. It formats sources, organizes imports,
lints against the Foundation Code Standard, and renders API documentation. It emits the C ABI
header, package interface, program metadata, application plan, OpenAPI document, and
state-machine diagrams, writes package snapshots, builds native libraries, and exports packages
for Zig, Rust, and Go. The SDK and the build tree both use this compiler as `foundationc`.
The shell uses a C++ bridge for LLVM target options, ORC JIT sessions and Unicode column widths.
The MCP server in `compiler/selfhost/mcp` shares the front end and uses a C transport.

## Language server

`foundation-ls` is written in Foundation on the same front end. Its sources live in
`compiler/selfhost/ls`; the build copies them next to the compiler sources, leaves out the compiler
entry point, and emits and links one executable. It serves the same Language Server Protocol
methods, responses, and error codes as the stage0 server, built only for comparison tests.

With `FOUNDATION_STAGE0_SOURCE` set, the LSP suite runs twice. `tooling.lsp.unit` drives the stage0 server in process.
`tooling.lsp.selfhost` sets `FOUNDATION_LS_SERVER` to the built `foundation-ls`, runs every
transcript through both servers, and fails when the responses, error output, or exit status
differ by a single byte. `tests/stage0_language_server.cpp` first leaves out the completion items of
newer names and the import suggested for an unknown name, which stage0 does not have.

`foundationc check <source-or-project> --max-errors <count>` limits the errors reported by
each diagnostic pass. The default is 100. `FOUNDATION_MAX_ERRORS` sets the default for
compiler commands in the current environment.

## Bootstrap

The seed is the `foundationc` of the previous minor SDK release. It emits the stage1 C source,
the resulting stage1 compiler emits stage2, and the stage2 compiler emits stage3. A successful
bootstrap requires stage2 and stage3 to be byte-identical. Stage1 is not part of that comparison
because a different compiler emitted it.

```sh
cmake --preset dev
cmake --build --preset dev --target foundation_selfhost_bootstrap
./build/dev/foundationc version
```

By default, configuration downloads the previous release's SDK archive for the host into
`<build>/bootstrap-sdk`, verifies its SHA-256 digest, and uses its `bin/foundationc` as the seed.
`-DFOUNDATION_BOOTSTRAP_COMPILER=<path>` selects an installed seed instead and needs no network
access. Stage1 uses the libraries shipped with the seed SDK. Stage2 and stage3 use the libraries
from the source tree. CI and the release workflow build every change from the previous release's
SDK and fail when the compiler source uses something that release cannot compile.

For an offline bootstrap without a compiler binary, pass
`-DFOUNDATION_BOOTSTRAP_SOURCE=/path/to/share/foundation/bootstrap/foundationc.c.tar.xz`.
Use the C source from a verified SDK for the build host. CMake unpacks it and compiles it into a seed executable.
The seed emits stage1 from the checkout so changes to the C emitter take effect before the
stage2 and stage3 comparison.

On Linux and Windows, `-DFOUNDATION_COMPILER_BACKEND=forge` lets Forge translate the installed
`foundationc` in place of the C compiler. Stage2 and stage3 stay C and are still compared. The
Linux x86-64 release is built this way.

For historical comparisons, check out commit `b23135cfe546eaf4dccec7d375d0582a3bc5e878`
in a separate directory. Pass its root to CMake as `-DFOUNDATION_STAGE0_SOURCE=<path>`.
Only `compiler/src`, `compiler/include` and `compiler/tests` are needed. This enables the old
unit tests and adds command and diagnostic comparisons to `foundation_selfhost_verify`.
It parses the whole library for every program, so the comparisons use a copy of the SDK without the
sources in `tests/fixtures/selfhost-sources.txt`. Add a source there when it needs syntax that the
historical compiler does not read; `compiler.stage0.newer-sources` rejects any other entry.
`tests/fixtures/stage0` has older forms of library sources for that copy, where other packages need them.
The historical compiler never seeds the build.

The target resolves the package for the host, compiles both Foundation generations, compares their
generated source, and leaves `foundationc` as the final executable. Builds use warnings as
errors when `FOUNDATION_WARNINGS_AS_ERRORS` is enabled, including in CI. An SDK install requires
that executable and installs it as `bin/foundationc`; `bin/foundationc-selfhost` is an alias of
the same compiler for existing scripts and will be removed in a later release.

## Verification

`foundationc check` and `foundationc build` run the Language 2 verification pass after
semantic analysis. Language 1 input receives only the `FDN2601` scan. For a package with
`language 2`, the pass checks specification well-formedness, generates proof obligations
for verified functions and loops, runs the proof kernel in `verify_core.fn`, and records
discharged or open obligations. `--report <path>` writes a deterministic
`foundation.verdict/v1` JSON report. Discharged index and supported arithmetic obligations
mark the FIR expression as proved so the LLVM and C11 backends can emit unchecked
operations. See [verification.md](verification.md).

## Test shards

Run `foundationc test . --shard 1/4` through `--shard 4/4` on the same sources
to split the suite across four workers. Each worker checks the whole project,
then builds and runs every fourth test, starting at its one-based shard number.
Without `--shard`, the command runs every test. With `--no-run`, the binaries
keep their original test numbers.

Use `foundationc test . --backend forge --incremental-cache .build/tests` to
reuse compiled code between tests and across runs. LLVM supports the same
option with a matching Clang and LLD on Linux or macOS. Each test still runs
in its own process. The cache stores compiled code, never test results.

Forge writes the program of the tests to `/dev/shm` on Linux when `/tmp` is on a disk, and removes
it behind the last test. It uses `/tmp` when that memory has too little room or runs no programs,
when another linker has to write the program, or when `TMPDIR` names another place.

## Build and output

`build`, `run`, and `test` default to LLVM. Select `--backend c` for C11 or
`--backend forge` for Forge, the backend for Linux and Windows on x86-64 and ARM64 and for macOS on
ARM64, which is still experimental. Forge writes objects directly from FIR: ELF for Linux, COFF for
Windows and Mach-O for macOS. It uses the host C toolchain for the runtime and explicit foreign
inputs, not for translating Foundation functions. On Linux for x86-64 a built-in linker joins
ordinary programs with the runtime and the C library. Other inputs, ARM64 and the other systems use
the linker of the C toolchain. On Linux either one leaves out the functions and the data of the
runtime that the program does not reach.
On macOS Forge does not support shared Foundation packages or `@section`.
A function whose locals need a gigabyte of stack or more is rejected with the
line that reaches the limit. The original `--backend native` spelling
selects Forge and shares the same incremental cache.

On x86-64, `--cpu x86-64-v3` lets Forge use the instructions of that level, AVX2 among them. The
result needs a processor that has them. Without the option, or with `generic` or `x86-64`, it runs
on every x86-64 processor. A function that works on vectors of 32 bytes or more then has two bodies,
and its entry picks the one for AVX2 when the processor supports it. Forge reports `FDN8006` for any
other name and `FDN8007` for `--features`.

`foundationc emit-native module.bc -o module.o` compiles bitcode of LLVM for Linux on x86-64 with
Forge, so C code from Clang needs no LLVM code generation. See
[proposal 0051](proposals/0051-forge-reads-llvm-ir.md) for what it accepts.

Use `build-library --backend forge --kind shared --abi c` to export a C
interface. Use `--kind static` for an archive and add `--pic` to
embed it in a shared library. For a Foundation package, use `--kind shared --abi fn` and
declare the dependency with `link shared`.

`foundationc build program.fn --backend forge --incremental-cache .build/cache -o program`
checks and lowers the program on every build. It reuses relocatable function
bodies in `native-v2` when their FIR, relative source locations, compiler identity
and referenced signatures and layouts match. Inserting lines above an unchanged
function can reuse its code. Forge updates line numbers in panic traces and
rebinds references before linking. The first build with this cache format starts
cold and leaves older entries untouched.
On Linux, the first build of a large program lowers its functions on up to 12 processors. The
program is the same as from a single one.
Unrepresentable fragments are compiled normally. A damaged entry is ignored;
the checksum detects accidental damage, not malicious replacements. Use a
private cache directory writable only by trusted build processes. Set
`FOUNDATION_BUILD_TIMINGS=1` to see hits, misses, writes and skipped fragments.
The LLVM parallel code generation controls do not apply to Forge.

For LLVM host builds,
the SDK uses Clang and `lld` from the same LLVM major version for link-time optimization when
available. Otherwise, LLVM emits native objects and the host C compiler builds the runtime and
links the program. `FOUNDATION_CLANG` explicitly selects the Clang driver for LTO.

With LTO, the linker inlines checked arithmetic, string operations, and allocation from the
runtime into the program and removes unreachable code. The SDK build installs runtime bitcode
as `runtime/bitcode/<triple>/foundation-runtime.bc`; a compiler run from its build tree finds it
next to its executable. Without bitcode for the triple, the runtime C sources join the same
link. An unavailable explicitly selected Clang is reported as `FDN8014`.

The SDK also holds the runtime as native code for its own system:

| System | Archive in `runtime/native` |
| --- | --- |
| Linux x86-64 and ARM64 | `<processor>-linux-gnu/libfoundation_runtime.a` |
| macOS x86-64 and ARM64 | `<processor>-macos/libfoundation_runtime.a` |
| Windows x86-64 and ARM64 | `<processor>-windows-msvc/foundation_runtime.lib` |

Forge and the C backend link it, and so does LLVM when Clang cannot read the bitcode. The C runtime
sources join the build instead with another C compiler than Clang, or than the one of the system on
Linux and macOS, with `--target` or `--triple`, and with a sanitizer. `FOUNDATION_C_RUNTIME_ARCHIVE`
names another archive.
`build-library` takes the same objects. On Linux, a shared library or `--pic` takes those of
`libfoundation_runtime_pic.a` beside it, and a package library with `--abi fn` links the runtime it
shares from `libfoundation_runtime_shared.a`.

On Linux and macOS, the SDK also builds `foundation-runtime.thin.bc` when a matching
LLVM `opt` is available. The module summary and hash let ThinLTO cache the runtime
alongside application code. Incremental links fall back to `foundation-runtime.bc`
when the indexed file is absent. Full LTO continues to use the original bitcode.

Builds, runs and tests keep the objects of C files, from `native_source` in a package or from
`--native`, in `$FOUNDATION_HOME/native-objects-v1`, or in the directory given with
`--incremental-cache`. A file is compiled again when its contents, a header it includes, the
options, the environment that the C compiler reads or the C compiler itself change. A file that
names `__DATE__` or `__TIME__`, or that makes the C compiler print something, is always compiled.
Several files compile at the same time. The compiler removes objects that no build has used for a
week. Set `FOUNDATION_NO_NATIVE_CACHE=1` to keep nothing.

With LLVM, use `foundationc build <source-or-project> -o <executable> --incremental-cache <directory>`
to reuse native code for unchanged source modules in subsequent host builds. This uses ThinLTO
and requires matching Clang and LLD on Linux or macOS. The compiler checks and lowers the whole
program, then splits its LLVM module by source file. LLD reuses cached machine code when the
module and the definitions it imports remain the same. Keep the cache directory between builds
and use a directory writable only by trusted build processes. For Linux builds with a matching LLVM
toolchain, the compiler splits large programs (at least 128 MiB of LLVM IR) into batches
and links them with a single ThinLTO worker. The compiler assigns functions to
32 buckets by package and source path, with a separate module for globals.
Adding a function no longer shifts subsequent batch boundaries. Changes to
imported definitions can still invalidate other objects. These builds reuse native
objects in `$FOUNDATION_HOME/thinlto`. On Linux the default is
`$XDG_CACHE_HOME/foundation/thinlto` or `~/.cache/foundation/thinlto`.
LLD periodically prunes this cache to the smaller of 2 GiB and 10% of available disk
space and expires entries unused for a week. Set `FOUNDATION_NO_LLVM_CACHE=1` to use
temporary storage instead. The compiler also uses temporary storage if it cannot
create or write to the automatic cache. An explicit `--incremental-cache` or
`FOUNDATION_LLVM_CACHE` selects the per-source layout and takes precedence.

For per-source Linux builds the compiler writes source-local string literals to
a separate native object. Replacing a literal with another of the same byte
length can then reuse the code that refers to it. Changes to the length, order
or sharing of strings can still require code generation.

Use `foundationc build . -o app --resident` to keep the compiler open. It builds
once, then rebuilds for each line on standard input. Each response is `ok` or
`error` followed by a newline. Run the output only after `ok`. An earlier binary
may still exist after an error. Closing standard input exits with the last
build status. The compiler rereads sources and the manifest on every request.
It retains successful toolchain discovery across requests. Restart it after
changing the SDK, compiler or linker. Use `--incremental-cache` to reuse code
between builds.

On incremental LLVM builds, `--codegen-jobs <n>` sets the upper limit for LLD and ThinLTO
workers. The default is four, capped to the host's available logical CPUs.
`--codegen-memory-mib <mib>` also limits the worker count using a 512 MiB allowance per job.
On Linux the same option caps the address space of Clang and its linker subprocesses.
The allowance estimates codegen working memory. Peak process memory depends on the program,
the runtime and the native link inputs.

`foundationc cc` and `foundationc c++` run Clang in C and C++ driver mode, respectively. They
accept Clang arguments and work outside Foundation projects. Set `CC="foundationc cc"` and
`CXX="foundationc c++"` for build tools that accept compiler commands. Use `--target=<triple>`
for cross-compilation and provide the target sysroot if the program needs its system headers or
libraries. The commands look for Clang in `FOUNDATION_CLANG`, the SDK, and then `PATH`.

Set `FOUNDATION_BUILD_TIMINGS=1` on `foundationc build` to print wall-clock
milliseconds to stderr for loading, checking and lowering, backend emission,
native inputs and linking, and the total invocation. On Linux and macOS the
report also includes the compiler process's peak resident memory in KiB.
External compiler and linker processes have their own memory usage. Foundation
Build sets this variable when invoked with `foundation build --timings`.

The release SDK also installs [Foundation Build](https://github.com/mirkobrombin/foundation-build)
as `bin/foundation`. It prepares dependencies and calls the SDK compiler. Its build command
forwards `--target`, `--triple`, `--sysroot` and `--cc`, and `--library static|shared` selects
a native library bundle. Use `--explain --timings` to see the artifact cache decision and
time spent around the compiler invocation.

Checked integer arithmetic lowers to the `llvm.*.with.overflow` intrinsics and inline comparisons
for division, remainder, shifts, negation, and index bounds. The failure branch is unlikely and
calls a `cold`, `noreturn` panic entry point, which the runtime keeps out of line. Owned
parameters, `&` parameters, and plain read borrows passed by pointer are `noalias`, `nonnull`, and
`dereferenceable` for the pointee size; read borrows are also `readonly`. The panic messages and
traces are the same as with the C backend.

`--backend c` selects the portable C11 backend, compiled by the configured C compiler, and `emit-c`
writes that source without linking it. `tests/benchmarks/compare.sh` compares the two backends,
with the C path compiled at `-O2 -flto`, on run time, stripped size, and build time.

The LLVM and Forge backends emit debug info unless a build uses `--release`: DWARF 5 on Linux and macOS and CodeView on
Windows. It describes source files and lines, functions under their Foundation names such as `main.area`,
parameters and local variables with the line that declares them, and Foundation types: integers,
floats, `bool`, `String`, arrays, slices, structs, enums with their variant payloads, contracts,
function values, and pointers. Calls the optimizer inlines keep their own frames in the debugger.
Forge also describes what each call passes in registers, so a debugger can still show a parameter
after its register has been reused, and names its functions in the symbol table, where profilers
look too. The C backend emits no debug info of its own.

`--release` leaves out the debug info and the symbol table, which make up between a quarter and a
half of a program. Panics print the same traces with files and lines, and all checks stay.
`--release --symbols` keeps both. The options work with `build`, `build-library`, `run` and `test`.
In a release, Forge also applies the optimizations that would hide variables from a debugger.

```sh
foundationc build . -o app --release
```

`foundationc debug` builds a program and opens it in gdb, or in lldb where there is no gdb and on
macOS. The debugger waits for commands, and the program is removed when it ends:

```sh
foundationc debug examples/hello -- first second
```

It takes the options of `run`. `FOUNDATION_DEBUGGER` names another gdb or lldb. It is taken for an
lldb when the name of the file, without its folder, contains `lldb`. The debugger shows a `String`
as text, `Array`, `Map`, slices and `sequence.Part` with their items, and an enum with the variant
it holds, and it finds the sources of the standard library.
`foundationc debug --adapter` speaks the Debug Adapter Protocol over standard input and output, for
editors, with gdb 14 or lldb 19 and newer. The editor builds the program and names it in its
`launch` request.

`foundationc debug <source-or-project> -o <executable>` takes the options of `build` except
`--resident` and leaves the program for a debugger that starts later. On macOS the debug info lies
in the objects, which a build removes, so this command also writes it to `<executable>.dSYM` with
`dsymutil`, and LLVM uses no incremental cache.

For a program that exists already, load the script for your debugger, from
`share/foundation/debugger` in the SDK or from `tools/debugger` in this repository:

```sh
gdb -ex "source share/foundation/debugger/foundation_gdb.py" ./program
lldb -o "command script import share/foundation/debugger/foundation_lldb.py" ./program
```

`print/r` in gdb and `frame variable --raw` in lldb show the fields behind a value.

The lldb of Xcode 26.3 and older does not find `main.main` with `b` or `breakpoint set -n`, because
of the dot. `breakpoint set -F main.main` works in old and new ones.

The [target options](language.md#target-selection) select an LLVM triple, CPU, features, sysroot,
and Clang. Without them, both compilers keep the host toolchain and produce the same output as
before. With them, the compiler identifies the selected Clang, compiles the runtime and native C
inputs for the triple, and links cross builds with `lld`. Stage0 writes target static archives
itself; the Foundation implementation writes them with `llvm-ar` in GNU or Darwin format.
The Foundation implementation registers the AArch64, ARM, AVR, RISC-V, WebAssembly, and x86 LLVM
targets.

The root README states the LLVM version required by the current checkout. CMake owns exact version
checks for LLVM and optional providers. Provider-specific source revisions belong in their build
configuration and provider README, not in this implementation overview.

`build-library --target freestanding` builds a static archive for an LLVM triple. The LLVM
backend receives the triple, CPU, sorted features, relocation model, and function and data
sections, and adds no C library calls beyond the memory primitives. Clang compiles the generated C,
the runtime core, and native C inputs with one freestanding option set. The compiler identifies the
selected Clang and writes the archive itself. The
[freestanding target](language.md#freestanding-target) defines the options, bundle, and hook
contract. Both compilers build freestanding archives and interfaces with the same diagnostics and
the same PII.

OpenSSL and WAMR are optional builds. OpenSSL supplies TLS and asymmetric authentication. WAMR
supplies WebAssembly guest execution through the engine-neutral plugin ABI. Neither provider
changes Foundation IR or the base runtime dependency set.

### Shared package libraries

A package dependency can be linked as one shared library instead of being compiled into each
image. The dependency line selects the linkage:

```text
dependency probestate 0.1.0 path ../state link shared
```

Without `link shared` the dependency is compiled into the image as before; `link static` states
the same default explicitly.

`foundationc build-library <project> --kind shared --abi fn -o <directory>` builds a package as
`lib/lib<name>.so.<digest>` and publishes a `lib/lib<name>.so` symbolic link beside it. The exported
symbols are the package's Foundation functions and package variables, including the generated
storage functions for `@threadlocal` and `@tasklocal`, under their `fdn_fn_<package>_<name>_<hash>`
names, together with their function value adapters. The default `--abi c` build is the existing
native library C ABI build and is unchanged.

The build also writes `lib/libfoundation-runtime.so.<digest>` unless a `--library-path` directory
already holds it. All package libraries and the programs that use them load this one runtime, so
install it beside them.

`build`, `run`, `test`, and `build-library` accept repeatable `--library-path <directory>` options
for shared package dependencies. The compiler resolves `lib<name>.so.<digest>` from the directory
(or its `lib` subdirectory), where the digest is the locked package digest, links that exact file,
and records its SONAME. Consumers emit declarations and calls for the shared package's functions
instead of compiling its bodies or data definitions. Generic functions are instantiated in the
consumer and call the shared package's exported symbols. Forge and LLVM share one binary interface on Linux, so a library built with either
serves consumers built with the other. It covers every type that a Foundation function can accept
or return: scalars, strings, arrays, slices, records with natural or C layout, unions, enums,
function values and contracts. Closures and implementations of a contract can come from
either side. A record method uses the same receiver and ownership rules across the library
boundary. Transferring a record moves responsibility for its destructor to the new owner.
Each library carries its own runtime, so the module that opens a channel must also release the
last of its ends.

A parameter such as `names [String]` borrows a slice. Use `$names [3]String` to transfer
ownership of exactly three strings. Scalar slices also support edits through a parameter
such as `&values [i32]`. Records can be passed by value or edited through a loan. Calls
through function values follow the same ownership rules.

The SONAME is `lib<name>.so.<digest>`, so the runtime loader accepts only a library built from the
same package manifest and sources as the consumer. The consumer and every module it loads resolve
the same SONAME. Runtime library lookup follows the platform loader rules, such as an install path
or `LD_LIBRARY_PATH`; the compiler does not embed a runtime search path.

## Front end and Foundation IR

The compiler discovers project sources in stable path order, parses each file, links the package
graph, resolves names and types, checks ownership, and lowers the program to typed Foundation IR.
Backends consume FIR rather than parser nodes. Diagnostics keep source spans through each phase.

The [language specification](language.md) defines the accepted syntax and semantics. Accepted and
rejected fixtures exercise that boundary through the compiler entry point; this document does not
duplicate an exhaustive feature inventory.

Package-scope `@target(...)` declarations, including `methods` blocks, are selected before
linking; `hosted` matches every operating-system target. `check`, `documentation`, `emit-c`,
`emit-c-header`, and `emit-metadata` accept an explicit target that must match the package lock.
Native build, run, and test commands remain host-targeted.

Under `freestanding`, project loading keeps the freestanding SDK set and the packages that it
imports, and analysis rejects tasks, channels, `select`, blocking and callback imports, retry
policies, and `main`. The front end does not know the triple, so `usize` and `isize` use portable
bounds. C emission for `freestanding` includes only the runtime core header and compiler-provided
freestanding headers, and roots the program at its C ABI exports.

In the LLVM backend a program or a static library carries only the cases of an enum that it makes.
When no payload is in the enum and no literal in the reached functions makes one of its cases, a
comparison with that case is false, and the code behind it stays out of the output. A value that
comes from a task, a conversion or a pointer cast can be any case. An enum has no C representation,
so C never makes one. Shared packages, shell sessions and incremental builds keep every case,
because another part of the program can make it.

A value with more than eight parts that goes straight from one place to another is a copy of memory in
the LLVM output, and a smaller one is a load and a store.

Package-defined attributes carry typed constant metadata. The compiler checks visibility, target,
arguments, repetition, and metadata-safe value types. Resolved applications survive in FIR, and
`emit-metadata` writes the `foundation.metadata/v1` manifest without changing native output.

C ABI imports and exports also survive in FIR. `emit-c-header`, `emit-pii`, `build-library`, and
`package export` derive their artifacts from the same specialized interface. Their accepted types
and output formats are defined in the [C ABI section](language.md#c-abi).

`package export` renders the interface as the `foundation.pii/v1` document, resolves the format to
a binding generator package, and runs it through the generator sandbox in `libexec/foundation`.
SDK generators are built with the SDK and installed under `libexec/foundation/generators`; a
project generator is built from a snapshot of its sources on each export. The compiler then builds
the static or shared library the generator declares and publishes the generated files in byte
order of their paths, followed by `foundation.pii.json`. `go-source` stays inside the compiler
because it translates Foundation IR rather than the interface. The protocol is specified in
[package-interface.md](package-interface.md).

## Application model

Services, constructors, actions, contracts, and their typed attributes remain explicit through
semantic analysis and FIR. `emit-app-plan` writes `foundation.application/v1` after validating the
provider graph, lifetimes, boundary inputs, action signatures, names, keys, and policies.

Binding, validation, DI, actions, and web host types are derived inside the compiler model. The
language server reads those symbols directly. `emit-app-host` writes the equivalent Foundation
source for inspection, but a build does not read or require that file.

The derived host stores singleton services, constructs scoped services per scope, and rebuilds
transient action graphs per invocation. Constructor and action failures remain typed `Result`
values. Dynamic name or key dispatch validates a selector against closed request and result enums;
direct dispatch remains statically typed.

## Tasks and runtime boundaries

Task waits lower to numbered states in an owned frame. The runtime removes a waiting task from the
cooperative queue and wakes it when the child, channel, timer, blocking operation, or native
callback becomes ready. The owning executor alone polls and destroys the frame.

Each generated function that can appear in a panic trace links a source frame into the
thread-local chain on entry and unlinks it on exit, through the runtime's frame slot and without a
call. A function whose body cannot call, panic, or fail omits its frame. With the LLVM backend, a
function with scalar locals whose only other call sits on a branch outside loops links its frame
around that call, and on the path to a panic or failed check. Other functions link it behind the
leading statements that can return without a call that a trace shows, so a call that returns there
links nothing. Line and column are written into the frame only before a call and on the failure path
of a checked operation; checked integer arithmetic, shifts, negation, and index checks run inline
and call the runtime only to report a failure, so traces keep the same locations.

On x86-64, Forge links a frame only around calls into C. A call to Foundation code leaves a marker at its
return address instead, and the runtime reads those markers when a panic walks the stack.

Forge drops an index or overflow check when every path to it has proven the outcome: an earlier
check, the test of a loop, or a literal limit. A loop with at most eight rounds, a literal start and
a literal end is written out round by round while the copies stay small, so its counter and most of
its checks disappear. A debugger still shows the values of every round. An index that a loop only
lowers is checked once before the first round, with the same error at the same place. On x86-64, a loop of one block that works on consecutive floats, or fills or
copies words, runs several rounds at once. The checks of all rounds happen before the first one; if
one could fail, or if two slices overlap, the plain loop runs and reports the same error at the same
place. The binary holds a version of such a loop for registers of 16 bytes and one for registers of
32 bytes. It asks the processor at startup which of them to use, so a program needs no option for
the machine that runs it. Two quotients or two square roots that do not need each other share one
instruction, and a loop with one of them in each round runs two rounds at a time for that. Every
result keeps the same bits.

Forge also runs groups of rounds in vector registers when a loop goes over the elements of slices or
counts up by one, on x86-64 and ARM64. Its rounds may compare, choose, add up, take the smallest or
the largest number, count, store to a slice, and leave the loop. They may use the counter as a
number, and call `bits.Add`, `bits.Sub`, `bits.Mul`, `bits.Ones`, `math.Sqrt` and `math.Abs`. A
group writes nothing until all of its rounds are known to do what they would do one by one. If one
of them overflows, leaves the loop or reads past a slice, the plain loop takes over at that group. A
literal that needs an instruction of its own is loaded in front of a loop that has a register left
for it.

The compiler emits calls through the stable C runtime ABI. Standard-library and Foundation
packages implement data-format and application policy in Foundation source. Detailed package
contracts live under [standard library](stdlib/) and [Foundation packages](framework/).

## Diagnostics and limits

Parser nesting and expression complexity are bounded before semantic analysis. One compilation
records at most 100 specific errors, followed by `FDN0000` when further input errors are suppressed.
Sanitizer and fuzzing builds exercise those limits.

Compiler diagnostics are the same across command-line and language-server entry points. Builtins
such as `print` expose signatures, hover text, completion, and definition navigation from the same
compiler model.

## Package boundary

Official standard-library and Foundation packages are Foundation source loaded from the configured
SDK root. A compiler intrinsic is permitted only when the operation cannot be expressed in
Foundation. Each intrinsic requires:

- a specification entry;
- a stable runtime ABI operation when runtime support is needed;
- a compiler-intrinsic classification;
- conformance tests.

Development builds receive fallback SDK roots at build time. Installed compilers locate the SDK
beside the executable or through `FOUNDATION_SDK_ROOT`. External packages resolve through versioned
manifests and the exact target lock. A `language 1` manifest selects source semantics independently
of the toolchain version; legacy `sdk` requirements continue to select a toolchain range. Public
library and plugin compatibility follows [the compatibility contract](compatibility.md).

`foundationc package snapshot <project> -o <directory>` writes a new package tree containing the
canonical manifest and the exact source and test-source files covered by the package digest. It
rejects symbolic links, non-portable paths, source changes during the copy, and an output path that
already exists. Its line-oriented report includes the package name, version, digest, and file count.
Package publishers use this boundary instead of interpreting manifest directories.

Optional packages shipped inside the SDK use the `sdk` dependency source kind with an SDK-relative
location. Resolution and locked-project loading reject traversal, absolute locations, and paths that
resolve outside the configured SDK root. The lock records and verifies their source digest. Registry
transport commands exclude them because their source is already part of the selected toolchain.

`foundationc package check <project> [--target <platform>]` checks a package without requiring an
application entry point. The same command accepts library and executable packages. A package whose
`target` directives do not select the requested platform fails with `FDN4056` instead of compiling,
so a tool that checks a package for several targets can tell an unsupported target from a broken
release.

`foundationc package requirements <project> [--target <platform>]` reports registry requirements
from the root package and its local path dependencies. The stable line-oriented output begins with
`format foundation.package.requirements/v1`. `foundationc package select <requirement>
<version>...` selects the highest accepted semantic version. Package clients use these commands
without implementing manifest parsing or version selection.

`foundationc package locked <project>` emits the target and registry releases selected by the
current lock in the stable `foundation.package.locked/v1` format. It reports an absent lock without
resolving one.

## Package store

`foundationc` owns the only copy of registry package sources. The store lives under
`FOUNDATION_HOME`, which defaults to the platform cache directory followed by `foundation`
(`$XDG_CACHE_HOME/foundation` or `~/.cache/foundation` on Linux, `~/Library/Caches/Foundation` on
macOS, `%LOCALAPPDATA%\Foundation` on Windows):

```text
$FOUNDATION_HOME/store/sha256/<digest>/   verified package sources
$FOUNDATION_HOME/registries.conf          configured registries
```

`--cache <path>` selects another store root. Two projects that lock the same release share one
store entry.

`registries.conf` names the registries every command reads without `--registry` flags. A
`--registry` option with the same identity replaces the configured entry for that command:

```text
format foundation.registries/v1
registry default /srv/foundation/registry
```

Each location is an absolute directory registry laid out as `<name>/<version>/`. A malformed
file, a relative location, or a URL is reported as `FDN4131`.

With a lock, `package fetch`, `check`, `build`, `run`, and `test` use the locked releases exactly.
Each locked digest is read from the store, or the exact locked version is copied from its
registry and verified against the locked digest. They never resolve again, so a newer release in
a registry or in the store cannot make a valid lock stale. `FDN4105` reports a lock that no longer
satisfies the manifest, naming the package, the locked version, and the requirement that rejects
it. `package resolve` and `package update` are the only commands that select new versions.
`foundationc package update <project> <package-name>` resolves again while keeping every other
locked release that the manifests still accept, so only the named package and the releases its
new version requires change.

`foundationc package digest <directory>` prints the digest used in package locks.
`foundationc package refresh-paths <project>` refreshes path package digests against the locked
graph. It uses local sources and cached registry content. Changes to package identity or
dependency edges require normal resolution.

`package fetch --offline` reads only the store and reports `FDN4130` for a locked digest that is
missing from it. `foundationc package vendor <project> -o <directory>` copies the locked releases
into a directory registry, so a build without network access can pass that directory as
`--registry <identity>=<directory>`.

The first time the default store is used, the compiler imports the verified entries of the cache
written by earlier compilers (`packages/sha256` beside the store) by digest, without reading any
registry. An explicit `FOUNDATION_HOME` starts with an empty store.

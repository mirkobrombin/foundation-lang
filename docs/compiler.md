# Compiler implementation

Status: current repository implementation for Foundation Language 1. Release state is
maintained in the [README](../README.md#status).

The repository contains a Foundation compiler and its C++20 stage0. The Foundation implementation
owns parsing, package resolution, semantic analysis, FIR, application derivation, C11 output,
LLVM output, and native build, run, and test commands. It formats sources, organizes imports,
lints against the Foundation Code Standard, and renders API documentation. It emits the C ABI
header, package interface, program metadata, application plan, OpenAPI document, and
state-machine diagrams, writes package snapshots, builds native libraries, and exports packages
for Zig, Rust, and Go, with output identical to stage0. The SDK ships it as `foundationc`. Stage0
remains in the repository for the cold bootstrap, as a second opinion in the test suite, and for
the language server.

## Bootstrap

The seed is the `foundationc` of the previous minor SDK release. It emits the stage1 C source,
the resulting stage1 compiler emits stage2, and the stage2 compiler emits stage3. A successful
bootstrap requires stage2 and stage3 to be byte-identical. Stage1 is not part of that comparison
because a different compiler emitted it.

```sh
cmake --preset dev
cmake --build --preset dev --target foundation_selfhost_bootstrap
./build/dev/foundationc-selfhost version
```

By default, configuration downloads the previous release's SDK archive for the host into
`<build>/bootstrap-sdk`, verifies its SHA-256 digest, and uses its `bin/foundationc` as the seed.
`-DFOUNDATION_BOOTSTRAP_COMPILER=<path>` selects an installed seed instead and needs no network
access. The compiler source of release N compiles with the SDK of release N-1. CI and the release
workflow build every change from the previous release's SDK and fail when the source uses
something that release cannot compile.

`-DFOUNDATION_COLD_BOOTSTRAP=ON` makes the C++ stage0 compiler in `compiler/src` the seed. This
cold bootstrap needs only a C++ compiler and LLVM, and stays in the repository for the whole of
Language 1. Stage0 is not part of the SDK. The test suite also runs with stage0 as a second
opinion: `foundation_selfhost_verify` compares the commands, artifacts, and diagnostics of both
compilers.

The target resolves the package for the host, compiles both Foundation generations, compares their
generated source, and leaves `foundationc-selfhost` as the final executable. Builds use warnings as
errors when `FOUNDATION_WARNINGS_AS_ERRORS` is enabled, including in CI. An SDK install requires
that executable and installs it as `bin/foundationc`; `bin/foundationc-selfhost` is an alias of
the same compiler for existing scripts and will be removed in a later release.

## Build and output

LLVM emits the default native object. The platform compiler driver links it with the C11 runtime
and the native inputs declared by the package. `--backend c` selects the portable C11 backend, and
`emit-c` writes that source without linking it.

The root README states the LLVM version required by the current checkout. CMake owns exact version
checks for LLVM and optional providers. Provider-specific source revisions belong in their build
configuration and provider README, not in this implementation overview.

`build-library --target freestanding` builds a static archive for an LLVM triple. The LLVM
backend receives the triple, CPU, sorted features, relocation model, and function and data
sections, and adds no C library calls beyond the memory primitives. Clang compiles the generated C,
the runtime core, and native C inputs with one freestanding option set. The compiler identifies the
selected Clang and writes the archive itself. The
[freestanding target](language.md#freestanding-target) defines the options, bundle, and hook
contract. The Foundation implementation checks the freestanding options of `build-library` and
`emit-pii` and the package lock with the stage0 statuses, then reports that freestanding archives
and interfaces need stage0, which owns LLVM target selection and Clang identification.

OpenSSL and WAMR are optional builds. OpenSSL supplies TLS and asymmetric authentication. WAMR
supplies WebAssembly guest execution through the engine-neutral plugin ABI. Neither provider
changes Foundation IR or the base runtime dependency set.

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

Under `freestanding`, project loading keeps only the freestanding SDK set in the graph, and
analysis rejects tasks, channels, `select`, blocking and callback imports, retry policies, and
`main`. The front end does not know the triple, so `usize` and `isize` use portable bounds. C
emission for `freestanding` includes only the runtime core header and compiler-provided
freestanding headers, and roots the program at its C ABI exports.

Package-defined attributes carry typed constant metadata. The compiler checks visibility, target,
arguments, repetition, and metadata-safe value types. Resolved applications survive in FIR, and
`emit-metadata` writes the `foundation.metadata/v1` manifest without changing native output.

C ABI imports and exports also survive in FIR. `emit-c-header`, `emit-pii`, `build-library`, and
`package export` derive their artifacts from the same specialized interface. Their accepted types
and output formats are defined in the [C ABI section](language.md#c-abi).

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
application entry point. The same command accepts library and executable packages.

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

`package fetch --offline` reads only the store and reports `FDN4130` for a locked digest that is
missing from it. `foundationc package vendor <project> -o <directory>` copies the locked releases
into a directory registry, so a build without network access can pass that directory as
`--registry <identity>=<directory>`.

The first time the default store is used, the compiler imports the verified entries of the cache
written by earlier compilers (`packages/sha256` beside the store) by digest, without reading any
registry. An explicit `FOUNDATION_HOME` starts with an empty store.

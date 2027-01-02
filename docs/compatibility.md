# Compatibility

Foundation versions the language, toolchain, packages, and native boundaries separately. A project
chooses the language rules it wants; installing a newer compiler does not opt that project into a
new language.

## Language 1

New projects declare their language level in `foundation.package`:

```text
format foundation.package/v1
name example.app
version 1.0.0
language 1
source src
```

`language 1` is the permanent compatibility line for the first stable language. A valid Language 1
program continues to compile on future Foundation toolchains with the same specified behavior.
Future language levels are explicit manifest changes. Every future toolchain that introduces a new
level must continue to accept Language 1.

This promise covers the grammar, type and ownership rules, observable runtime behavior, public
standard-library APIs, public Foundation package APIs, and documented diagnostic codes. A public
API may be deprecated, but it remains available to Language 1 source.

The promise does not cover behavior that the specification leaves undefined, invalid programs,
diagnostic wording, compiler bugs, panic text, source formatting, or advisory FCS findings. A fix
for a soundness or security defect may reject code that relied on the defect. Such a change needs a
release note, a stable diagnostic, and a migration path when one can be provided.

### Language 2

Language 2 is an optional language level selected by `language 2` in `foundation.package`.
It adds checked specifications, proof obligations, `@proved`, `@total`, `requires`,
`ensures`, `invariant`, `decreases`, `prove`, `assume`, and `spec fn` declarations as
described in [verification.md](verification.md). Language 1 grammar, semantics,
diagnostics, runtime behavior, packages, native libraries, and plugins are unchanged.
A Language 1 package rejects Language 2 forms with `FDN2601`. Language 2 keeps the
stable ABI generations below and adds no required runtime symbol.

PII minor 7 adds the optional `specifications` key for Language 2 packages. An interface
without specifications omits the key and keeps its earlier minor level and bytes.

The legacy `sdk <requirement>` directive selects a toolchain range. The 1.x toolchain also accepts
requirements that matched the 0.1.0 preview SDK so existing manifests and locks remain usable.
A manifest selects either `language 1` or `sdk`, never both. `foundationc package init` writes
`language 1`.

## Toolchain versions

Compiler and SDK releases use `MAJOR.MINOR.PATCH`. Toolchain versions describe delivery and fixes;
they do not replace the language level.

- A patch release fixes defects without adding a language feature.
- A minor release may add compatible tools, APIs, and Language 1 syntax that cannot change the
  meaning of an existing valid program. Language 2 shipped as a language level in a minor
  toolchain release because Language 1 behavior and the stable ABIs did not change.
- A major release may change toolchain operation, but it still accepts Language 1 and the stable
  ABI generations listed here.

Package versions use semantic version requirements independently of both language and toolchain
versions.

## Native library ABI 1

`foundationc build-library` publishes the stable C ABI boundary. The installed
`foundation/library.h` declares `FOUNDATION_LIBRARY_ABI_MAJOR` and
`FOUNDATION_LIBRARY_ABI_MINOR`. Package Interface IR records the ABI generation, language level,
target, public layouts, ownership modes, exports, imports, and transitive native links.

A shared or static library built by a stable Foundation toolchain for ABI major 1 can be linked by
a later Foundation toolchain on the same target and platform C ABI. The later toolchain keeps the
ABI 1 runtime entry points and data contracts. Compiler implementation details, Foundation IR, C++
types, and raw compiler-produced object files are not public binary interfaces.

Library authors still own their exported ABI. Removing or changing an exported symbol, changing a
checked public layout, or changing ownership at the boundary is an incompatible package change.
`native_soversion` records that package decision. Adding an export is compatible. PII minor
versions may add metadata fields without changing ABI major 1.

The Package Interface document is a public contract named by its `schema` key,
`foundation.pii/v1`. Within schema major 1, keys are only added. The binding generator protocol
(the interface on standard input, the output directory as the only argument, and status 3 for an
unsupported schema major) is stable with it. The SDK generators keep their names and produce the
same files for the same interface; the language files of `zig`, `rust`, `go-cgo`, and `go-dynamic` are
byte-identical to the exporters of earlier toolchains.

Freestanding libraries use the same ABI major. Library ABI minor 1 adds
`foundation/freestanding.h`: the five `fdn_hook_` functions, `fdn_context` with its size,
alignment, and all-zero initial state, `FDN_CONTEXT_INIT`, `fdn_context_init`,
`fdn_panic_location`, and the set of symbols a freestanding archive may leave undefined. A later
minor may give meaning to reserved context words only if zero stays their initial value, and may add
a hook only as an optional requirement. PII minor 4 records the freestanding triple, CPU,
features, and required hooks. Hosted artifacts neither define nor reference the hooks.

The runtime keeps the innermost source frame of each thread in `fdn_frame_current_slot`, a
thread-local variable with hidden visibility declared in `foundation/runtime_core.h`. Each
executable and shared library has its own slot and therefore its own chain; a library boundary is
marked by a native frame as before. A package library built with `--abi fn` and its consumers share
one runtime library, and with it one slot and one chain. Code from a 1.2 or later toolchain links and unlinks frames
through the slot without a call. `fdn_frame_enter`, `fdn_frame_enter_native`, and `fdn_frame_leave`
stay in ABI 1 with their earlier behavior and update the same slot, so objects built by earlier
toolchains form one chain with newer objects. Library ABI minor 2 adds the slot and
`fdn_frame_current`, which returns the innermost frame of the calling thread in the calling
executable or library, for native code that inspects the chain. The `fdn_frame` layout does not
change. Generated code writes a frame's line and column only before calls and on the failure path of
checked operations, so at every point where a trace or native code can read them they hold the same
values as before. Freestanding code keeps the chain in the hook context and still calls the
out-of-line functions.

Programs that Forge builds for x86-64 link a frame only around calls that leave the code of the
program: C, the runtime, and, in a program that uses a Foundation library, function values. Every
other call is followed by an instruction that does nothing and holds the distance to a description of
the call in read-only data. When the runtime prints a trace, it follows the saved frame pointers and
finds these descriptions behind the return addresses.
A linked frame holds 3 in `native_boundary`, or 2 in the block of a task, whose callers are not on the
stack. `fdn_frame_current` returns an expanded copy of the chain that stays valid until the next call
on the same thread, so native code sees ordinary frames. Read the chain through `fdn_frame_current`
instead of the slot. Libraries and ARM64 programs keep one linked frame for each call.

LLVM's objects for Linux on x86-64 link a frame only around calls into C and the runtime as well.
Such a frame holds 6 in `native_boundary`, the table of its object in `package_name`, the saved RBP of
the function in `function_name` and one more than the number of its place in `line`. The table gives
the places of all other calls by their return addresses. Without an RBP the linked frames go on
behind it. `fdn_frame_current` expands these frames too.
A program that uses a Foundation library keeps one linked frame for each call.

PII minor 5 records the targets that the package manifest declares as a sorted `targets` array after
`target`. An interface for a package without `target` directives omits the field and keeps its
minor level and bytes.

## Package targets

The `target` manifest directive is additive to `foundation.package/v1`. A manifest without it
supports every target, and its digest, lock, and interface are unchanged. Toolchains released before
the directive reject it as an unknown directive (`FDN4012`), so a package that declares targets
requires a toolchain that implements it. Adding a `target` directive to a published package, or
removing a target from one, is an incompatible package change for consumers on the removed targets;
resolution selects an earlier release that supports their target when the requirement allows one.

If Foundation needs an incompatible native boundary, it receives a new ABI major and new symbols.
ABI major 1 remains available to future toolchains so an existing precompiled library does not
need rebuilding merely because the compiler changed.

## Package shared library ABI 1

`foundationc build-library --kind shared --abi fn` publishes a Foundation package as
`lib<name>.so.<digest>`, where `<digest>` is the package digest with the `sha256:` prefix removed.
That file name is also the SONAME. A consumer that declares `link shared` for the dependency links
the file computed from the same lock and records the SONAME as a needed library. The loader
therefore accepts only a library built from the same manifest and source digest: any source or
version change produces a different SONAME and is rejected at link or load time. The build also
publishes `libfoundation-runtime.so.<digest>`, the runtime that the libraries and their consumers
load. Its digest covers the runtime sources and the target. A module and its
package libraries must come from the same package version, with the digest as the exact identifier.

The exported Foundation symbols keep the `fdn_fn_<package>_<name>_<hash>` shape and are not part of
the C ABI 1 contract. The C ABI build (`--abi c`, the default) and its headers, Package Interface IR,
and export lists are unchanged.

## Plugin ABI 1

Native plugins negotiate `FDN_PLUGIN_ABI_MAJOR` and `FDN_PLUGIN_ABI_MINOR`. The host accepts ABI
major 1 descriptors whose minor level does not exceed the host level, then checks the target,
lifecycle contract, descriptor size, text, and callbacks before creating plugin state.

The SDK version in the host and descriptor identifies the producing toolchain for diagnostics. It
does not decide compatibility. A plugin built with an older Foundation toolchain continues to load
in a later host when its ABI, target, and contract match. A new incompatible contract uses a new
query symbol or ABI major instead of reinterpreting an existing descriptor.

WebAssembly plugins have their own `foundation:plugin` ABI version. Process plugins use their
documented JSONL protocol. Each boundary advances independently and keeps its previous stable major
available.

## Changes to this contract

A change to language behavior, public runtime ABI, plugin ABI, or this compatibility promise needs
a language proposal and conformance tests. The proposal must identify the oldest source and binary
artifacts that remain valid. The process is defined in [CONTRIBUTING.md](../CONTRIBUTING.md).

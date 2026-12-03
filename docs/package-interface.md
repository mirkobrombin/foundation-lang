# Package interface and binding generators

A package that declares `native_library c` and `native_name` has a Package Interface: the checked
description of its C ABI boundary. `foundationc emit-pii` writes it, `build-library` ships it
under `share/foundation/`, and `package export` passes it to a binding generator. This document
specifies the interface document and the generator protocol.

## Interface document

The document is one JSON object without insignificant whitespace. Its first key names the schema:

```json
{"schema":"foundation.pii/v1","format":1,"abi_major":1,"abi_minor":4,...}
```

`schema` is `foundation.pii/v<major>`. `format` repeats the major as a number and remains for
readers written before `schema` existed. `abi_major` and `abi_minor` version the C ABI the document
describes; they are independent of the schema version.

The object contains, in this order:

| Key | Content |
| --- | --- |
| `schema`, `format` | the schema major |
| `abi_major`, `abi_minor` | the Package Interface ABI version |
| `package`, `version`, `language`, `sdk` | the package identity and its manifest requirements |
| `library`, `soversion`, `target` | `native_name`, `native_soversion` (0 when absent), and the locked target |
| `triple`, `cpu`, `features`, `freestanding_hooks` | the freestanding target, present only for freestanding libraries |
| `links` | native libraries, each with an optional target selector |
| `layouts` | checked C layouts with Foundation and C names and their fields |
| `imports`, `exports` | C ABI functions with symbol, parameters, result, ownership, error convention, callback protocol, and source location |
| `foreign` | locked foreign provenance |
| `declaration_order` | `exports`: export C symbols; `layouts`: layout C names, in declaration order |
| `canonical_sha256` | the SHA-256 of the document without this key |

Records inside `layouts` and `exports` are sorted by name so that equal interfaces produce equal
bytes. `declaration_order` keeps the source order of exports and the dependency order of layouts:
every layout follows the layouts its fields contain. Generators that emit declarations in source
order read it instead of re-deriving the order.

Types are objects with a `kind`: a machine scalar (`i8` to `u64`, `isize`, `usize`, `f32`, `f64`,
`bool`, `void`), `string`, `raw` or `raw_const` with the pointee in `arguments`, `array` with a
`length`, `struct` with the Foundation `name`, or `function` with `abi`, `variadic`, and the
result followed by the parameters in `arguments`. Parameter `ownership` is `value`, `borrowed`,
`exclusive_borrow`, or `raw_unmanaged`; a `string` result has `caller_owned_result`. The C
representation of each form is defined in the [C ABI section](language.md#c-abi).

### Versioning

Within schema major 1, new keys are additions and existing keys keep their meaning. A reader
ignores keys it does not know. A change that removes a key or changes its meaning starts schema
major 2. A generator compares the major against the majors it supports and rejects any other.

## Binding generators

A binding generator is an executable Foundation package whose manifest names the format it
produces:

```text
format foundation.package/v1
name example.generator.python
version 1.0.0
sdk ^0.1.0
source src
binding_generator python library shared
```

`binding_generator <name>` takes a lower-case ASCII letter followed by at most 63 lower-case
letters, digits, and hyphens. The optional `library static` or `library shared` selects the native
library the compiler builds beside the generated files; `static` is the default.

### Protocol

The compiler runs the generator with the output directory as its only argument and the interface
document on standard input. The generator writes regular files below that directory and exits:

| Status | Meaning |
| --- | --- |
| 0 | success |
| 3 | the document's schema major is not supported (`FDN4143`) |
| any other | failure; the generator's standard error explains it (`FDN4141`) |

Standard output and standard error are both captured and attached to the diagnostic. A generator
does not write `foundation.pii.json` or anything under `native/`; the compiler owns those paths.
Symbolic links and other non-regular files in the output are rejected.

The `foundation.binding` package contains the shared parts of a generator: `ReadRequest` reads the
arguments and the document, `Interface` is the parsed model with exports and layouts in
declaration order, `Unmapped` finds the first boundary type a mapping cannot express, and `Write`
places one file below the output directory.

### Sandbox

On Linux, the compiler starts every generator through `libexec/foundation/generator-sandbox`. The
generator runs in new user, mount, network, IPC, UTS, and PID namespaces. Its root directory is
private and contains:

- the system directories `/usr`, `/lib`, `/lib64`, `/bin`, `/sbin`, and `/nix` when they exist,
  read-only, with `/etc/ld.so.cache` and `/dev/null`;
- the generator package at `/package` and its executable at `/generator`, read-only;
- the writable `/output` directory and a writable scratch `/tmp`, which must be empty again when
  the generator exits.

The network namespace has no interfaces, and a seccomp filter terminates the generator when it
creates a socket other than `AF_UNIX`. After the generator exits, the launcher checks the private
root, `/etc`, `/dev`, and `/tmp` for entries it did not create. A write outside the output directory or a network
attempt is reported as `FDN4142`. The generator inherits no file descriptors other than standard
input, output, and error, and runs with `no_new_privs`.

On other hosts the sandbox is not available and `package export` reports `FDN4141` for every
format other than `go-source`.

### Resolution

`foundationc package export <project> -o <dir> --format <name>` resolves the name:

1. a dependency of the project with `scope generator` whose manifest declares
   `binding_generator <name>`;
2. otherwise the generator shipped in the SDK under `libexec/foundation/generators/<name>`;
3. otherwise `FDN4140`.

A generator dependency has a path source and no target selector:

```text
dependency example.generator.python 1.0.0 path ../python-generator scope generator
```

It does not enter the package graph, the lock, or the package digest. The compiler builds it from
a snapshot of its sources on each export with the backend selected for the export. SDK generators
are built with the SDK.

`go-source` is not a generator: it translates the package's Foundation IR into Go source, so it
needs more than the interface document. The compiler implements it directly.

## Generators shipped with the SDK

| Name | Library | Files |
| --- | --- | --- |
| `zig` | static | `src/root.zig`, `build.zig`, `build.zig.zon` |
| `rust` | static | `src/lib.rs`, `Cargo.toml`, `build.rs` |
| `go-cgo` | static | `<package>.go`, `go.mod` |
| `go-dynamic` | shared | `<package>.go`, `go.mod`, `go.sum` |
| `vala` | static | `<library>.vapi`, `<library>.deps`, `<library>.pc`, `<library>-vala.h` |

### Vala

The `vala` generator writes a `.vapi` whose namespace is the package name in Vala case, a `.deps`
file naming `glib-2.0`, a pkg-config file, and a C header with one inline adapter per export. The
pkg-config file uses `${pcfiledir}`, so the exported directory can be used in place:

```sh
PKG_CONFIG_PATH=out valac --vapidir out --pkg sample_bridge main.vala
```

| Interface | Vala |
| --- | --- |
| machine scalars | `int8` to `uint64`, `ssize_t`, `size_t`, `float`, `double`, `bool` |
| borrowed `string` parameter | `string` |
| `exclusive_borrow` `string` parameter | `ref string` |
| `string` result | `string`, owned by the caller |
| `exclusive_borrow` scalar or struct | `ref` |
| checked C layout | `[CCode (has_type_id = false)] struct` with the C field names |
| `struct` parameter or result | the struct, passed by pointer or returned through the adapter |
| `raw` and `raw_const` pointers | `T*` or `void*` |
| `function` with C ABI | `delegate` with `has_target = false` |

The adapters convert between Vala strings and `fdn_string`: a borrowed string is passed as static
storage, and a string result or an edited string is copied into GLib memory and released with
`fdn_string_drop`. A C `bool` is converted to and from `gboolean`. A delegate cannot carry `bool`,
`string`, or struct values, because a Vala callback receives them in a different representation;
such a function type, a variadic export, and the other kinds the C ABI section excludes are
reported as `package export cannot map ...` with `FDN4141`.

## Diagnostics

| Code | Meaning |
| --- | --- |
| `FDN4140` | no generator is known for the requested format |
| `FDN4141` | the generator failed to build, could not run, exited with a failure, or wrote a file it may not write |
| `FDN4142` | the generator wrote outside its output directory or touched the network |
| `FDN4143` | the generator does not support the interface document's schema major |

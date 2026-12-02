# 0027: Binding generators as packages

Status: accepted

## User problem

`foundationc package export --format` knows five targets: `zig`, `rust`, `go-cgo`, `go-dynamic`,
and `go-source`. Each one is written by hand inside the compiler, in one C++ file of more than
5000 lines. Adding a language means changing the compiler and waiting for an SDK release.

A Vala application that wants to call a Foundation library has no generated binding. It needs a C
header from `emit-c-header` and a `.vapi` written and maintained by hand, which drifts from the
library as soon as a signature changes. The same holds for Python, Swift, C#, and every other
language with a C foreign function interface.

## Design

### The interface document

Every exporter already starts from the package interface, `foundation.pii.json`. It becomes a
stable, versioned contract:

- `format foundation.pii/v1` names the schema, published in `docs/package-interface.md`.
- It describes every exported type, function, constant, callback, ownership transfer, error
  enum, and symbol name with its C ABI layout, so a generator never parses Foundation source.
- New fields are additions. A generator rejects a major version it does not know.

### Generators

A binding generator is an ordinary Foundation executable package with a manifest directive:

```text
binding_generator vala
```

It reads the interface document on standard input and writes files into one output directory
given as its only argument. It runs in a sandbox: no network, no write outside the output
directory, no read outside its own package and the interface document.

`foundationc package export <project> -o <dir> --format <name>` resolves `<name>`:

1. a generator package declared by the project with `dependency <package> <version> ... scope
   generator`;
2. otherwise a generator shipped in the SDK under `generators/<name>`.

The compiler always writes the C header and the shared or static library itself. A generator only
adds files for its language.

### Generators shipped in the SDK

| Name | Output |
| --- | --- |
| `vala` | `<package>.vapi`, `<package>.deps`, and a pkg-config file that points at the header and library |
| `zig` | the current Zig package |
| `rust` | the current Rust crate |
| `go-cgo`, `go-dynamic`, `go-source` | the current Go modules |

The existing exporters move out of `package_export.cpp` into Foundation generator packages with
byte-identical output. The C++ exporter code is removed after the parity gate below.

### Vala mapping

| Foundation | Vala |
| --- | --- |
| machine scalars | the matching `int32`, `uint64`, `double`, ... |
| `String` passed in | `string` |
| `own String` returned | `owned string` with the library's free function as `free_function` |
| `@layout(c)` struct | `[CCode (has_type_id = false)] struct` |
| owned handle type | `[Compact] [CCode (free_function = ...)] class` |
| error enum and `Result` | `errordomain` and `throws` through a generated out parameter wrapper |
| `cCallback` | `delegate` with `has_target = true`, user data, and the destroy notify |

Every `[CCode]` attribute names the header written by the compiler, so `valac` compiles against
the real declarations.

## Compatibility

`--format zig|rust|go-cgo|go-dynamic|go-source` keep their names and their output. Packages,
locks, and the native ABI are unchanged. `foundation.pii.json` keeps its current content and gains
the `format` line.

## Diagnostics

- `FDN4140`: no generator is known for the requested format.
- `FDN4141`: the generator exited with a failure; its standard error is attached.
- `FDN4142`: the generator wrote outside its output directory or touched the network.
- `FDN4143`: the generator does not support the interface document's major version.

## Implementation

- Compiler: the versioned interface document, generator resolution, the sandbox, and the
  `scope generator` dependency, in stage0 and the self-hosted compiler.
- SDK: `generators/vala`, `generators/zig`, `generators/rust`, `generators/go-*`, written in
  Foundation.
- Documentation: `docs/package-interface.md` and the export section of `docs/compiler.md`.

## Tests

- Each moved generator produces output byte-identical to 1.0.2 for every existing export fixture.
- A Vala program compiled with `valac` calls a Foundation library through the generated `.vapi`:
  scalars, strings in both directions, a struct, an owned handle, an error, and a callback with
  user data. It runs under a leak checker with no leak.
- A project-local generator package is resolved before the SDK one.
- Each diagnostic above has a failing fixture, including a generator that writes outside its
  directory.

## Alternatives

- Add a hand-written Vala exporter to the C++ compiler. Rejected: every new language would need
  the same change, and the compiler would keep growing in C++.
- Generate the `.vapi` from the C header with `vapigen`. Rejected: the header has no ownership or
  error information, so the binding would still need hand-written metadata.

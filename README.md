<div align="center">
  <img src="assets/brand/foundation-icon.svg" width="128" alt="Foundation Lang logo">
  <h1>Foundation Lang</h1>
  <p><strong>Stop maintaining your application's structure in two places.</strong></p>
  <p>
    <a href="docs/language.md">Language reference</a> |
    <a href="docs/foundation-code-standard.md">Code standard</a> |
    <a href="docs/architecture.md">Architecture</a>
  </p>
</div>

Foundation is a compiled programming language where services, routes, and contracts are declared
and checked in source instead of split across framework metadata and generated wiring.

Foundation has no garbage collector. Ownership transfers appear at call sites, and owned values
are destroyed deterministically. Programs link the Foundation runtime for allocation, I/O, tasks,
and platform access. The `freestanding` target builds static libraries for firmware, kernels, and
WebAssembly hosts that supply allocation, panic, and output through link-time hooks.

## Why Foundation became a language

The first Foundation lived in Go. It grew out of packages for routing, authentication, policy,
relay transport, actions, and other parts of an application that usually end up scattered across a
framework. Over several years those packages were deprecated or folded into
[`go-foundation`](https://github.com/mirkobrombin/go-foundation), then the public API was rebuilt
for v2.

That work proved the model, but it also exposed the daily cost of keeping it inside Go. Foundation
v2 carried part of the application in ordinary types and part in struct tags, string keys, marker
fields, and generated registries. A refactor could remain valid Go while leaving Foundation
metadata behind, so the analyzer, generator, and editor all had to reconstruct the same intent.

A small v2 action looked like this:

```go
type Greeter struct {
    Prefix string
}

type Greet struct {
    _       struct{} `action:"greet" keys:"ctrl+g"`
    Name    string   `json:"name"`
    Greeter *Greeter `inject:"greeter"`
}

func (a *Greet) Handle(context.Context) (any, error) {
    return a.Greeter.Prefix + a.Name, nil
}

func Build() (*app.App, error) {
    application := app.New().Provide("greeter", &Greeter{Prefix: "Hello, "})
    RegisterFoundation(application)
    _, err := application.Build()
    return application, err
}
```

`foundation generate` turned those conventions into the `RegisterFoundation` function and the
static action registry. That was useful, but every new relationship added another agreement to
maintain between source, generated code, diagnostics, and editor support. The price showed up while
changing an application, even when its runtime behavior was simple.

Foundation Lang puts the service, its constructor, and its action in the grammar:

```foundation
package example.services

import foundation.actions

service Greeter {
    prefix String

    ctor New($prefix String) {
        Greeter { prefix = prefix }
    }

    @actions.Name("greet")
    @actions.Key("ctrl+g")
    action Greet(self, name String) String {
        self.prefix + name
    }
}
```

`@actions.Name` and `@actions.Key` are typed attributes declared by the `foundation.actions`
package. The compiler checks where each attribute may appear, then validates its arguments and
repetition before retaining the resolved value in Foundation IR. They are not strings interpreted
later by a generator.

The compiler derives `FoundationApplication` and `BuildFoundationApplication` in its semantic
model. They do not come from a generated file in the project. Both derived forms are available for
inspection:

```sh
foundationc emit-app-plan examples/services -o services.application.json
foundationc emit-app-host examples/services -o services.application.fn
```

`emit-app-plan` writes the checked application graph. `emit-app-host` writes the equivalent
Foundation source on request. Neither command changes the project or creates a file required by a
normal build.

## What choosing Foundation changes

Services and actions are application declarations. Contracts and the closed workflow forms
(`state_machine`, `pipeline`, and `saga`) are language declarations too. Routes remain typed
attributes. Worker supervision and pooling are library APIs over tasks and channels.

At a call site, ownership and recoverable failure remain visible instead of being hidden by
framework behavior. Existing native libraries remain available through the checked C ABI. LLVM
object output is the default, while C11 output remains available for portable or inspectable
builds. On Linux, on Windows and on a Mac with Apple Silicon you can also try Forge.

## Forge

Foundation always gave its native code to somebody else, LLVM or a C compiler. Forge is the backend
I am writing for it. It reads Foundation IR and writes the machine code itself, with its own register
allocation, panic traces and debug info. On x86-64 it can link the program too.

Forge is written in Foundation, and it compiles the compiler that contains it.

```sh
foundationc run examples/hello --backend forge
```

It works on Linux and Windows on x86-64 and ARM64, and on macOS on ARM64. Only Linux on x86-64 is
past the experimental stage. LLVM is the default, so nothing changes until you ask for Forge. More in
the [compiler reference](docs/compiler.md#build-and-output).

## Status

Foundation 1 is the current language level and its permanent compatibility line. A project that
declares `language 1` is not tied to one compiler release. Compiler and SDK releases carry their
own versions. See the [compatibility contract](docs/compatibility.md) for the native library and
plugin ABI guarantees.

Documentation uses three state labels. `Implemented` means the repository contains the feature and
its tests. `Optional` means the implementation exists but needs an external dependency or host
toolchain. `Specified` means Language 1 defines the behavior but the compiler or SDK does not
provide it yet.

| Area | State | Repository evidence |
| --- | --- | --- |
| Language and ownership model | Implemented | Compiler tests and accepted or rejected source fixtures |
| Self-hosted compiler | Implemented | Three-stage bootstrap with a byte-identical stage2/stage3 fixed point |
| Services, actions, state machines, pipelines, sagas | Implemented | Application-plan, host, compiler, and language-server tests |
| LLVM and C11 native output | Implemented | Build, run, library, and backend test suites |
| Forge native output on Linux, Windows and macOS | Implemented, experimental on ARM64 and Windows | Backend agreement, library, debug info, and trace tests |
| C ABI, Zig, Rust, and Go package export | Implemented | Generated consumer and deterministic-output tests |
| OpenSSL, SDL3, and WAMR providers | Optional | Disabled by default; CI builds pinned upstream revisions |
| Default parameter values | Specified | Defined by Language 1; not accepted by the current parser |
| Integrated cross-target build, run, and test | Specified | Target selection works; native commands remain host-targeted |
| Language 2 checked specifications and proof obligations | Implemented (kernel 1) | Verification fixtures, `--report` schema, check elision, and `FDN2601`-`FDN2613` diagnostics |

## Quick start

The current compiler build requires LLVM 21.1 development files exactly. It also requires CMake
3.25 or newer, Ninja, and compilers for C11 and C++20.

```sh
cmake --preset dev
cmake --build --preset dev
./build/dev/foundationc run examples/hello
ctest --preset dev
```

The build and SDK both use the self-hosted `foundationc`. CMake downloads a verified seed SDK
unless `FOUNDATION_BOOTSTRAP_COMPILER` points to an installed compiler. For an offline build
with a C seed, see [the compiler reference](docs/compiler.md#bootstrap).

```sh
cmake --build --preset dev --target foundation_selfhost_bootstrap
./build/dev/foundationc version
```

## fnsh

The Linux SDK includes [fnsh](docs/fnsh.md), an interactive Foundation shell and script
launcher. Run `fnsh` for a prompt or `fnsh script.fn` to run a file.

## Documentation

- [Language reference](docs/language.md)
- [Code standard](docs/foundation-code-standard.md)
- [Use with a coding agent](docs/coding-agents.md): start with `foundationc guide`
- [Standard library](docs/stdlib/)
- [Foundation application packages](docs/framework/)
- [Native UI](docs/framework/ui.md)
- [C and language interoperability](docs/language.md#c-abi)
- [Compatibility contract](docs/compatibility.md)
- [API documentation](docs/documentation.md)
- [Compiler architecture](docs/architecture.md)
- [Verification and checked specifications](docs/verification.md)
- [Verification threat model](docs/threat-model.md)
- [Foundation IR semantics](docs/ir-semantics.md)
- [Benchmarks](docs/benchmarks.md)
- [Governance and releases](docs/governance.md)

## Syntax highlighting on GitHub

Use the [Foundation Syntax for GitHub extension](https://github.com/mirkobrombin/foundation-syntax-github-ext)
to highlight `.fn` files and Markdown code blocks in Chrome until Foundation is supported by
[GitHub Linguist](https://github.com/github-linguist/linguist).

## Contributing

The complete build, test, language-change, compatibility, and release workflow is in
[CONTRIBUTING.md](CONTRIBUTING.md). Security reports use the private process in
[SECURITY.md](SECURITY.md).

## License

Foundation is distributed under either the [MIT License](LICENSE-MIT) or the
[Apache License 2.0](LICENSE-APACHE), at your option.

Unless explicitly stated otherwise, contributions intentionally submitted for inclusion are
licensed under the same terms.

## Use of Generative AI

I may use generative AI tools as assistants while working on Foundation. Non-trivial assisted commits disclose the tool, model, and scope of the work.

AI tools may assist with code comments, documentation, repetitive code, and issue triage. I make project decisions and review every assisted change before it is merged.

Use these trailers for non-trivial assisted commits:

```plain
Assisted-by: <tool>:<model-version>
AI-Scope: <what the tool generated and the prompt or a short prompt summary>
```

Single-line completions, renames, and formatting changes do not need trailers.

Coding agents must also follow [AGENTS.md](AGENTS.md) before changing files,
creating commits, or opening pull requests.

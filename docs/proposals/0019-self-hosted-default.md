# 0019: The self-hosted compiler is `foundationc`

Status: accepted

## User problem

The SDK ships two compilers. `foundationc` is the C++ stage0 compiler; `foundationc-selfhost` is
the compiler written in Foundation, verified to a fixed point and against stage0 on every change.
Users must pick one, and the two still differ:

- The self-hosted compiler refuses freestanding libraries and sends users back to stage0.
- It writes LLVM IR as text and asks an external Clang to compile it.
- It reports errors on one line, without the source excerpt that stage0 prints.
- It has no language server: `foundation-ls` is C++ built on stage0.
- The build of the self-hosted compiler needs stage0 to produce its first stage.

As long as stage0 is the default, the language is implemented in C++ and only mirrored in
Foundation.

## Design

### One compiler

From 1.1.0, `bin/foundationc` in the SDK is the self-hosted compiler. `bin/foundation-ls` is the
language server written in Foundation. `bin/foundationc-selfhost` remains for 1.1 as a link to
`foundationc`, so existing scripts keep working, and is removed in 1.2. Stage0 is no longer part
of the SDK.

### Parity before the switch

The self-hosted compiler must cover everything stage0 does:

- **Freestanding libraries**, through 0015's target selection; no external Clang is needed for
  Foundation code.
- **Objects through the LLVM C API.** The self-hosted compiler builds the module in memory, links
  the runtime bitcode (0018), and writes objects and links with `lld`. `emit-llvm` keeps writing
  textual IR.
- **Diagnostics with source excerpts**, byte-identical to stage0's rendering: location, code,
  message, the source line, and the caret range. The suite compares the error output of both
  compilers for every failing fixture.
- **The `pointerCast has invalid arguments` panic** observed in the self-hosted compiler is
  reproduced, fixed, and covered by a test.
- **Every command and option** documented in `docs/compiler.md`, with the same exit codes.

### Language server in Foundation

`foundation-ls` is rewritten in Foundation on the self-hosted front end. It implements the same
Language Server Protocol surface as today:

- diagnostics, hover, completion, signature help;
- definition, references, rename;
- document and workspace symbols, formatting, semantic tokens, code actions.

The existing LSP test suite runs against the new server and its JSON responses must match.

### Bootstrap

- **Seed:** the previous release's SDK. 1.1.0 is built by the 1.0.2 `foundationc`, then by itself
  until the output reaches a fixed point, as the current stage1, stage2, and stage3 verification
  already does.
- **Rule:** the compiler source of release N must compile with the SDK of release N-1. CI builds
  every change with the previous release's SDK, and fails when the source uses something that
  release cannot compile.
- **Cold bootstrap:** stage0 stays in the repository for the whole of Language 1, as the way to
  build Foundation on a platform with only a C++ compiler, and as a second opinion. The suite also
  runs with stage0, and its outputs must match the self-hosted ones.

### Contents of the SDK

| Path | Content |
| --- | --- |
| `bin/foundationc` | self-hosted compiler |
| `bin/foundation-ls` | language server in Foundation |
| `bin/ld.lld`, `bin/ld64.lld`, `bin/lld-link` | linkers (0015) |
| `lib/` | LLVM and Clang libraries the compiler links |
| `runtime/` | runtime C sources and per-triple bitcode (0018) |
| `std/`, `foundation/` | standard and SDK packages |

## Compatibility

Command lines, exit codes, outputs, diagnostics, and generated artifacts are the same, and the
suite proves it by comparing both compilers. Scripts calling `foundationc-selfhost` keep working
through 1.1. Building the compiler from source needs the previous SDK instead of a C++ compiler,
unless the cold bootstrap path is chosen explicitly.

## Diagnostics

No new codes. Every existing code must be reported by the self-hosted compiler with the same text
and rendering as stage0.

## Implementation

- Self-hosted compiler: freestanding support, LLVM C API object emission and linking, diagnostic
  rendering, the `pointerCast` fix.
- Language server: a new self-hosted package in `compiler/selfhost` sharing the front end.
- Build: CMake bootstraps from a downloaded or configured previous SDK; the stage0 path stays
  behind an explicit option.
- Release workflow: package the self-hosted binaries as `foundationc` and `foundation-ls`; stop
  shipping stage0.
- Documentation: building from source, bootstrap rules, and the compiler reference.

## Tests

- The complete suite on all six release targets with the self-hosted compiler as `foundationc`.
- The same suite with stage0, with matching outputs.
- Error output for every failing fixture is byte-identical between the two compilers.
- The LSP suite against the Foundation language server.
- A build of 1.1.0 from the 1.0.2 SDK reaches a fixed point.
- Every package in the public registry builds with the SDK's `foundationc` and passes its own
  tests.

## Alternatives

- Keep shipping both compilers. Rejected: every change would have to land twice for users, and
  the C++ compiler would remain the reference for a language that can compile itself.
- Drop stage0 from the repository. Rejected for Language 1: a cold bootstrap from C++ protects
  against losing every working binary of a previous release, and the second opinion has already
  found real divergences.

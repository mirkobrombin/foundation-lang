# 0015: Hosted cross targets

Status: accepted

## User problem

A Foundation program can only be built for the machine that runs the compiler. The LLVM backend
always uses the default target triple of the build host. `--triple`, `--cpu`, and `--features`
exist only for `build-library --target freestanding`. The link step for executables and shared
libraries chooses its flags with preprocessor checks compiled into `foundationc`, so a Linux
compiler cannot even describe a Windows or macOS link. Building a Linux aarch64 service from an
x86-64 workstation forces the C backend and an external cross C compiler, which loses the
whole-program optimization the LLVM backend is meant to provide.

## Design

### Commands

`build`, `test --no-run`, `build-library`, `emit-llvm`, and `emit-pii` accept the same target
options on every platform:

```text
--triple <llvm-triple>   LLVM target triple of the produced code
--cpu <name>             target CPU, default "generic"
--features <list>        comma-separated "+feature" and "-feature" entries
--sysroot <path>         root containing the target C library, headers, and system libraries
```

`run` and `test` without `--no-run` reject `--triple` unless the triple matches the build host,
because they execute the result.

Without `--triple`, every command behaves exactly as today: the host triple, the host CPU
baseline, and no sysroot.

### Lock agreement

The triple's operating system must agree with the lock target:

| Triple OS | Lock target |
| --- | --- |
| `linux` | `linux` |
| `darwin`, `macos` | `macos` |
| `windows` | `windows` |
| `none`, `unknown`, `elf` | `freestanding` |

A mismatch reports `FDN8009` before any code generation. The lock never records the triple,
because source selection and resolution depend only on the platform.

### Code generation

The LLVM backend creates its target machine from the requested triple, CPU, and features. The
data layout, pointer width, `usize`, `isize`, calling convention, TLS model, and object format all
follow the triple. Constant folding of `usize` and `isize` uses the target pointer width, already
used for `freestanding`.

The C backend accepts the same options and passes `--target=<triple>`, `-mcpu` or `-march`, the
features, and `--sysroot` to a Clang C compiler. A non-Clang C compiler with `--triple` reports
`FDN8008`.

### Link step

The link plan is selected from the triple at run time instead of from the compiler's own build
host. One table per object format drives executables and shared libraries:

| Triple OS | Linker | Shared library control | Platform libraries |
| --- | --- | --- | --- |
| `linux` | `ld.lld` from the SDK | version script, `-soname` | `pthread`, `dl`, `m` |
| `darwin` | `ld64.lld` from the SDK | exported symbols list, `@rpath` install name | `System`, `ApplicationServices` |
| `windows` | `lld-link` from the SDK | `.def` file, import library | `bcrypt`, `gdi32`, `iphlpapi`, `user32`, `ws2_32` |

`--sysroot` supplies the C runtime objects and system libraries. Without it, a cross link fails
with `FDN8010` and names the missing directory. A native build keeps using the host system
libraries.

Native sources declared by packages compile with the same triple, CPU, features, and sysroot, so
one command produces a consistent set of objects.

### Runtime

The SDK runtime is compiled for the requested triple. Proposal 0018 ships it as bitcode per
supported triple; until then the runtime C sources compile with the target options.

### Examples

```text
foundationc build . -o out/hostnamed \
    --triple aarch64-unknown-linux-gnu --sysroot /opt/sysroots/aarch64
foundationc build-library . -o out/bundle --kind shared \
    --triple x86_64-pc-windows-msvc --sysroot /opt/sysroots/windows
```

Rejected:

```text
foundationc run . --triple aarch64-unknown-linux-gnu          # FDN8011 on an x86-64 host
foundationc build . --triple x86_64-pc-windows-msvc           # FDN8009 with a linux lock
```

## Compatibility

Builds without the new options are unchanged byte for byte. Packages, locks, and the plugin ABI
are unchanged. The freestanding options keep their spelling and meaning; `--target freestanding`
with `--triple` remains valid and becomes one case of this design.

## Diagnostics

- `FDN8009`: the triple's operating system does not match the lock target.
- `FDN8010`: a cross link has no sysroot, or the sysroot lacks the C runtime objects or a
  required system library.
- `FDN8011`: `run` or `test` without `--no-run` received a triple that is not the build host.
- `FDN8005` now applies to every triple whose pointer width is neither 32 nor 64 bits.
- `FDN8006` and `FDN8007` apply to `--cpu` and `--features` on every target.
- `FDN8008` also reports a C backend cross build with a non-Clang C compiler.

## Implementation

- Stage0: option parsing in `main.cpp` for the listed commands; `selectLlvmTarget` for every
  target; the link plan in `driver.cpp` replaces the `_WIN32` and `__APPLE__` branches with a
  table keyed by the triple.
- Self-hosted compiler: the same options, the same lock agreement, and the same link table.
- SDK: `ld.lld`, `ld64.lld`, and `lld-link` ship in `bin/`.
- Documentation: `docs/compiler.md` target section and the getting-started cross build example.

## Tests

- Host build with and without `--triple <host triple>` produces identical objects.
- Linux x86-64 to Linux aarch64 executable with a sysroot; the result is an aarch64 ELF and runs
  under `qemu-aarch64` when available.
- Linux to Windows shared library with a sysroot; the result is a PE DLL with the expected
  exports and import library.
- Each diagnostic above has a failing fixture.
- The C backend cross build produces the same ELF machine type as the LLVM backend.

## Alternatives

- Keep cross builds on the C backend with an external cross compiler. Rejected: it loses the
  LLVM backend's optimizations and keeps a C toolchain mandatory.
- Record the triple in the lock. Rejected: the triple does not change resolution, and one lock
  per triple would split every package's lock for no gain.

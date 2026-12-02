# 0024: Importing C headers

Status: accepted

## User problem

Binding a C library means retyping its declarations by hand: every function, struct, enum value,
and constant macro. A mistake in a field order or an integer width is not detected; it corrupts
memory at run time. Worse, many libraries put part of their API in `static inline` functions and
function-like macros (`g_atomic_int_inc`, `g_object_ref`, `GST_BUFFER_PTS`, `GTK_WIDGET`), which
have no symbol to link against. Today the only way to call them is a C file.

## Design

### Command

```text
foundationc import-c <header>... -o <file.fn>
    [--package <name>] [--include <dir>]... [--define NAME[=VALUE]]...
    [--pkg-config <module>]... [--triple <triple>] [--sysroot <path>]
    [--select <regex>]... [--exclude <regex>]...
```

The command parses the headers with the Clang front end shipped in the SDK, for the given triple and
sysroot (0015), and writes one deterministic Foundation source file. `--pkg-config` adds the
include directories and definitions a module declares. `--select` and `--exclude` filter
declarations by C name; by default only declarations from the named headers are emitted, not from
headers they include.

The generated file starts with a line recording the command, the header digests, and the triple,
so `foundationc import-c --check <file.fn>` can verify it is current.

### Mapping

| C | Foundation |
| --- | --- |
| function | `extern c fn` with the C name after `as` |
| variadic function | variadic import (0023) |
| struct, union, bitfield, flexible array | `@layout(c)` struct or union (0022) |
| opaque struct | `@opaque struct` usable only behind raw pointers |
| enum | a `u32` or `i32` type alias plus one constant per enumerator, with the C width |
| `typedef` | type alias |
| function pointer type | direct C function-pointer type |
| object-like macro with a constant integer, float, or string value | constant |
| global variable | `extern c var` (0023) |
| `static inline` function | `extern c fn` bound to a generated inline shim, see below |
| function-like macro whose body is one C expression | a Foundation `inline` function when the expression translates without loss, otherwise reported |

Names follow Foundation visibility. A public C name becomes an exported Foundation name in upper
camel case, splitting on underscores: `g_object_new` becomes `GObjectNew`, `GST_BUFFER_FLAG_LIVE`
becomes `GstBufferFlagLive`. The original C name is always kept after `as`, so linking does not
depend on the Foundation name. A collision after conversion keeps the first name in declaration
order and suffixes later ones with `_2`, `_3`, and so on, reported in the summary.

Pointers map to raw pointers. `const` maps to `*const`. `char *` maps to `*u8`, not to `String`,
because the header cannot state ownership or encoding. Hand-written safe wrappers in the same
package turn these into `String`, owners, and `Result`.

### Inline functions and macros without symbols

For each referenced `static inline` function the generator emits a declaration bound to a private
symbol:

```foundation
@inline_c("glib.h", "g_atomic_int_inc")
extern c fn GAtomicIntInc(atomic *i32) void as fdn_inline_glib_g_atomic_int_inc
```

At build time the toolchain compiles one translation unit per package that includes the recorded
headers and defines each private symbol as a call to the inline function, using the SDK's Clang
with the target triple. With the LLVM backend this unit is compiled to bitcode and linked into the
same LTO module as the package, so the call inlines completely. With the C backend it becomes one
more object. The user never writes or sees this C: it is generated, cached by content digest, and
removed with the build directory.

Function-like macros that expand to one expression and can be typed from their uses in the headers
are emitted the same way. Macros that cannot be typed, or that expand to statements, declarations,
or token pasting, are listed in the summary as skipped with the reason.

### Summary

The command prints a summary: emitted declarations, skipped macros with reasons, renamed
collisions, and declarations whose layout depends on definitions that differ across the
requested triples.

### Packages

A package may commit the generated file like any source file. The registry can host binding
packages such as `glib`, `gobject`, `gstreamer`, `gdk-pixbuf`, `pam`, and `drm`, so consumers depend
on one tested binding instead of regenerating it.

## Compatibility

Purely additive. `@inline_c` and `@opaque` are new compiler-known attributes. Generated files are
ordinary Foundation source and compile with any 1.1 compiler. The SDK grows by the Clang front-end
library, already required by 0015 and 0018 for cross targets and the runtime bitcode.

## Diagnostics

- `FDN8012`: a header cannot be parsed; Clang's own diagnostic is attached.
- `FDN8013`: `--check` found a generated file that no longer matches its headers.
- `FDN2520`: an `@inline_c` declaration whose recorded header or function is not available at build
  time.
- Skipped macros are reported in the summary, not as diagnostics, because skipping is expected.

## Implementation

- Stage0 and the self-hosted compiler: the `import-c` command over the Clang C API (`libclang`);
  the self-hosted compiler reaches it through the same C ABI facilities it offers its users
  (0022, 0023).
- Build pipeline: collection of `@inline_c` declarations, the generated translation unit, its
  digest cache, and LTO integration.
- SDK: the Clang front-end library and its resource headers.
- Documentation: a guide that binds GLib from scratch.

## Tests

- Importing `glib.h`, `gst/gst.h`, `gdk-pixbuf/gdk-pixbuf.h`, `security/pam_modules.h`,
  `xf86drm.h`, and `linux/input.h` succeeds; the generated layouts match Clang on every supported
  triple.
- A program calls `g_atomic_int_inc` and `g_object_ref` through generated inline shims; with the
  LLVM backend the optimized object contains no call to the shim symbol.
- `--check` reports a changed header.
- Output is byte-identical across two runs and across hosts for the same triple and sysroot.
- A GLib-based package and a PAM module build from generated bindings with no C file in the
  project.

## Alternatives

- Translate headers on every build without committing output. Rejected: builds would depend on
  the presence of development headers and change silently when they change; a committed file is
  reviewable, and `--check` keeps it honest.
- Require hand-written bindings for inline functions. Rejected: that is the C file this proposal
  removes, spelled differently.

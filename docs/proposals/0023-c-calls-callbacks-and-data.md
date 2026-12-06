# 0023: C calls, callbacks, and data symbols

Status: accepted

## User problem

The C boundary accepts scalars, Strings, pointers, and direct function pointers, one fixed-arity
call at a time. Real system libraries need more, and every gap forces a C file:

- `ioctl`, `fcntl`, `open`, `g_object_new`, and `g_signal_emit` are variadic.
- `clock_gettime`-style APIs and graphics libraries pass and return small structs by value.
- GLib, GStreamer, libdrm, and PAM take a C function pointer plus a `void *user_data`, often with a
  `GDestroyNotify`, and call back later. A Foundation closure cannot be passed.
- GLib log handlers and similar callbacks receive a `va_list`.
- GStreamer plugins and gdk-pixbuf loaders are found through exported data symbols such as
  `gst_plugin_desc`, not through functions.
- `environ`, `stdin`-like globals, and thread-local variables exported by libraries cannot be read.
- Import names beginning with `_`, such as `__errno_location`, are rejected because the rule meant
  for generated headers also applies to imports.

## Design

### By-value structs

A `@layout(c)` struct (0022), or a struct with the existing checked C layout, may be passed and
returned by value across `extern c` imports and exports. The compiler applies the target C calling
convention, including register classification and hidden return pointers. Such a call is safe when
every field is a machine scalar or a nested by-value struct; a field that is a raw pointer makes the
declaration unsafe, as today.

### Variadic imports

```foundation
extern c fn ioctl(fd i32, request u64, ...) i32 as ioctl
```

`...` may end the parameter list of a bodyless `extern c fn`. Every call is unsafe. Each extra
argument must be a machine scalar, a raw pointer, a direct C function pointer, or a by-value C
struct. The compiler applies C default argument promotions: `i8`, `i16`, `u8`, `u16`, and `bool`
become `i32`, and `f32` becomes `f64`. A call passing a String, owner, slice, or closure is
rejected.

### Variadic exports and `va_list`

`CVarArgs` is a compiler type for the C variadic argument list. An exported definition may end with
`args ...CVarArgs`:

```foundation
extern c fn FoundationLog(level i32, format *const u8, args ...CVarArgs) void as sample_log {
    // SAFETY: the C caller passes one i32 after the format.
    unsafe {
        const code = args.Next<i32>()
        record(level, code)
    }
}
```

A parameter of type `CVaList` receives a C `va_list` value, as in GLib's `g_logv` handlers. Both
types provide `Next<T>()`, valid only in `unsafe`, for the promoted types listed above.
`CVaList.Copy()` mirrors `va_copy`. Neither can be stored or returned.

### Callbacks with user data

`cCallback<F>(closure)` builds a C callback from a Foundation closure. `F` is a direct C
function-pointer type with exactly one `*void` parameter, which carries the user data. When `F` has
several `*void` parameters, the call names the right one by position, starting at one:
`cCallback<F>(closure, userData = 2)`.
The closure takes the other parameters, in order, and returns the same result type.

```foundation
const value i32 = 41
const tick = cCallback<extern c fn(*void) i32>(fn() i32 capture(value) {
    value + 1
})
```

The result is `own CCallback<F>`. It owns the boxed closure and exposes, as safe read-only fields:

- `Function F`: a compiler-generated trampoline;
- `Data *void`: the boxed environment;
- `Destroy extern c fn(*void) void`: frees the box, for `GDestroyNotify`-style parameters.

An owner can hand it to C in three ways:

- Borrowed: pass `Function` and `Data` while the `CCallback` value is alive. Dropping it frees the
  box, so the C side must not call it afterwards.
- Transferred: `$tick.IntoNative()` consumes the owner and returns the three values. C becomes
  responsible for calling `Destroy` exactly once. APIs such as `g_signal_connect_data` use a
  separately typed wrapper when the native destroy callback takes additional arguments.
- Single invocation: `$tick.IntoNativeOnce()` transfers `Function` and `Data` to a native API that
  guarantees one invocation. The trampoline releases the environment after it returns.

The trampoline enters a native boundary frame, runs the closure, and returns its value. A panic in
the closure stays fatal, as for every native callback today. Captures follow the closure rules: an
`own` capture moves into the box, a copy capture is copied, and an edit capture is rejected because
the box outlives the current scope.

### Data symbols

Exported constant data:

```foundation
export c const pluginDesc GstPluginDesc as gst_plugin_desc = GstPluginDesc {
    MajorVersion = 1
    MinorVersion = 24
    Name = cString("sampleaudio")
    Init = pluginInit
}
```

The initializer must be a compile-time constant: literals, `cString`, `null`, direct C function
pointers, nested C-layout struct literals, and fixed arrays of these. `export c var` declares
mutable exported data, accessed only in `unsafe`. `@section("name")` places either one in a named
object section.

Imported data:

```foundation
extern c var environ **u8 as environ
@threadlocal
extern c var currentError i32 as library_thread_error
```

Reading or writing imported data, and taking its address with `addressOf`, is valid only in
`unsafe`.

### Import symbol names

The symbol after `as` in a bodyless import may be any valid C identifier, including names that
begin with `_` and names reserved in generated headers. The restrictions on exported symbols stay
unchanged, because they protect generated headers.

## Compatibility

Existing declarations keep their meaning. `CVarArgs`, `CVaList`, `CCallback`, `cCallback`, and
`export c` are new names reserved by the compiler. A package that declares a type or function with
one of these names keeps it through its qualified import. PII records variadic imports, by-value
struct conventions, callbacks, and data symbols under a new ABI minor.

## Diagnostics

- `FDN2510`: a variadic argument of a type without a C representation.
- `FDN2511`: `...` on a declaration that is not the last parameter of an `extern c fn`, or
  `CVarArgs` outside an exported definition.
- `FDN2512`: `cCallback` with a function type that has no `*void` parameter, an ambiguous one
  without `userData`, or a closure whose signature does not match.
- `FDN2513`: a `cCallback` closure with an edit capture.
- `FDN2514`: an exported data initializer that is not a compile-time constant.
- `FDN2515`: `CVarArgs` or `CVaList` stored, returned, or captured.
- The existing unsafe-context diagnostic covers variadic calls, `Next`, imported data, and
  mutable exported data.

## Implementation

- Parser and FIR: `...`, `export c const`, `export c var`, `extern c var`, `@threadlocal`,
  `@section`, and the builtin types.
- Both backends: the target calling convention for by-value structs and variadic calls, trampoline
  generation per callback type, and data symbol emission. The C backend emits `va_list` handling
  through `<stdarg.h>`; the LLVM backend uses `va_start`, `va_arg`, `va_copy`, and `va_end`
  intrinsics.
- Runtime: callback box allocation and release through the existing allocation functions.
- Self-hosted compiler and PII: the same surface.

## Tests

- By-value struct calls against a C reference library for each supported triple, including
  structs passed in registers and through hidden pointers.
- `ioctl` with an integer and with a pointer argument; `g_object_new` with property pairs.
- A GLib main loop runs `g_idle_add_full` and `g_timeout_add_full` with transferred callbacks; the
  destroy notify runs exactly once.
- A borrowed callback dropped before use is reported by a native test that checks the box was
  freed and not called afterwards.
- A GStreamer plugin written entirely in Foundation is loaded by `gst-inspect-1.0`.
- A gdk-pixbuf loader written entirely in Foundation loads an image.
- `__errno_location` is importable and returns the thread's errno.
- Each diagnostic has a failing fixture.

## Alternatives

- Generic closures to C through a global table. Rejected: it needs locking, leaks under transfer,
  and cannot honour `GDestroyNotify`.
- A Foundation `printf`-style API instead of variadic imports. Rejected: the variadic functions
  that matter are system calls and library constructors, not formatting.

# 0016: Inline frames

Status: accepted

## User problem

Every Foundation function calls `fdn_frame_enter` on entry and `fdn_frame_leave` on every exit.
Each call reads or writes one thread-local pointer and fills six fields. In position-independent
code the thread-local access also goes through `__tls_get_addr` or a TLS descriptor. Small hot
functions, such as accessors, comparison callbacks, and per-sample audio code, spend more time in
these two calls than in their own bodies. Neither the C nor the LLVM backend can inline them,
because the current frame pointer is a `static` variable inside the runtime.

## Design

### Runtime symbol

The runtime defines the current frame as an external thread-local variable with hidden
visibility:

```c
extern FDN_THREAD_LOCAL fdn_frame *fdn_frame_current_slot;
```

Hidden visibility keeps each executable or shared library with its own chain, exactly as today:
the version script and the exported symbol list already localize every `fdn_*` symbol. Frame
chains across a library boundary keep using the native boundary marker.

`fdn_frame_enter`, `fdn_frame_enter_native`, and `fdn_frame_leave` remain defined, unchanged in
behaviour, for code built by earlier 1.x compilers.

### Generated code

On entry, generated code stores the static fields with one aggregate store, links the frame, and
publishes it:

```text
frame.previous = fdn_frame_current_slot
frame.package_name, function_name, source_file, line, column, native_boundary = constants
fdn_frame_current_slot = &frame
```

On exit it checks the chain and restores it:

```text
if fdn_frame_current_slot != &frame: cold path, fdn_panic_cstr("invalid frame chain")
fdn_frame_current_slot = frame.previous
```

The check stays, so a corrupted chain is still reported at the same place. Its branch is marked
unlikely and its call is `cold` and `noreturn`.

The thread-local access model follows the output:

| Output | Model |
| --- | --- |
| executable | local-exec |
| static library, position-independent | TLS descriptors where the target supports them (0015), otherwise general dynamic |
| shared library | TLS descriptors where supported, otherwise general dynamic |

### Freestanding

Under `freestanding` the frame chain lives in the context returned by `fdn_hook_context`, not in a
thread-local variable. Generated freestanding code keeps calling `fdn_frame_enter` and
`fdn_frame_leave`, because inlining would duplicate the hook call at every entry and exit.

### Leaf functions

A function whose body contains no call, no checked operation, no panic, and no operation that can
fail cannot appear in a trace except as the innermost frame of a fault that cannot happen. The
compiler omits its frame entirely. This is only an optimization of generated code: the source
semantics and every observable trace are identical.

## Compatibility

This is an addition to ABI 1. Objects built by a 1.0 compiler still call the out-of-line
functions, which keep updating the same slot, so mixed objects in one executable share a
consistent chain. The C header gains one declaration. No source changes.

## Diagnostics

None.

## Implementation

- Runtime: `core.c` renames `fdn_current_frame` to the hidden external `fdn_frame_current_slot`
  and declares it in `runtime_core.h`.
- Stage0 C backend: entry and exit sequences in `codegen.cpp`; leaf frame omission.
- Stage0 LLVM backend: the same sequences with `thread_local` globals and the access model table.
- Self-hosted compiler: `llvm_emit_function.fn` and the C emitter mirror stage0.
- Documentation: the runtime ABI section of `docs/compatibility.md`.

## Tests

- Panic traces from nested calls, closures, tasks, and native callbacks are byte-identical to 1.0.
- An object built by the 1.0 compiler linked with one built by 1.1 produces a single correct
  chain in a panic trace.
- Generated objects for executables contain no call to `fdn_frame_enter` or `fdn_frame_leave`;
  shared libraries on Linux x86-64 contain no reference to `__tls_get_addr`.
- A leaf function emits no frame, and a function that calls anything still does.
- Freestanding archives still call the hook-based functions.
- Every kernel of the benchmark suite (0018) is at least as fast with inline frames.

## Alternatives

- Keep calls and rely on LTO to inline them. Rejected: LTO cannot inline across the runtime's
  version script boundary in shared libraries, and the C backend has no LTO for the runtime when
  consumers link prebuilt archives.
- Drop the chain and use DWARF unwinding for traces. Rejected: traces must work without debug
  information, on every target, and inside native callbacks.

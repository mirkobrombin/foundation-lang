# 0028: The runtime in Foundation, linked by use

Status: accepted

## User problem

Every Foundation program links the SDK runtime: about 25,000 lines of C in `runtime/src`, covering
frames and panics, strings and bytes, tasks, channels, the reactor, the blocking pool, processes,
terminals, the file system, networking, crypto providers, plugins, and desktop integration.

- A small command that only reads a file still carries the reactor, the pool, and the process
  layer, because the runtime is one archive with internal references between its parts.
- The runtime is the largest piece of C in the project. It cannot use Foundation's ownership
  checks, contracts, or tests, and every bug in it is a memory-safety bug.
- Porting Foundation to a new target means porting C code that the compiler does not check.

## Design

### What stays below the language

A minimal core remains intrinsic, emitted by the compiler as code rather than linked from C:

| Part | Form |
| --- | --- |
| process entry, arguments, environment, exit | compiler-emitted entry for each target |
| frame chain, location writes, panic and trace | inline sequences from 0016 and 0017, panic path in Foundation |
| allocation | `std.alloc` from 0026 over the target's system allocator or the freestanding hook |
| system calls | the `syscall` intrinsic and `std.os.linux` from 0025; the platform API on macOS and Windows |
| atomics and thread-local storage | `Atomic<T>` from 0026 and `@threadlocal` from 0023 |

### Everything else is library code

Each remaining area becomes a Foundation package in `std`, compiled with the program like any other
dependency:

| C file today | Foundation package |
| --- | --- |
| `task.c`, `channel.c`, `cancellation.c` | `std.concurrent` executor, channels, select, cancellation |
| `reactor.c`, `blocking.c`, `pool.c` | `std.concurrent.reactor` over epoll, kqueue, and IOCP; the blocking pool |
| `process.c`, `pty_*.c`, `process_stream_*.c`, `terminal.c` | `std.process`, `std.terminal` |
| `fs_host.c`, `watch.c` | `std.fs` |
| `net.c` | `std.net` |
| `parse.c`, `core_print.c`, `runtime.c` | `std.text`, `std.format`, `std.bytes` |
| `crypto.c` | `std.crypto` over the provider packages |
| `plugin.c`, `plugin_sandbox.c`, `resiliency.c`, `desktop.c` | `std.plugin`, `foundation.worker`, `std.desktop` |

Where a C library is still required, such as OpenSSL for TLS, it is reached through `import-c`
(0024) from a package, not from runtime C.

### Linked by use

The standard library is compiled as bitcode with the program and optimized with link-time
optimization (0018). Code the program does not reach is not in the binary. A program without
`task`, `spawn`, or channels contains no executor and no reactor. A program that never starts a
process contains no process layer.

The C backend compiles the same Foundation sources to C with the program, so it keeps the same
behaviour without a prebuilt runtime archive.

### Freestanding

Freestanding programs use the same packages with the hook-based allocator and context. The hook
interface in `freestanding.h` is generated from Foundation declarations instead of written by hand.

### Native ABI

The exported runtime symbols that ABI 1 promises (`fdn_frame_enter`, `fdn_frame_leave`, the
checked arithmetic entries, the string and bytes functions used by generated headers, and the
plugin ABI) remain exported with the same signatures. They are implemented in Foundation with
`export c fn` and kept for objects built by 1.0 compilers.

## Compatibility

Source, packages, locks, the plugin ABIs, and ABI 1 symbols are unchanged. Program behaviour is
unchanged: scheduling order guarantees, channel semantics, cancellation, panic messages, and traces
are covered by the existing conformance suites. Binaries become smaller; none becomes larger.

## Diagnostics

None new. Failures inside the former runtime report Foundation frames instead of a native
boundary.

## Implementation

- Order: allocation and panic first; then text, bytes, and format; then fs and process; then the
  executor, channels, and reactor; then net, crypto, plugins, and desktop. Each step deletes the
  matching C file in the same change.
- Stage0 and the self-hosted compiler link the standard library packages instead of
  `libfoundation_runtime`.
- `runtime/include` shrinks to the generated public ABI header and the generated freestanding hook
  header.
- The D6 gate counts the runtime: the SDK contains no C written by the project.

## Tests

- The full conformance, panic, trace, task, channel, select, process, network, and plugin suites
  pass unchanged on both backends and on Linux, macOS, and Windows.
- A program built by 1.0.2 links and runs against the 1.1 runtime symbols.
- Size gate: a program without tasks contains no executor or reactor symbols; every example binary
  is no larger than with 1.0.2.
- Every kernel of the benchmark suite (0018), with channel throughput, reactor wake latency, and
  process spawn added, is at least as fast as with 1.0.2.

## Alternatives

- Keep the C runtime and split it into smaller archives. Rejected: the code stays unchecked C, and
  the archive boundaries would still pull in more than a program uses.
- Remove the runtime entirely and require a user-chosen executor library. Rejected: tasks,
  channels, and `select` are language features with defined semantics, so the standard library
  must provide them.

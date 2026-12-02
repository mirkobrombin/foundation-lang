# 0025: Linux system interface

Status: accepted

## User problem

Foundation programs reach the Linux kernel only through the operations the standard library
already wraps: files, directories, processes, TCP, and a few others. Everything else an operating
system service needs is missing:

- netlink and uevents;
- mounts and namespaces;
- `pidfd` and `signalfd`;
- `ioctl` on devices;
- passing file descriptors over Unix sockets;
- `inotify`, `epoll`, `timerfd`, and `eventfd`;
- capabilities and `landlock`.

Each package that needs one of them, such as device, login, and power management services,
carries a C file that wraps the system call and converts errno. The same wrappers
are written again in several packages, each with its own error mapping.

## Design

### System call intrinsic

`syscall(number usize, arguments...) isize` performs a raw Linux system call on `x86_64` and
`aarch64`, with up to six `usize`-compatible arguments: integers, raw pointers, and file
descriptors. It is valid only in `unsafe` and only when the target is `linux`. The result follows
the kernel convention: a value between `-4095` and `-1` is a negated errno.

The LLVM backend emits the system call instruction inline with the architecture's register
convention. The C backend emits the same sequence through inline assembly. No C library function
is involved, so the intrinsic also works in statically linked and freestanding Linux code.

A string literal in place of the number names the call: `syscall("openat", ...)`. The compiler
holds the number of every call for each supported architecture, generated from the kernel UAPI
headers, and substitutes the one for the architecture being built. The C backend emits both
numbers and lets the target compiler select one, so the same generated C builds for either
architecture.

### `std.os.linux`

A new standard package, written in Foundation on the intrinsic, the layouts of 0022, and the calls
of 0023. Its surface is safe; `unsafe` stays inside the package.

| Area | Contents |
| --- | --- |
| descriptors | `Fd` owner that closes on drop, `Dup`, `Fcntl` flags, `Pipe`, `Read`, `Write`, `Pread`, `Pwrite`, vectored IO |
| devices | typed `Ioctl` helpers taking `@layout(c)` structs, `Mmap`, `Munmap`, `Mprotect` |
| sockets | Unix, netlink, and packet sockets, `SendMessage` and `ReceiveMessage` with ancillary data, descriptor passing (`SCM_RIGHTS`), credentials (`SCM_CREDENTIALS`) |
| netlink | message builder and parser, route and generic netlink families, kobject uevents |
| events | `Epoll`, `Timerfd`, `Eventfd`, `Signalfd`, `Inotify`, `Fanotify` |
| processes | `Pidfd` open, send signal, wait; `Clone3` flags; `Prctl`; `Setns`, `Unshare` |
| mounts | `Mount`, `Umount2`, the new mount API (`FsOpen`, `FsConfig`, `FsMount`, `MoveMount`), `PivotRoot` |
| security | capability sets, `NoNewPrivs`, seccomp filters, `landlock` rulesets |
| identity | `Getuid` family, `Setresuid`, `Setgroups` |
| time | `ClockGettime`, `ClockNanosleep` |

Errors are one enum, `Errno`, with one variant per kernel error and an `Unknown(i32)` fallback.
Every fallible function returns `Result<T, Errno>`. Conversions to the existing `std.fs.HostError`
and `std.net` errors are provided, so higher-level code keeps its current error types.

Blocking calls are marked `@blocking` and run through the existing task suspension points. Event
sources (`Epoll`, `Signalfd`, `Inotify`, netlink sockets) can be registered with the runtime
reactor, so a service waits on them without a dedicated thread.

### macOS and Windows

`std.os.darwin` and `std.os.windows` start with the calls the standard library itself needs and
grow on demand. They follow the same rules: a safe surface, typed errors, no C in the package. On
those targets they call the system libraries through `extern c`, because neither platform
promises a stable system call interface.

### Existing standard packages

`std.fs`, `std.process`, `std.net`, and `std.time` keep their APIs. Their Linux implementations
move from C runtime sources to `std.os.linux`, so the runtime C shrinks to what freestanding,
allocation, and startup need.

## Compatibility

Additive. Existing packages keep working; their C files can be removed as they move to
`std.os.linux`. The `syscall` intrinsic name is reserved.

## Diagnostics

- `FDN2530`: `syscall` outside `unsafe`, with more than six arguments, or with an argument that is
  not a machine integer, raw pointer, or `Fd`.
- `FDN2531`: `syscall` or an `std.os.linux` import under a target other than `linux`.

## Implementation

- Compiler: the intrinsic in both backends for `x86_64` and `aarch64`, and the target checks.
- Standard library: `std.os.linux` in Foundation, with generated constants and layouts from the
  kernel UAPI headers.
- Runtime: Linux C sources are replaced by `std.os.linux` calls, keeping exported runtime
  functions for ABI 1 compatibility.
- Tests run on Linux `x86_64` natively and on `aarch64` under QEMU user emulation in CI.

## Tests

- Each wrapped call has a test of its success path and of at least one errno path.
- Descriptor passing between two processes over a Unix socket.
- A netlink route dump lists the loopback interface; a uevent socket receives a synthetic uevent
  in a user namespace.
- `pidfd` wait reports the child's exit status; `signalfd` receives `SIGUSR1`.
- Mount, `pivot_root`, and `setns` in a user and mount namespace.
- A landlock ruleset denies access outside the allowed tree.
- The standard library builds for Linux with no C runtime sources beyond allocation, startup,
  and freestanding support, and passes its existing tests.

## Alternatives

- Call libc wrappers through `extern c`. Accepted for macOS and Windows, rejected for Linux: libc
  lacks wrappers for many current system calls, maps errors through a thread-local, and is not
  available under `freestanding`.
- Keep per-package C helpers. Rejected: it is the duplication this proposal removes.

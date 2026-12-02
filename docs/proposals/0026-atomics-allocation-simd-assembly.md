# 0026: Atomics, fallible allocation, SIMD, and inline assembly

Status: accepted

## User problem

Four kinds of code still have to leave Foundation:

- **Shared counters and lock-free queues.** Foundation has no atomic types, so reference counts
  and queue indices call `g_atomic_int_inc` and similar functions from GLib.
- **Allocation that must not abort.** Every allocation failure panics. A network pool, a media
  buffer, or a service under memory pressure must refuse one request and keep running, so it calls
  `g_try_realloc_n` or `malloc` directly.
- **Signal processing.** Audio, image, and FFT kernels need explicit vector operations to reach the
  speed of the C code they replace.
- **Special instructions.** Cache maintenance, memory barriers on device registers, CPU feature
  queries, and freestanding startup code need single instructions that no library exposes.

## Design

### `std.atomic`

```foundation
struct Counter {
    Value Atomic<u32>
}

fn retain(&counter Counter) void {
    discard counter.Value.Add(1, .Relaxed)
}
```

`Atomic<T>` is a compiler-known generic type for `T` in the fixed-width integers, `bool`, `isize`,
`usize`, and raw pointers. Its operations take an explicit `Ordering`:

| Ordering | Meaning |
| --- | --- |
| `Relaxed` | atomicity only |
| `Acquire` | for loads |
| `Release` | for stores |
| `AcquireRelease` | for read-modify-write |
| `SequentiallyConsistent` | total order |

The operations are:
- `Load` and `Store`;
- `Swap` and `CompareExchange` (strong and weak);
- `Add`, `Subtract`, `And`, `Or`, `Xor`, `Min`, and `Max`, each returning the previous value.

Integer `Add` and `Subtract` wrap, matching hardware atomics and C. That is the one exception to
checked arithmetic, and it is visible in the method names. `std.atomic.Fence(ordering)` provides
fences.

`Atomic<T>` has the size and alignment of `T` and a C layout, so it can sit inside `@layout(c)`
structs shared with C. It is safe to use from several tasks because every access is atomic. An
invalid ordering, such as `Release` on a `Load`, is a compile error.

### Fallible allocation

Allocation failure keeps panicking by default. These additions return an error instead:

| Operation | Result |
| --- | --- |
| `tryNew(value)` | `Result<own T, AllocationError>` |
| `values.TryReserve(count)` on growable collections and buffers | `Result<void, AllocationError>` |
| `values.TryPush(value)`, `text.TryAppend(value)` | `Result<void, AllocationError>` |
| `std.alloc.TryAllocate(size, alignment)`, `TryResize`, `Free` (unsafe, raw) | `Result<*void, AllocationError>` |

`AllocationError` has the variants `OutOfMemory` and `SizeOverflow`. On failure, the collection,
buffer, or text keeps its previous contents and capacity. Size computations that overflow report
`SizeOverflow` instead of panicking.

### `std.simd`

`Vector<T, N>` is a compiler-known value type for `T` in the machine numeric types and `N` a power
of two from 2 to 64. It provides:

- construction: `Splat`, from a fixed array, and from a slice at an offset with a bounds check;
- element-wise arithmetic and comparison: wrapping for integers, IEEE for floats, named as in
  `std.atomic`;
- `Select`, `Shuffle` with constant indices, and `Min` and `Max`;
- horizontal `Sum`, `Product`, `ReduceMin`, and `ReduceMax`;
- `FusedMultiplyAdd`, `Sqrt`, and conversions between element types;
- storing to a fixed array or to a slice at an offset with a bounds check.

The LLVM backend lowers vectors to LLVM vector types, so the target's best instructions are chosen
for the `--cpu` and `--features` selected (0015). The C backend lowers them to Clang and GCC vector
extensions, and to element loops for other compilers. Results are identical on every backend.

### Inline assembly

```foundation
// SAFETY: dmb ish orders the preceding stores before the doorbell write.
unsafe {
    asm("dmb ish", clobbers = ["memory"])
}
```

`asm(template, inputs = [...], outputs = [...], clobbers = [...], options = [...])` is valid only in
`unsafe`, under an `@target` that names the architecture. Operands bind Foundation locals to
register classes with the LLVM constraint spelling. Template, constraints, and clobbers must be
literals. The C backend emits GCC-style extended assembly. This is the last resort: atomics,
fences, SIMD, and `syscall` cover the common cases without assembly.

## Compatibility

Additive. `Atomic`, `Ordering`, `Vector`, `tryNew`, `asm`, and the `Try*` methods are new names
reserved by the compiler or added to the standard library. User types with the same names keep
working through their qualified imports.

## Diagnostics

- `FDN2540`: an `Atomic<T>` for an unsupported `T`, or an ordering that the operation does not
  accept.
- `FDN2541`: a `Vector<T, N>` with an unsupported `T` or `N`, or a `Shuffle` index that is not
  constant or is out of range.
- `FDN2542`: `asm` outside `unsafe`, without an architecture `@target`, or with a non-literal
  template, constraint, or clobber.
- Fallible allocation adds no diagnostics: `Result` must-use already applies.

## Implementation

- Compiler: `Atomic`, `Vector`, and `asm` in both backends and the self-hosted compiler, with C
  layout and PII records for `Atomic` fields.
- Runtime: fallible allocation entry points beside the existing aborting ones.
- Standard library: `std.atomic`, `std.simd`, `std.alloc`, and the `Try*` methods on collections,
  bytes, and text.

## Tests

- A multi-task stress test of `Atomic<u32>` reference counting with 40,000 retain and release pairs
  per task ends at zero.
- `CompareExchange` builds a lock-free stack that passes the same stress test.
- `TryReserve` with an impossible size returns `SizeOverflow`. Under an allocation limit it
  returns `OutOfMemory`, and the collection keeps its contents.
- `std.simd` results match scalar loops for every element type and width on both backends.
- The FFT kernel of the benchmark suite (0018) written with `std.simd` is at least as fast as a
  C reference compiled with the same optimization level.
- `asm` with a fence compiles for `x86_64` and `aarch64` and is rejected without `unsafe`.
- A connection pool with reference-counted entries and a fallible growable queue uses `Atomic`
  and `TryReserve` with no external atomic or allocation calls.

## Alternatives

- Keep using library atomics through `import-c`. Rejected: atomics are a language concern that
  ordering rules and the optimizer must understand.
- Make allocation fallible everywhere. Rejected: it would turn every expression that allocates
  into a `Result` for no benefit to most programs. Opt-in methods put the cost only where it is
  needed.

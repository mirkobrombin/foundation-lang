# 0017: Location writes only where they can be observed

Status: accepted

## User problem

Generated code stores the current line and column into the frame before almost every expression
and statement. The values are read only by a panic, by a trace capture, or by a native callback
that inspects the chain. A loop body of ten simple statements performs twenty stores that nothing
reads unless something fails. In the C backend these stores also block vectorization, because the
frame is visible through a thread-local pointer.

## Design

### Observation points

A location is observable only at these points:

1. a call to a Foundation function, closure, task body, or native function, because the callee
   can panic or capture a trace;
2. a checked operation that can fail: arithmetic overflow, division by zero, shift range,
   index and slice bounds, narrowing conversion, `Option` and `Result` unwraps, contract checks;
3. an explicit `panic`;
4. `spawn`, channel operations, and `select`, which can suspend and be traced.

### Placement

- Before a call, the compiler stores the call's location unless the frame already holds that
  location on every path reaching the call within the same function.
- For a checked operation, the location is stored only on the failure path, immediately before
  the panic call. The success path performs no store.
- Line and column are stored together as one 64-bit store, line in the high half, so each
  observation costs one instruction.

The frame layout does not change: `line` and `column` stay adjacent `uint32_t` fields, and the
combined store writes both in their existing positions for the target's byte order.

### Result

A loop that only computes with checked arithmetic and indexing performs no location store per
iteration. A trace taken at any observation point reports exactly the same line and column as in
1.0.

## Compatibility

No source, package, or ABI change. Traces are identical. Code inspecting frames from C through
the documented runtime header sees the same fields and the same values at every point where it
can run.

## Diagnostics

None.

## Implementation

- Stage0 C backend: `emitLocation` callers in `codegen.cpp` move to call sites and failure paths;
  a per-function analysis tracks the last stored location.
- Stage0 LLVM backend: `setLocation` keeps attaching the debug location to every instruction but
  emits the frame store only at observation points.
- Self-hosted compiler: the same changes in the C emitter and `llvm_emit_*.fn`.

## Tests

- The full panic and trace conformance suite is byte-identical to 1.0 on both backends.
- A new fixture panics at every observation kind listed above, from inside loops, branches,
  `defer` blocks, and closures, and checks each reported line and column.
- Generated code for an arithmetic and indexing loop contains no frame store inside the loop.
- Every kernel of the benchmark suite (0018) is at least as fast as with 1.0.2.

## Alternatives

- Derive locations from the return address and debug tables. Rejected: it requires debug
  information at run time and does not work in stripped binaries or freestanding images.
- Store only the line. Rejected: traces and diagnostics report columns today and must not lose
  them.

# 0032: Thread-local and task-local variables

Status: accepted

## User problem

Foundation has no package-level mutable state. Code that must reach per-context state without an
argument cannot be written safely:

- A retained-mode UI toolkit keeps its widget store on the UI thread and exposes free
  constructors such as `NewButton()`.
- A server keeps a request identifier, a deadline, or a tracing span for the request a task is
  serving, and its logging calls must see it without threading it through every signature.
- A worker keeps a cache that belongs to its own thread.

`@threadlocal` applies only to C data symbols, which must have a C representation (`FDN2500`).
`addressOf` rejects managed places (`FDN2506`). `std.shared.Shared<T>` keeps its handle private
and gives read access only.

## Design

Two package-scope declarations, with distinct meanings:

```foundation
@threadlocal
var Store UiStore = NewUiStore()

@tasklocal
var Request RequestContext = RequestContext {}
```

### Thread-local

`@threadlocal var` gives each operating-system thread its own value. The value never leaves the
thread that created it, so its type does not need to be transferable. A task that is moved to
another thread sees that thread's value. Use it for state owned by a thread: a UI toolkit, a
per-worker cache, a native handle with thread affinity.

### Task-local

`@tasklocal var` gives each task its own value. The value lives in the task, survives every
suspension, and follows the task to whatever thread runs it. Every `spawn` starts with no
task-local values: children do not inherit or share their parent's values. Code that runs outside
any spawned task, such as `main`, uses the root task of its thread. Because a task has no
thread affinity, the declared type must be transferable (`FDN2185`). Use it for request context,
logging and tracing scopes, and per-operation state.

Thread-local and task-local are different from executor-local state. An executor may run on one
thread or a pool. Foundation does not offer executor-local variables: a task that needs state
bound to its executor should use a task-local value.

### Access

A thread-local or task-local variable is not a value. It cannot be read, assigned, moved,
borrowed, or passed. It is reached only through two visitors whose borrows end when the visitor
returns:

```foundation
const count = Store.With(fn(store UiStore) i32 { store.Count })

Store.Edit(fn(&store UiStore) void {
    store.Count = store.Count + 1
})
```

`With(visitor fn(T) R) R` lends a read borrow. `Edit(visitor fn(&T) R) R` lends an edit borrow.
`R` is inferred from the visitor. The ordinary rules stop a borrow from escaping: a visitor
cannot return or capture the borrowed value. A visitor is an ordinary function, so it cannot
suspend while it holds the borrow.

Accesses on the same thread or task nest like shared and exclusive borrows. A read inside a read
is allowed. An edit inside any access, or a read inside an edit, stops with a panic that names
the variable. The same rule applies to the initializer.

### Lifetime

The initializer runs lazily, on the first `With` or `Edit` in the current thread or task. A
variable that is never accessed is never initialized and costs nothing. A panic in the
initializer is fatal and leaves no partly initialized value.

Values drop deterministically. Thread-local values drop when their thread ends; on the main thread
that happens after `main` returns, before the process exits. Task-local values drop when their task
completes, fails, or is cancelled, and before the task's result reaches its waiter. Values drop in
reverse order of initialization. A drop may not touch a variable of the same thread or task that
has already dropped; such an access panics.

### JavaScript

Each JavaScript realm (the page or main module, and every worker) has its own thread-local values,
so workers are isolated. Task-local values live in the frame of the Foundation task that is
driven by the host event loop and drop when that task settles.

## Compatibility

New syntax only: package-scope `var` was rejected before. Existing `@threadlocal` C data symbols
keep their meaning. `std.local` is an internal runtime package whose functions are used only by the
compiler.

## Diagnostics

- `FDN2570`: `@threadlocal` or `@tasklocal` package variable without a type or initializer, or
  with both attributes.
- `FDN2571`: a thread-local or task-local variable used as a value instead of through `With` or
  `Edit`.
- `FDN2572`: package-scope `var` without `@threadlocal` or `@tasklocal`.
- `FDN2185`: a `@tasklocal` type that is not transferable.
- `FDN2516`: `@threadlocal` or `@tasklocal` on a function.

Runtime panics name the variable for reentrant access, an access during initialization, and an
access after the value dropped.

## Implementation

- Parser: a package-scope `var` becomes a compiler-owned initializer function, `Name$threadlocal`
  or `Name$tasklocal`, that no source can name.
- Semantic analysis: `Name.With(visitor)` and `Name.Edit(visitor)` lower to calls of
  `std.local.With`, `Edit`, `TaskWith`, or `TaskEdit`, which take the initializer, the variable
  name for panic messages, and the visitor. A local binding with the same name shadows the
  variable. `TaskWith` and `TaskEdit` require a transferable `T`.
- Generic inference: a type parameter that earlier arguments leave open, such as `R` in
  `fn(T) R`, is taken from a closure's declared result type instead of failing with `FDN2011`. A
  closure that also omits its result type still reports `FDN2184`.
- `std.local`: stores the initialized value in a closure that owns it, the same type erasure as
  `std.shared`. Its own closures skip the reentry guard; the cell's borrow counter enforces the
  access rules instead, so reads can nest.
- Runtime: one cell type for both kinds, keyed by the initializer's code address. Thread tables
  drop through a thread-exit key, and after `main` returns on the main thread. Task tables hang
  from the task and drop when its poll returns ready.
- LLVM and C lower the `find`, `install`, and `visit` operations. JavaScript lowers the four
  visitor entry points directly so a synchronous visitor runs without an intervening microtask.
  It keeps one table per module instance and one per task context. The exported `main` awaits
  cleanup on both success and failure.

## Tests

Accepted programs cover lazy initialization, read and edit visitors, nested reads, drop order at
thread exit and at task completion and cancellation, isolation between spawned tasks, suspension and resumption,
and worker isolation in JavaScript. Rejected programs cover each new
diagnostic, a non-transferable task-local type, and a visitor that tries to return or capture
the borrow. Panic tests cover reentrant edits and access during initialization.

## Alternatives

- Exposing the `Shared<T>` handle as a raw integer would need an unsafe conversion back to a typed
  value with no runtime type check.
- Passing an explicit context to every call shapes every API around the missing feature.
- A new `local` keyword hides which of the two semantics applies. Attributes keep the choice
  visible.

# Writing Foundation

## 5. The first executable

Install [Foundation SDK 1.2.0](https://github.com/mirkobrombin/foundation-lang/releases/tag/v1.2.0) and add its `bin` directory to `PATH`. Shell commands below run in a POSIX shell from the book's `examples` directory (on Windows, translate path and shell syntax for PowerShell).

```sh
foundationc version
foundationc run checkpoints/05-hello.fn
```

In [05-hello.fn](../examples/checkpoints/05-hello.fn), `main` has return type `i32`, and its tail expression becomes the process exit status. Changing `0` to `1` keeps stdout identical while returning a non-zero status to the shell.

The running example throughout chapters 5–14 is a document preview CLI that extracts the first line of a bounded UTF-8 text file. First-line extraction is trivial to verify visually even with multi-byte UTF-8 input, and extending the CLI with a disk queue and worker tasks later exposes real failure and cancellation boundaries.

[05-first-preview.fn](../examples/checkpoints/05-first-preview.fn) reads a filename from CLI arguments and prints its first line:

```sh
printf 'Build notes\nThe full document starts here.\n' > notes.txt
foundationc run checkpoints/05-first-preview.fn -- notes.txt
```

`--` separates `foundationc` flags from program arguments. The program checks the argument count first and exits non-zero on missing usage parameters so calling scripts can detect usage errors.

The program imports three standard-library packages: `std.fs` for file reads, `std.text` for string slicing, and `std.io` for diagnostics. Removing any import causes `foundationc check checkpoints/05-first-preview.fn` to reject the missing symbol at compile time.

## 6. Typed error handling

Running the first version with a missing path, invalid UTF-8 bytes, or an oversized file produces only a generic failure.

In [06-errors.fn](../examples/checkpoints/06-errors.fn), the reader returns `Result<String, fs.HostError>`. Separating file reading from error presentation lets the reader report structured failure causes while the CLI formats user-facing diagnostics with the input filename and selects the exit code.

```sh
foundationc run checkpoints/06-errors.fn -- missing.txt
printf '\377\n' > bad.txt
foundationc run checkpoints/06-errors.fn -- bad.txt
```

`else error` binds the failure payload for early return. A `match` on the error variants handles actionable causes explicitly (missing file, invalid UTF-8, size limit exceeded) and maps unexpected OS errors to a fallback branch.

Size limits and `text.Find` offsets operate in bytes rather than code points. `text.Find` returns the exact byte offset of the newline expected by `text.Slice`, avoiding splits inside multi-byte UTF-8 sequences.

## 7. Explicit ownership

When passing buffers between functions or worker queues, ambiguity over which caller may still read, mutate, or free a value leads to subtle bugs.

In [07-ownership.fn](../examples/checkpoints/07-ownership.fn), parameter modes make ownership visible at both signature and call site:

- plain parameter: read-only borrow
- `&` parameter: exclusive mutable borrow
- `$` parameter (`finish($line)`): ownership transfer (move)

```sh
foundationc run checkpoints/07-ownership.fn
foundationc check checkpoints/07-use-after-move.fn
```

[07-use-after-move.fn](../examples/checkpoints/07-use-after-move.fn) attempts to read a binding after moving it with `$`, which `foundationc check` rejects statically. When two owners both need independent strings (such as keeping CLI arguments alive while sending a path to a worker), `text.Copy` makes the allocation explicit.

## 8. State machines

A preview job moves through five states: `Queued`, `Running`, `Finished`, `Failed`, and `Cancelled`. Cancelling an already completed job should not discard its result; encoding allowed transitions in a `state_machine` puts that policy in one checked declaration:

```foundation
state_machine Work {
    state Queued
    state Running
    state Finished
    state Failed
    state Cancelled

    on Start from Queued to Running
    on Finish from Running to Finished
    on Fail from Running to Failed
    on Cancel from Queued to Cancelled
}
```

[08-state.fn](../examples/checkpoints/08-state.fn) attempts to cancel a job after it has transitioned to `Running`, and `emit-fsm` exports the checked transition graph:

```sh
foundationc run checkpoints/08-state.fn
foundationc emit-fsm checkpoints/08-state.fn -o work.mmd --format mermaid --machine Work
cat work.mmd
```

State declarations are checked at two distinct stages:

- **Compile time:** referencing an undeclared state name in a transition fails compilation.
- **Runtime:** triggering an event incompatible with the current variant (such as `Cancel` on `Running`) returns a typed error.

Because Mermaid output is emitted directly from the compiled declaration, workflow diagrams stay synchronized with code changes.

## 9. Extracting a library package

Keeping preview extraction inside the CLI binary couples string logic to filesystem I/O and process exit codes. Extracting the renderer into a separate package makes it testable on in-memory strings and reusable by concurrent workers.

[preview.fn](../examples/render/src/preview.fn) exposes the pure rendering function returning either a preview string or a range error. Its [package manifest](../examples/render/foundation.package) defines the library package, and the CLI [manifest](../examples/preview/foundation.package) declares it as a local dependency.

```sh
foundationc package resolve preview
foundationc package check render
foundationc check preview
```

`package resolve` writes resolved dependency metadata into `foundation.lock`. `package check` validates a library package without `main`, and `check` validates the downstream CLI against it. Modifying the library requires re-running `package resolve` on the dependent package when the lock becomes stale.

Notice an edge case exposed by unit tests: input starting with a newline produces an empty first line under the current rule. Whether blank leading lines should be skipped is a localized policy decision inside `render`, independent of file handling.

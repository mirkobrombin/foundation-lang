# Finishing the application

## 10. Concurrent workers

To process multiple documents in one CLI invocation, [main.fn](../examples/preview/src/main.fn) spawns independent worker tasks and passes each one an owned output path over a capacity-1 typed channel. Each worker reads its `.pending` input from disk, runs the renderer, and exits with a status collected by the parent through the task handle.

```sh
foundationc package resolve preview
foundationc build preview -o preview-cli
printf 'One\nThe rest of the first file.\n' > one.txt
printf 'Two\nThe rest of the second file.\n' > two.txt
./preview-cli submit one.txt one.preview
./preview-cli submit two.txt two.preview
./preview-cli run one.preview two.preview
cat one.preview; printf '\n'
cat two.preview; printf '\n'
```

The parent joins all task handles even if one worker fails, returning a non-zero exit status only after every running task finishes so callers do not inspect half-completed work.

Before launching workers, the CLI canonicalizes all pending paths and rejects duplicate references to the same job in one invocation. (Multi-process coordination across separate daemon invocations would require external file locking or a single queue coordinator.)

## 11. Services and dependency graphs

Using the renderer as a plain imported function suffices when the implementation is stateless and fixed. When an implementation requires its own lifecycle or swappable test doubles, Foundation models it as a `service`.

[11-services.fn](../examples/checkpoints/11-services.fn) defines a `Renderer` service with a constructor and injects it into a route handler, then emits the resolved application graph without starting an HTTP server:

```sh
foundationc check checkpoints/11-services.fn
foundationc emit-app-plan checkpoints/11-services.fn -o services.json
foundationc emit-app-plan checkpoints/11-missing-provider.fn -o missing.json
```

`11-missing-provider.fn` keeps the route signature and `Renderer` struct intact while removing the service provider annotation. Plain type checking of the struct succeeds, but `emit-app-plan` rejects the build because the application graph has no provider for the injected parameter—catching the same class of wiring defect seen in chapter 3 at compile time.

## 12. Crash recovery

`submit` writes a bounded snapshot of the input to a `.pending` file so later edits to the source file do not alter an already queued job.

Because writing the final `.preview` output and deleting `.pending` are two separate filesystem operations, a crash between them leaves both files on disk. This state can be simulated directly:

```sh
printf 'Original\nMore text\n' > retry.txt
./preview-cli submit retry.txt retry.preview
printf 'Original' > retry.preview
./preview-cli run retry.preview
test ! -e retry.preview.pending
```

When `.preview` already exists, the worker compares its bytes against the deterministic renderer output for `.pending`:

- **Matching bytes:** recovery finishes bookkeeping and removes `.pending`.
- **Different bytes:** the worker fails and leaves both files untouched to avoid silently overwriting unrelated data.

Deterministic pure outputs allow byte-for-byte idempotency checks; side-effecting jobs (payments, emails, external RPCs) require an explicit protocol with the remote system even if their local state diagram looks identical. Atomic file replacement protects individual files against torn writes under single-invocation directory access, not multi-file transactions or cross-process locking.

## 13. C ABI boundary

When integrating existing native libraries, ownership and buffer-bounds contracts must be explicit at the FFI boundary.

[13-native.fn](../examples/checkpoints/13-native.fn) calls a minimal [C function](../examples/checkpoints/13-native.c) that scans a byte buffer for a newline and returns the byte offset:

```sh
foundationc run checkpoints/13-native.fn --native checkpoints/13-native.c
```

Foundation passes a pointer and length to C for the duration of the call without transferring ownership or allowing pointer retention. On return, safe Foundation string operations validate the returned offset against UTF-8 boundaries before slicing `café`.

The `SAFETY` comment documents the manual invariant the compiler cannot verify across C: the loop must stay strictly within `[0, len)`. Static tests on sample inputs do not replace auditing the C boundary.

## 14. Packaging and compatibility

Building outside the source tree verifies that the compiled binary has no hidden dependency on repository paths:

```sh
foundationc package resolve render
foundationc package resolve preview
foundationc test render
foundationc build preview -o preview-cli
foundationc build preview --backend c -o preview-cli-c
```

Run both binaries (LLVM and C11 backends) from a separate directory against success, missing-input, and cancelled-job cases (full sequence in [examples/README.md](../examples/README.md)). Distinct exit codes matter for callers distinguishing bad arguments from runtime job failures.

Upgrading an executable while `.pending` jobs remain queued also exposes format compatibility: if a new version changes output rules (such as skipping blank leading lines) while an older worker already wrote an output file before crashing, recovery detects a byte conflict. Handling upgrades safely requires either versioning the pending format, draining queues before upgrade, or migrating pending and output state together.

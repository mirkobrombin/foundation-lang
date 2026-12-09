# Short version

## Origins

- **[1. Separate Go libraries](index.html#chapter-1)**. Independent Go packages for HTTP routing, background jobs, in-process events, and compensation. The old router repository and `go.mod` record how they were wired together.
- **[2. Go Foundation](index.html#chapter-2)**. HTTP, dependency injection, binding, and actions moved into Go Foundation packages. Struct tags kept route, binding, and service metadata near handlers, alongside typed APIs where Go's type system sufficed.
- **[3. Stale names in struct tags](index.html#chapter-3)**. Renaming a provider while leaving the old injection tag still passes `go build`. Go Foundation's static analyzer flags mismatched consumers at build time.
- **[4. Moving to a language](index.html#chapter-4)**. Go Foundation v2 added an analyzer, code generation, and editor navigation. Foundation Lang moves selected application contracts into the compiler itself so tools and codegen share one checked model. Go Foundation v2 remains maintained for Go.

## Core language

- **[5. Entry point and exit status](index.html#chapter-5)**. `main` returns `i32`, using the tail expression as the process exit code. The sample CLI reads and prints the first line of a bounded UTF-8 file.
- **[6. Typed errors](index.html#chapter-6)**. `Result<T, E>` carries a value or error. `else error` handles failures early and `match` branches on error variants to distinguish missing files, invalid UTF-8, and size limits.
- **[7. Explicit ownership](index.html#chapter-7)**. Plain arguments borrow read-only, `&` borrows exclusively for mutation, and `$` moves ownership. Using a moved binding fails compilation; `text.Copy` duplicates strings explicitly.
- **[8. State machines](index.html#chapter-8)**. `state_machine` declares valid states and transitions. Unknown state names fail at compile time; invalid runtime transitions return a typed error; `emit-fsm` exports the checked graph.
- **[9. Packages](index.html#chapter-9)**. The preview renderer is split into its own library package, leaving filesystem and exit-code logic in the CLI. `foundation.package` declares dependencies and `foundation.lock` pins resolution.

## Application architecture

- **[10. Concurrent workers](index.html#chapter-10)**. Typed channels pass owned job paths to independent worker tasks. The CLI joins all worker handles before exiting and rejects duplicate canonicalized paths.
- **[11. Services](index.html#chapter-11)**. A `service` constructor supplies injected route dependencies. `emit-app-plan` dumps the resolved graph and rejects missing providers at compile time.
- **[12. Crash recovery](index.html#chapter-12)**. Queued inputs are snapshotted to `.pending` files. Re-running after an interruption accepts matching existing output and clears the queue, or aborts on conflicting output.
- **[13. C ABI boundary](index.html#chapter-13)**. Foundation lends a byte slice to a C function via pointer and length without transferring ownership, and bounds-checks the returned byte offset before slicing.
- **[14. Packaging and compatibility](index.html#chapter-14)**. Standalone binaries build outside the source tree, preserve distinct exit codes, and handle queued jobs across format changes.

## Tooling and compiler

- **[15. Agent-assisted changes](index.html#chapter-15)**. Scoped cancellation changes verified against `foundation-mcp` reference lookups, compiler checks, and race-boundary tests.
- **[16. FIR, LLVM, and C11](index.html#chapter-16)**. Checked source lowers to typed Foundation IR (FIR), then to LLVM IR by default or C11 via `--backend c`. Both backends emit identical overflow-trapping semantics.
- **[17. Self-hosting](index.html#chapter-17)**. SDK 1.2.0 ships the self-hosted compiler written in Foundation, bootstrapped either from a prior SDK or the C++ stage0 compiler and verified by byte-identical C output between stage2 and stage3.

## Commands

Run from the `examples` directory with Foundation SDK 1.2.0:

```sh
foundationc run checkpoints/05-hello.fn
foundationc emit-fsm checkpoints/08-state.fn -o work.mmd --format mermaid --machine Work
foundationc package resolve render
foundationc package resolve preview
foundationc test render
foundationc build preview -o preview-cli
```

[Example commands](examples/README.md) · [Library history](index.html#appendix-A) · [Compiler releases](index.html#appendix-B) · [Reference](index.html#appendix-C)

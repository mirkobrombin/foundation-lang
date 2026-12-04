# The short version

## Where Foundation came from

- **[1. The separate libraries](index.html#chapter-1)**. I built Go libraries for HTTP applications, background jobs, in-process events and compensation. They came out of applications I was already building. The old router's repository and module manifest record how some of those pieces worked together.
- **[2. Go Foundation](index.html#chapter-2)**. The router's HTTP, dependency injection, binding and other responsibilities moved into distinct Go Foundation packages. Struct tags kept binding, routing and service names near handlers. Typed APIs were also available where Go's types could express the connection.
- **[3. The old name in a tag](index.html#chapter-3)**. Rename the provider and leave the old injection name. The Go build still passes. The analyzer can point to the consumers before the application needs the missing dependency.
- **[4. Why a language](index.html#chapter-4)**. Go Foundation v2 added an analyzer, generated assertions and editor navigation. Foundation Lang gives selected application relationships a form the compiler understands directly. Tools can use the checked declarations, for example to render a state diagram. Go Foundation v2 remains an option for Go applications.

## The language in one project

- **[5. A program and its exit status](index.html#chapter-5)**. `main` returns an `i32`. The tail expression supplies the exit status. The book's CLI starts by printing the first line of a bounded UTF-8 input.
- **[6. An error the caller can use](index.html#chapter-6)**. `Result<T, E>` carries a value or a reason. Use `else error` to handle a failed result and `match` to decide what to do with its payload. The CLI distinguishes missing input, invalid UTF-8 and files above the limit.
- **[7. Ownership at the call site](index.html#chapter-7)**. A plain argument reads, `&` permits an exclusive edit, and `$` transfers ownership. The compiler rejects using a moved binding. Copy explicitly when both parts of the program need their own value.
- **[8. States and transitions](index.html#chapter-8)**. `state_machine` declares the permitted graph and generates typed transition methods. A reference to an undeclared state fails at build time. An event applied to the wrong current state returns an error at runtime. `emit-fsm` draws the checked graph.
- **[9. Packages](index.html#chapter-9)**. The renderer takes text and returns a preview. The CLI handles files and exit codes. The manifest declares the dependency and the lock records its resolution. The renderer can be tested independently.

## Finish the application

- **[10. Workers](index.html#chapter-10)**. Each worker receives one owned path through a channel. The caller collects both exit statuses even when one worker fails. Canonicalizing pending paths lets this invocation reject two spellings of the same job.
- **[11. Services](index.html#chapter-11)**. A service constructor provides the renderer used by an injected route parameter. The application plan exposes the relationship. Emit the plan with the provider removed to see the compiler diagnose the missing dependency.
- **[12. Recovery](index.html#chapter-12)**. Queue a snapshot of the input. If the process stops after writing the output, the next run accepts an identical result and clears the pending file. A different result is a conflict. The example uses one command at a time in its working directory.
- **[13. The C boundary](index.html#chapter-13)**. The native example lends a byte slice for one call. C receives a pointer and a length, retains neither, and returns an offset. Foundation validates that offset when it slices the string.
- **[14. Delivery and compatibility](index.html#chapter-14)**. Build the executable outside the source tree, test success and failure, and keep a queued job around during an upgrade. If the rendering rule changes, decide how the new executable should handle work and outputs from the old version.

## Agents and the compiler

- **[15. An agent changes a rule](index.html#chapter-15)**. Ask it to cancel a running job before the output is committed. Use the SDK reference and verifier through MCP, then read the diff and the tests. The state graph makes the intended change visible. The exact commit boundary remains an application decision.
- **[16. FIR, LLVM and C11](index.html#chapter-16)**. The front end checks the program and lowers it to typed Foundation IR. The default backend emits LLVM IR. The C11 backend emits C for a native C compiler. Inspect checked integer addition in both outputs.
- **[17. Self-hosting](index.html#chapter-17)**. SDK 1.2.0 ships the compiler written in Foundation. The previous SDK can seed the build, or the repository's C++ stage0 can cold-bootstrap it. The repeated build compares the generated C from stage2 and stage3 byte for byte.

## Try it

Download the examples and run these commands from their `examples` directory with Foundation SDK 1.2.0.

```sh
foundationc run checkpoints/05-hello.fn
foundationc emit-fsm checkpoints/08-state.fn -o work.mmd --format mermaid --machine Work
foundationc package resolve render
foundationc package resolve preview
foundationc test render
foundationc build preview -o preview-cli
```

[Example commands](examples/README.md) · [Library history](index.html#appendix-A) · [Compiler releases](index.html#appendix-B) · [Reference](index.html#appendix-C)

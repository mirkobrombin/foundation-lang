# Changing the program

## 15. Agent-assisted changes

Vague prompts such as "add cancellation" let a coding agent invent arbitrary state transitions and ad-hoc recovery behavior. Constrained tickets work better when the specification states exact invariants and requires explicit approval before changing persistence rules:

> Allow a running preview job to be cancelled before the output is committed. A completed job keeps its output. Tell me which state transitions change, which behavior needs a test, and what happens if cancellation arrives after the output write. Ask before changing the on-disk recovery rules.

Pointing the agent to [jobs.fn](../examples/preview/src/jobs.fn) anchors the state machine rules. Wiring the SDK MCP server ([agent setup guide](https://lang.foundation/coding-agents.html)) gives the agent direct access to the installed language reference, the [Foundation Code Standard](https://github.com/mirkobrombin/foundation-lang/blob/v1.2.0/docs/foundation-code-standard.md), and compiler diagnostics (`foundation-mcp verify .`).

When reviewing the patch, verify two things first:

1. **Scope:** whether the diff introduced duplicate state-tracking logic outside the declared state machine.
2. **Tests:** whether the test exercises cancellation of an in-flight `Running` job and the post-write commit boundary, rather than only cancelling a `Queued` job.

[Yes, I use artificial intelligence](https://bromb.in/blog/yes-i-use-artificial-intelligence/) · [More hands, same head](https://bromb.in/blog/more-hands-same-head/)

## 16. FIR, LLVM, and C11

In [16-checked-add.fn](../examples/checkpoints/16-checked-add.fn), `advanced` increments an `i32`. Because integer overflow traps in Foundation, passing the maximum `i32` must trap rather than wrap silently.

After type and ownership checking, the front end lowers the program to Foundation IR (FIR)—a typed intermediate representation encoding control flow, ownership transfers, cleanup, and overflow semantics. Both backends lower from FIR, producing equivalent runtime behavior across LLVM IR and C11:

```sh
foundationc emit-llvm checkpoints/16-checked-add.fn -o add.ll
foundationc emit-c checkpoints/16-checked-add.fn -o add.c
grep 'with.overflow' add.ll
```

Inspecting `add.ll` shows LLVM overflow intrinsics (`with.overflow`), while `add.c` emits an explicit overflow branch in C11. Passing `--backend c` to `build`, `run`, or `test` compiles via the C toolchain. Cross-checking both backends serves as a differential test: a divergence between LLVM and C11 binaries points directly to a backend lowering bug below FIR.

[Compiler implementation](https://github.com/mirkobrombin/foundation-lang/blob/v1.2.0/docs/compiler.md)

## 17. Self-hosting

SDK 1.2.0 ships the self-hosted compiler written in Foundation (`foundationc`). The repository retains the original C++ stage0 compiler for cold bootstraps and differential testing.

From a [1.2.0 source](https://github.com/mirkobrombin/foundation-lang/tree/v1.2.0) checkout:

```sh
cmake --preset dev
cmake --build --preset dev --target foundation_selfhost_bootstrap
./build/dev/foundationc-selfhost version
```

Seeded from the previous minor release, the build compiles stage1 via C, uses stage1 to emit stage2, and uses stage2 to emit stage3, verifying byte-identical C output between stage2 and stage3 (a fixed-point check rather than comparing against the initial seed).

Passing `-DFOUNDATION_COLD_BOOTSTRAP=ON` in a clean build directory starts from the in-tree C++ stage0 compiler instead of a prebuilt SDK.

To trace a compiler diagnostic end to end, run `foundationc check` on the use-after-move fixture from chapter 7, locate the diagnostic string in the self-hosted compiler sources, modify it locally, rebuild `foundation_selfhost_bootstrap`, and confirm the new message triggers on the same fixture before reverting.

[Foundation 1.2.0 release](https://github.com/mirkobrombin/foundation-lang/releases/tag/v1.2.0) · [Bootstrap implementation](https://github.com/mirkobrombin/foundation-lang/blob/v1.2.0/docs/compiler.md#bootstrap)

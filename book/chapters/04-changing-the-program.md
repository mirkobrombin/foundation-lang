# Changing the program

## 15. Give an agent a ticket

I sometimes spend more time bringing a coding agent back to the way I want a project to work than I spend on the original change. The agent can find several ways of adding cancellation. Most of them will look credible if the ticket is just "add cancellation". By now the interesting part of the request is a specific decision about jobs that have already started.

Here is the ticket I would give it:

> Allow a running preview job to be cancelled before the output is committed. A completed job keeps its output. Tell me which state transitions change, which behavior needs a test, and what happens if cancellation arrives after the output write. Ask before changing the on-disk recovery rules.

Open the existing [job code](../examples/preview/src/jobs.fn) first. It gives the agent a place to find the rule. A transition and a new test are easy to discuss in a diff. The hard part is what should happen at the commit boundary, and that is also the part I expect to discuss with a person. The compiler can check that the transition points to a real state. A test and a precise policy are what let us decide whether the file appears when the cancellation races the write.

For a first pass, have your agent read the sources and produce the proposed diff and test. For a second pass, make the SDK's MCP available and have it check the proposed changes using the SDK's own references and diagnostics. The [agent setup guide](https://lang.foundation/coding-agents.html) covers client integration. The [Foundation Code Standard](https://github.com/mirkobrombin/foundation-lang/blob/v1.2.0/docs/foundation-code-standard.md) gives the tool rules it can look up when it needs them. Keep the ticket and the starting versions the same if you want to compare the two passes.

Read the diff yourself. I look at scope first. Did the patch introduce another way of deciding which state the job is in? Then I look at what the tests actually put under pressure. A test that cancels a queued job can pass without ever reaching a running job. Ask for the output and the precise interleaving that was tested.

I wrote about wanting tools to take repetitive work off my hands, and about constraining them to SDKs I know. That is what this exercise is for. More of the decisions should be where an agent can read and use them. The ones still missing are worth talking through before either of us starts changing files.

[Yes, I use artificial intelligence](https://bromb.in/blog/yes-i-use-artificial-intelligence/) · [More hands, same head](https://bromb.in/blog/more-hands-same-head/)

## 16. Following a function to the executable

There is a temptation when you write a compiler to start telling people about it by listing the tools it uses. I prefer starting with a line whose behavior we both know. In [this checkpoint](../examples/checkpoints/16-checked-add.fn), `advanced` increments an `i32`. If you change the caller to give it the largest `i32`, the result must not silently wrap around.

The front end resolves the types and checks the rules of the source. It lowers the program to Foundation IR, or FIR. FIR is the compiler's own typed representation. Both code generators consume it. It carries enough information that they can implement the same checked operation and report the same language-level failure even though the generated files look different.

```sh
foundationc emit-llvm checkpoints/16-checked-add.fn -o add.ll
foundationc emit-c checkpoints/16-checked-add.fn -o add.c
grep 'with.overflow' add.ll
```

Open the matching function in the C output too. What you are looking for is the normal result and the branch that handles overflow. The LLVM output is LLVM IR. LLVM turns it into target code. When you choose the C11 backend the compiler writes C source and the configured C compiler builds it. Both choices let us build a native executable. You can pass `--backend c` to `build`, `run` and `test` when you want to exercise that route.

Foundation IR is an internal boundary, so I would read the compiler source to see how a particular operation is represented. The emitted `.ll` and `.c` files are convenient surfaces a reader can inspect with the released SDK. The two are downstream of FIR. If you look at only the LLVM output it is easy to miss the part of the work that is specific to Foundation.

The second backend gives us another way to test an assumption. If the checked addition traps in one executable and returns a value in the other, there is a bug worth investigating. The interesting question is which step lost the information the other step kept.

[Compiler implementation](https://github.com/mirkobrombin/foundation-lang/blob/v1.2.0/docs/compiler.md)

## 17. When Foundation compiled itself

At some point the compiler became a program we could build with the previous Foundation SDK. There is a satisfying circularity to that once the executable is on your machine, but building the first executable still takes a seed. In Foundation 1.2.0, the SDK ships the compiler written in Foundation. The repository still has the C++ stage0 implementation for a cold bootstrap and for comparisons in the test suite.

Here is the ordinary build path from the [1.2.0 source](https://github.com/mirkobrombin/foundation-lang/tree/v1.2.0). Run this in the compiler checkout, with the development dependencies listed in its README.

```sh
cmake --preset dev
cmake --build --preset dev --target foundation_selfhost_bootstrap
./build/dev/foundationc-selfhost version
```

The build can use the compiler from the previous minor release as a seed. It emits C for the first Foundation generation, and that compiler emits the next generation. The second generation emits a third. The build compares the generated C from those last two generations byte for byte. It makes no claim that the initial seed generates the same source. The comparison asks whether the compiler has reached the same output when built again using itself.

If you want to examine a cold start, configure with `-DFOUNDATION_COLD_BOOTSTRAP=ON` in a separate build directory. That path starts with the C++ compiler implementation in the repository instead of the previous installed SDK. It requires the development toolchain. Both paths are useful to keep around because they answer different questions about what can build what.

A small contribution exercise is to follow one rejected program. Take the use-after-move checkpoint from chapter 7, run `foundationc check`, then find the corresponding ownership fixture in the repository. Find the diagnostic in the self-hosted sources and make a small wording change locally. Rebuild, exercise the same file with the compiler you just built and look for the new message and the same rejection. Revert the change when you finish. Once the observation is repeatable, you know which test you would need to update for a real change.

I still come back to the declaration in the old Go handler. I was trying to leave the information that made the application work somewhere I could see it again. The compiler has become a much bigger piece of work than those first libraries, and I get to ask it questions those libraries could never answer on their own. The one I care about most is still the same. I changed this thing. What did that change mean for the rest of my program?

[Foundation 1.2.0 release](https://github.com/mirkobrombin/foundation-lang/releases/tag/v1.2.0) · [Bootstrap implementation](https://github.com/mirkobrombin/foundation-lang/blob/v1.2.0/docs/compiler.md#bootstrap)

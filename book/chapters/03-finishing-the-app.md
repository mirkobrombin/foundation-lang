# Finishing the application

## 10. Two workers, one job each

I want to process two documents in one invocation. Before reaching for a pool, I want to know what crosses the boundary between the command and a worker. In this application it is an output path. The path identifies the queued input, and that input is on disk. A worker can take the path and read its own job. The CLI has the exit status to collect when the work is done.

Open [the worker code](../examples/preview/src/main.fn). A channel has a sender and a receiver. The sender transfers the path into the channel, the receiving task takes it out, and the task handle gives the caller the status. The channel in this chapter has room for one value because each worker receives one job. There are two independent workers in the two-output command. The chapter makes no promises about which output appears first or how much the two tasks overlap during filesystem calls.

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

The program keeps the task handles until both complete. If one fails, it still collects the other. The command can give the shell a failure status without abandoning the second task. When you extend the example, try to keep that property. Returning immediately on the first failure looks attractive until it leaves you wondering which outputs you can trust.

Pass the same pending job to both workers using two spellings of its path. The command canonicalizes the pending paths and rejects the duplicate. Reading this code, you can say something specific about responsibility: within this invocation only one worker is assigned a given pending job. A daemon with several producers sharing a directory would need coordination between processes as well. We do not need that infrastructure to exercise the application in the rest of the book.

## 11. Where a service comes from

The command works with a package dependency. That is a good choice when the renderer is just a function and the caller can name it directly. Suppose I want an application to compose a renderer with a lifetime of its own. I want to test the route without the renderer it will use in production, and I want a missing implementation to show up while I am building the application.

The [service checkpoint](../examples/checkpoints/11-services.fn) is a small companion to the CLI. Read the route signature and look at the injected parameter. The application has a `Renderer` service with a constructor. Its instance supplies that parameter. The file declares the application graph and keeps a minimal entry point. This lets us check the dependency and emit the plan without starting a server.

```sh
foundationc check checkpoints/11-services.fn
foundationc emit-app-plan checkpoints/11-services.fn -o services.json
foundationc emit-app-plan checkpoints/11-missing-provider.fn -o missing.json
```

The second file keeps the handler, the name of the type and the method it calls. It changes the provider into an ordinary struct. The signature is still intelligible as code, but the application graph has lost the thing that supplied the dependency. Look at where the error is reported. Then go back to the provider that we renamed in the Go chapter. The failure belongs to the same part of application development, where a local declaration refers to a relationship somewhere else.

To make this a testing technique, give a separate test application a renderer that returns a known string and use that to exercise the code that consumes the result. The preview project does the smaller test first. It invokes the rendering package with values chosen to exercise its policy, without building any application service at all. Composition tests become useful once the behavior under test depends on composition.

I would keep the CLI as it is. It reads a file and calls a function. When you add a lifetime, a provider or an entry point that needs to be assembled, there is now somewhere to write that decision. I would use that machinery at the point where it saves the next person some reading.

## 12. The application stops halfway

Run `submit` and close the terminal. The path ending in `.pending` contains a bounded copy of the input. It will still be there when you start a fresh process. Try changing the original file before you run the job. The preview should reflect the queued snapshot. If it reflected the edited file, a job you submitted yesterday could quietly become a different job today.

We can make a more interesting interruption. The program writes the output and then removes the pending file. Ask what happens if it exits between those two operations. The state machine lives in the process. A change to that value cannot make these two filesystem operations into one transaction.

We can recreate the point between them without trying to kill a process at exactly the right instruction. Use filenames that have not appeared in the previous session.

```sh
printf 'Original\nMore text\n' > retry.txt
./preview-cli submit retry.txt retry.preview
printf 'Original' > retry.preview
./preview-cli run retry.preview
test ! -e retry.preview.pending
```

The worker compares the existing output with what it would write. If they agree it can complete the bookkeeping. Now try the same sequence with a different value in the output. The command should fail and leave the queued snapshot and the existing file in place. It gives the caller a chance to resolve the conflict. It will not turn an unexpected file into proof of success.

This is why I wanted a program with an actual file on disk for this chapter. The interesting bit is deciding what can be repeated after an interruption. In this example the queued input is stable and the preview is deterministic, so the existing bytes can answer that question. A job that charges a card, sends an email or asks another machine to do something needs a protocol with the other party. You can draw the same state chart for both jobs and still have completely different rules for recovery.

The examples use a directory managed by one command invocation at a time. An atomic replacement prevents readers from seeing a half-written file. It does not provide a multi-file transaction, a lock shared by every process, or a power-loss durability guarantee for the whole application protocol.

## 13. Crossing into C

The renderer we wrote works in Foundation. At some point I still want to call native code, usually because I am integrating a library that already exists. What matters then is reading the boundary as carefully as the code on either side. Who owns the memory? How many bytes may the callee read? Can a pointer survive the call?

In the [native checkpoint](../examples/checkpoints/13-native.fn), I chose a deliberately small stand-in for a library. A [C function](../examples/checkpoints/13-native.c) scans an array of bytes for the newline and returns the offset. It takes the address and the length. It does not store the pointer, and the loop never reads at the length. That is a contract I can inspect in one page, which lets us focus on the call itself.

```sh
foundationc run checkpoints/13-native.fn --native checkpoints/13-native.c
```

The input contains the UTF-8 bytes for `café`, a newline and one more byte. Foundation lends the slice to C for the duration of the call and takes back a number. The safe text operation still checks that this number denotes a valid boundary in the string. The C function never has to know how Foundation represents or destroys a string.

Look at the `SAFETY` comment. It gives a reviewer something to check. Check that the loop stops before the index reaches the length. A test calling it with one string cannot tell you whether it will stay inside every input buffer. That kind of review is the cost of making a native call. I prefer it attached to the one place that crosses the boundary.

For the shipped CLI we keep the renderer in Foundation. The native checkpoint teaches how to connect to a library whose work we need to keep. In a real integration I would replace that small C function with the library wrapper and retain the same questions about who owns its result and what lengths it trusts.

## 14. Building an executable someone else can try

We have run the sources as we changed them. Give the app a name on disk, copy it somewhere outside the source directory and run it there. It should need the files you pass it, not knowledge of the place where you built it.

```sh
foundationc package resolve render
foundationc package resolve preview
foundationc test render
foundationc build preview -o preview-cli
foundationc build preview --backend c -o preview-cli-c
```

Use a fresh input and output path for each binary. Compare the output, the error case for a missing input and the behavior of a cancelled job. [The example README](../examples/README.md) has a complete command sequence. The executable's exit code is part of the interface. A script should be able to tell the difference between a bad request and a job that failed after the command accepted it.

Before changing the way a result is written, leave a job queued with the old program. Here is a small compatibility exercise. Suppose the next version skips a blank first line. You can change the renderer and the tests in a few minutes. Now run the pending job through the new executable. If the old worker had already written the earlier output, the recovery comparison can see a conflict. That gives you a real design decision: give the pending format an explicit renderer version, drain the old queue before upgrading or provide a migration that changes both the snapshot and the expected output together.

This is the kind of change I want the book to end with on the application side. The program is small enough to finish in a sitting. Keeping an old job around forces you to take seriously something a real user can do between releases.

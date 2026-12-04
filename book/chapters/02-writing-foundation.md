# Writing Foundation

## 5. The first executable

Install the [Foundation SDK 1.2.0](https://github.com/mirkobrombin/foundation-lang/releases/tag/v1.2.0) for your system and put its `bin` directory on your path. This edition uses that release for the examples. The shell sessions use a POSIX shell and run from the book's `examples` directory unless the chapter gives a different location. On Windows you can use the SDK from PowerShell and translate the file and shell commands.

```sh
foundationc version
foundationc run checkpoints/05-hello.fn
```

Open [the source](../examples/checkpoints/05-hello.fn). The program prints a line and ends with a zero. The zero goes back to the shell as the process exit status. `i32` is the return type of `main`, and the final expression supplies the value automatically. Try changing the zero to a one in a copy and run it again. The text stays the same and the shell sees a different exit status. That fact is about to become more useful than the text.

The application we will build makes previews of documents. A preview for this book is the first line of a UTF-8 text file. I chose that rule because we can tell by looking at a file whether the output is right, even when the file contains characters that take more than one byte. It also leaves us with an actual application to change. With a handful of files it can be a CLI. With a queue it has work that can fail or be cancelled. Then we can stop it in the middle and see how much of what we thought was state was just a local variable.

The [next program](../examples/checkpoints/05-first-preview.fn) reads an input filename, finds the first line and prints it.

```sh
printf 'Build notes\nThe full document starts here.\n' > notes.txt
foundationc run checkpoints/05-first-preview.fn -- notes.txt
```

The `--` separates options for `foundationc` from arguments for the running program. Its argument slice sees `notes.txt` as the first entry. We check the count before trying to read that entry. A missing argument is a usage error, and a script calling our command can use the exit code to respond to it.

If you have the program open in your editor, take a look at the three SDK packages it imports. `std.fs` reads the file, `std.text` interprets the returned string and `std.io` writes diagnostics. Try deleting any one of the imports and run `foundationc check checkpoints/05-first-preview.fn` on your copy. There is a satisfying difference between being told what name is missing and debugging the call after it has already run.

## 6. When the file won't open

Try the program with a filename that does not exist. Now try giving it a file with bytes that are invalid UTF-8, and then one larger than the limit. In the first version you get a general failure message. If I had just installed this command, that would give me a new job: figure out which of the things I gave it made it unhappy.

In [this checkpoint](../examples/checkpoints/06-errors.fn), the error becomes useful to the caller. The file reader can return `Result<String, fs.HostError>`. On success I get a string. On failure I get a reason, and I can route it to a message while the name of the input is still at hand.

There are two decisions in the example. The reader decides whether the file could be read within the bound and decoded as text. The command decides how to present the error and which exit status to return. Keeping those decisions apart matters as soon as the same reader has a caller that wants to retry instead of print.

```sh
foundationc run checkpoints/06-errors.fn -- missing.txt
printf '\377\n' > bad.txt
foundationc run checkpoints/06-errors.fn -- bad.txt
```

Keep the diagnostic. We are going to do the same thing when the first worker fails, and I want to see the reason without having to reconstruct which file it was reading.

The `else error` clause handles the payload of a failed result and can return before the rest of the function needs the successful value. You also see a `match` on the error. A match can give each variant its own policy. Here we name the reasons a user can act on and use a fallback for other filesystem errors. Later, when another component needs that information, we can pass the enum back before turning it into text.

One bit of arithmetic matters here: the limit is in bytes. Try a first line with an accented character. `text.Find` returns the byte offset of the newline, and that is the offset `text.Slice` expects. Slicing at an arbitrary number of bytes would make this command fail on perfectly good text. When the SDK complains about a boundary, it has caught an assumption that is worth looking at.

## 7. Who owns the buffer?

Suppose I put some text in a queue. The worker will need it later. If two names in the program look equally responsible for the value, I have to follow the calls to know which one can still use it. That is tedious in a six-line example and much worse when the names live in different packages.

Open [the ownership checkpoint](../examples/checkpoints/07-ownership.fn). `inspect` reads its argument. `finish` takes ownership of a string, and the call shows `$line` too. A mutable local can be edited through an `&` parameter if the operation needs to update the value in place. These forms let you read the call and answer three different questions: may the callee read the value, change it or keep it?

```sh
foundationc run checkpoints/07-ownership.fn
foundationc check checkpoints/07-use-after-move.fn
```

The second command is supposed to fail. The [rejected version](../examples/checkpoints/07-use-after-move.fn) reads the same binding after transferring it. Compare the diagnostic with the small accepted program. The value did nothing strange at runtime. We found the problem while checking the source.

What if both parts of the program need their own string? A copy such as `text.Copy` makes that decision visible. We will use it when the CLI hands a path to a worker while arguments remain owned by the entry point. Copying is work, so it helps to put it where the need for two owners actually arises.

This is also why one of the easiest ways to review a Foundation patch is to look at the call sites it changed. An ownership marker is consequential. Ask which component needs the value after the call and follow where the resource is dropped. It is the same question I would ask in another language, and here the answer has a place in the source.

## 8. Which transitions are allowed?

A request in our application can wait, start, finish, fail or be cancelled while it is waiting. The minute we add cancellation, I have a question for the person who asked for it. Should cancelling an already finished job remove the result? In this version it should not. We are going to put the allowed transitions where someone changing the application can find them.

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

Run the [state checkpoint](../examples/checkpoints/08-state.fn). It tries to cancel a job after it starts. Then ask the compiler for the diagram.

```sh
foundationc run checkpoints/08-state.fn
foundationc emit-fsm checkpoints/08-state.fn -o work.mmd --format mermaid --machine Work
cat work.mmd
```

Look at the outgoing edges of `Running`. There is a failure edge and a completion edge. Cancellation is an operation on a queued job only. The compiler checks that the names in the declaration refer to declared states. At runtime the generated operation checks the current variant and returns a typed error when the requested transition is unavailable. That distinction matters. The build can tell whether I wrote the graph correctly. The program can tell which point of the graph a particular job is on.

Try removing the declaration of `Finished` from a copy and leave the transition in place. The compiler has a reason to reject the file before you run anything. Restore it and re-run the original example. The invalid cancellation is still a runtime case. You will need both kinds of check in an application that accepts requests from a user.

The diagram comes from the checked declaration. A reviewer can put it next to the diff instead of asking the person who wrote the code to draw the workflow again.

## 9. Extracting a package

The CLI knows about exit codes and paths. The preview algorithm needs a string. While those jobs are in the same file, it is easy to let the algorithm assume that everyone using it has a terminal or a file on disk. A worker already gives us a reason to keep the algorithm independent.

Open [the renderer](../examples/render/src/preview.fn). The exported function takes text and returns a preview or a range error. It imports the text operations it needs. It can be exercised with a memory value in a test. The [application manifest](../examples/preview/foundation.package) names that package as a local dependency, and the renderer has [a manifest of its own](../examples/render/foundation.package).

```sh
foundationc package resolve preview
foundationc package check render
foundationc check preview
```

Resolution records the selected dependency in the application lock. The package check on the renderer works for a package without a `main`. Checking the executable exercises the import the application actually uses. If you change the renderer's sources and the compiler reports a mismatched lock, resolve the application again before checking it. That is a useful thing to notice while both packages still fit in your head.

Try calling the renderer with a string that starts with a newline. By the rule we wrote for this book, the first line is empty. That is a real result. If your application should skip blank lines, you have a change to discuss and a small case to test. Changing the renderer does not require the reader of that test to know how the command handles a file that cannot be opened.

There is a tendency to extract something because it looks like it might become useful. Here I waited for the other caller. It gave me a better answer to what belongs in the interface and which details the application should keep. It is a small echo of the shape we saw in the first part of the book.

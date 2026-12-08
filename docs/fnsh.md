# fnsh

The Linux SDK includes `fnsh` on x86_64 and aarch64. Write statements and expressions
using the usual Foundation syntax.

```foundation
cd("~/Projects")
pwd()
ls()
discard run("ls", ["-l"])
```

`cd` changes the current process directory. Paths beginning with `~/` resolve
against the home directory, and `~` selects the home directory itself.
`cd` returns a boolean. `pwd` returns the current directory as a string.
The prompt displays a standalone `pwd()`. Use `print(pwd())` to print it in
a script. `ls` returns the child exit status.

`run` passes the array entries as literal arguments and inherits the standard
streams. Its result contains the child exit status or a launch error. Use a
typed empty array for a command with no arguments.

```foundation
const noArguments [0]String = []
discard run("whoami", noArguments)
```

Use the Foundation reference tools for language syntax, package layout, and
the Foundation Code Standard.

## Prompt and scripts

Start a prompt with `fnsh`. The terminal prompt shows the current account,
hostname, and directory. Keywords, strings, and literals use colors from the
terminal palette. Set `NO_COLOR` to disable color.

Tab completes `cd` calls and directory names. If
several directories match and share no further prefix, Tab lists the matches.
Up and Down scroll through history, and Ctrl+R searches it. Ctrl+A and Ctrl+E
move to the beginning and end of the line. Ctrl+U, Ctrl+K, and Ctrl+W cut text,
and Ctrl+Y inserts the last cut. Ctrl+L clears the screen.

Ctrl+C interrupts a foreground command. Ctrl+D closes the shell on an empty
line. The prompt displays bare expressions and reports errors from their
`Result` values. Use `discard` to evaluate an expression silently. Numeric,
Boolean, and String bindings and named functions remain available in later
submissions.

Start an executable Foundation script with `#!/usr/bin/env fnsh`, or pass the
file to `fnsh`. A script can declare `main` or contain a sequence of Foundation
statements. On Linux, script builds can be reused in the current boot's runtime
directory.

To build a script into an executable for distribution, use the SDK compiler.

```sh
foundationc shell-build script.fn -o script
./script
```

## Configuration

Put shared Foundation declarations in `$XDG_CONFIG_HOME/fnsh/config.fn`, which
defaults to `~/.config/fnsh/config.fn`. The file inherits the package of the
prompt or script. It can import packages and declare functions and data.

If defined, `fnshConfigure()` runs once before the prompt reads input and before
an executable script enters its body. Use `std.env.Set` to configure variables
that child processes should inherit.

```foundation
import std.env

fn fnshConfigure() void {
    env.Set("EDITOR", "hx") else { panic("cannot set EDITOR") }
}

fn projects() String {
    "~/Projects"
}
```

Calling `cd(projects())` works at the prompt and inside a script. Changing
`config.fn` invalidates cached script builds. A prompt reads the file at startup.

## Processes

`exec` replaces fnsh with the requested executable. `pipe` connects the
producer's standard output to the consumer's standard input and returns both
exit statuses. Pass a `collections.Queue<own process.Command>` to `pipeAll`
to connect several commands and return the final status. `std.process.Pipeline`
returns all the exit codes in stage order.
`redirect` accepts paths for standard input, output, and error.
An empty path inherits that stream, and the final argument selects append mode
for output files.

`status()` returns the last process exit code. For a pipeline it reports the
consumer's code. A terminal prompt shows a nonzero code once, even when the
call used `discard`. Use `exit(0)` to end the shell or `exit(code)` to return
a specific code. In scripts, return a code from `main` when you want normal
Foundation scope cleanup before the process ends.

```foundation
discard pipe("printf", ["hello"], "wc", ["-c"])
discard redirect("cat", noArguments, "input.txt", "output.txt", "", false)
```

## Compact command runner

On Linux, build the separate static executable with the CMake option
`FOUNDATION_BUILD_FNSH_COMPACT=ON` and the target `fnsh-sh-compact`.
Invoke it with `fnsh-sh-compact -c <line>`. It also accepts the
argument separator used by glibc, as in `fnsh-sh-compact -c -- <line>`.

The line can contain external commands, single or double quotes, backslash
escapes, file redirections for standard input, output and error, and the
operators `|`, `&&`, `||` and `;`. A pipeline returns the status of its
last command. The runner checks the entire line before it
starts any command. An unsupported line produces a diagnostic on standard
error and returns 2. A missing executable returns 127. Other launch errors
return 126.

The last external command outside a pipeline replaces the launcher.
`exit` ends the launcher with the preceding status or an explicit code. The runner does not
perform variable expansion, glob matching, command substitution,
or shell scripts. Use fnsh for Foundation scripts and interactive work.

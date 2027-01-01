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

On Unix, fnsh reads system configuration from the absolute directories in
`XDG_CONFIG_DIRS`, or `/etc/xdg` by default. In each directory it reads
`fnsh/config.fn` followed by `fnsh/config.d/*.fn` in filename order. It reads
the user file last. Each file can define its own `fnshConfigure()`, and the
hooks run in that same order. Give other declarations distinct names across
the layers. A later hook can change an environment value set by an earlier one.
Define a function such as `ll()` for an alias. To pass `--color=auto` from the
built-in `ls()`, set `FNSH_LS_COLOR` to `auto`.

Use `interactive()` and `login()` in a hook to select the sessions it configures.
`fnsh --login` requests a login session. `shellMode()` returns `interactive`,
`batch`, `script`, or `mcp`. To set a terminal prompt in a hook, set
`FNSH_PROMPT` to a string such as `"%u@%h:%w$ "`. Use `%u` for the user,
`%h` for the hostname, `%w` for the working directory, `%?` for the last
status and `%%` for a percent sign.

## Find and use packages

Search the [package catalog](https://lang.foundation/packages.html), or use
[Foundation Build](https://github.com/mirkobrombin/foundation-build):

```sh
foundation registry search linux
foundation registry versions linux
foundation registry documentation linux 0.2.8
```

The SDK carries the names of the packages that the registry had on the day of its release. When an
import names one of them and the project does not declare it, the error shows the line to add.

In the script's project, declare the package in `foundation.package`:

```text
dependency linux 0.2.8 registry foundation
```

Run `foundation package update .`, then `foundation check .`. Foundation
Build resolves the manifest and fetches the locked packages from the catalog.
Keep `foundation.lock` with the manifest. Import the package in a source file
inside that project. For a Linux script
that needs the behavior of `readlink -f` on an existing path, use
`linux.ResolvePath`. The package follows symbolic links and returns an
absolute path. Handle its error when a path is missing or inaccessible.

```foundation
package resolveguide

import linux

fn main() i32 {
    const resolved = linux.ResolvePath("current") else { return 1 }
    print(resolved)
    0
}
```

Use a project script for registry dependencies. The prompt runs against the
installed SDK prelude and does not resolve packages from the current directory.

## MCP execution

Start the local stdio server with `fnsh --mcp`. Read the guide at
`foundation://fnsh/guide`. Call `fnsh_run` with a `source` string that contains
Foundation code. On a shared connection, give each caller its own `session`
name, for example `"session": "agent-a"`. Calls in a session run in request
order. Bindings, functions, directory and environment changes survive between
calls in that session. Calls without a name share the default session. Use
`reset: true` to clear the foreground state for the selected session.

Different sessions run in parallel. The server allows 16 named sessions per
connection, and runs up to four tool requests at once. Set
`FOUNDATION_FNSH_MCP_WORKERS` to an integer from 1 to 16 before starting the
server to change that limit. The limit applies to tool requests. Background
jobs keep running after their submission returns.

Optional arguments include `cwd`, `env`, `stdin`, `timeoutMs`, and
`maxOutputBytes`. The directory and environment overrides apply to that call.
Without `stdin`, reads see end of file. Output and diagnostics have separate
text previews and paths to the complete files. `status` is the last process
status and `blockStatus` reports execution of the block. The foreground
timeout defaults to 30 seconds. Cancellation or timeout interrupts child
commands and preserves the session. If the Foundation cell itself stops
responding, the server restarts the worker and reports `sessionReset`.

For a long build, pass `background: true`. The response contains a `jobId`
and paths to read while it runs. Use `action: "list"`, `"wait"`, or `"stop"`
on the same tool with the same `session` name. Pass the `jobId` to wait or stop. Background submissions
start in their own session and do not share foreground bindings. Specify
`cwd` and `env` when they need overrides. They end when the connection closes.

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

Use `captureOutput(program, arguments)` for a command's stdout and stderr as
UTF-8 text, plus its exit status. Use `pipeStatuses` for every exit code in an
N-stage pipeline and `capturePipeline` for those exit codes alongside the
final stdout and the stages' stderr. Call `command.MergeStderr()` before
queuing a stage to pipe its stderr with its stdout. To write both streams to
one file, use `redirectMerged`. Use `runFor`, `captureFor`, and `pipeFor`
with a timeout in milliseconds. A command terminated at its deadline returns
124. A command with `SetTimeout` in an N-stage pipeline sets a deadline for
that pipeline.

Use `which` to search `PATH`, `glob` for sorted `*`, `?`, and bracket
matches, and `listDir` for sorted directory entries. `readText`, `writeText`,
`appendText`, `exists`, `mkdir`, and `removeFile` work on files directly.
`getEnv`, `setEnv`, and `unsetEnv` edit the shell environment. In a script
used as a hook, read its entire UTF-8 input with `readStdin()`.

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

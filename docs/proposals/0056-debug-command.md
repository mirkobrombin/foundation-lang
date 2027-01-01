# 0056: A command that opens a debugger

Status: proposed

## User problem

Programs built with LLVM and Forge carry debug info, and the SDK has scripts that show Foundation
values in gdb and lldb. To use them, a user has to build a program, know where the SDK keeps the
script for the debugger, load it, and tell the debugger where the standard library is. An editor
has to know the same.

## Design

```sh
foundationc debug <source-or-project> [<option of run>]... [-- <argument>...]
foundationc debug <source-or-project> -o <executable> [<option of build>]...
foundationc debug --adapter
```

The first form builds the program as `run` does and opens it in a debugger with the arguments set.
The program does not start by itself, so there is time for breakpoints. The terminal, its signals
and the exit status belong to the debugger. The program is removed when the debugger ends.

The debugger is gdb, or lldb where there is no gdb. On macOS lldb comes first.
`FOUNDATION_DEBUGGER` names another one. It is an lldb if the name of its file contains `lldb`.

The second form builds a program for a debugger that starts later, and starts none. On macOS it also
writes the debug info next to the program.

The third form is for editors. It becomes the adapter that the debugger brings along, `gdb
--interpreter=dap` or `lldb-dap`, with the same script loaded. Foundation has no adapter of its
own. gdb has an adapter since version 14, and `lldb-dap` can load the script since version 19. The
editor builds the program with the second form first, so that errors of the compiler appear as such,
and names it in the `launch` request.

Accepted:

```sh
foundationc debug . --backend forge -- --port 8080
FOUNDATION_DEBUGGER=lldb-21 foundationc debug hello.fn
foundationc debug . -o build/shop
```

Rejected:

```sh
foundationc debug hello.fn --backend c                          # no debug info
foundationc debug hello.fn -o hello --resident                  # ends with the build
foundationc debug hello.fn --triple aarch64-unknown-linux-gnu   # not for this machine
```

## Compatibility

Nothing changes for source, packages, libraries or the other commands.

## Diagnostics

`FDN8011` also covers `debug` for code of another machine. The command has messages without a code
for the C backend, for Windows, and for a missing debugger.

## Implementation

Only the self-hosted driver has the command. The scripts in `tools/debugger` tell the debugger
where the standard library is, also when a user loads them by hand. The compiler starts no
debugger while it builds, and it adds no dependency: without gdb and lldb only this command fails.

On macOS lldb finds the lines of a program only while the object of the build exists, so `debug`
runs `dsymutil` before the object goes. It comes with the command line tools of Xcode, as the linker
does.

## Tests

With both backends and gdb: arguments with spaces, a stop inside the standard library with its
source, values by the script, the exit status, nothing left behind, the first answer of the
adapter, a program built with `-o`, and the refusals. On macOS with Forge and lldb: lines, values
and library sources from the `.dSYM`, and functions that share a name.

## Alternatives

- An own debugger or adapter would repeat what gdb and lldb do and has to be kept working on every
  system.
- An option of `run` would hide that the program does not start by itself.
- Starting the program at once leaves no time for breakpoints.

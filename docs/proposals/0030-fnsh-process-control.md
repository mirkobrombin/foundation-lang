# 0030: fnsh process control

Status: accepted

## User problem

A user or coding agent running Foundation in fnsh needs to capture output,
redirect stderr into a pipeline, and stop a command at a deadline. Returning
only the final exit code loses failures from the earlier stages.

## Design

`std.process.Command.MergeStderr()` duplicates the effective stdout onto
stderr. Set file redirections before merging. An explicit stderr file and
merge are mutually exclusive.

`Command.SetTimeout(milliseconds)` selects a deadline for the next run or
capture. Zero selects the existing untimed behavior. The maximum is 24 hours.
A process killed at its deadline returns 124. A pipeline uses the shortest
nonzero deadline of its stages for the entire pipeline.

`std.process.CapturePipeline` consumes the existing command queue. It returns
the exit codes in stage order, the final stage's stdout and the stages' stderr
as UTF-8. Explicit file redirections take precedence over capture. Each
captured text stream has a 16 MiB limit. Capture files are removed when the
operation returns.

fnsh exposes these operations in scripts and through its prompt. The
`fnsh --mcp` stdio server runs the same compiler session. Its outer deadline
also applies to child processes started by the submission.

## Compatibility and diagnostics

Existing command and pipeline calls remain valid. The runtime keeps the
existing C entry points and adds the new shell operations separately.
An invalid deadline returns `InvalidArgument`. A platform without these
operations returns `Unavailable`.

## Verification

`fnsh.mcp` drives the public stdio launcher. It verifies capture, stdin,
command deadlines, cancellation, and retained session state.

## Alternatives

Delegating to a platform shell would require a second syntax and would lose
the command queue's typed arguments. Running each MCP call in a fresh
compiler would discard the prompt's bindings and compiled cells.

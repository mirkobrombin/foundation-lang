# Use Foundation with a coding agent

The Foundation SDK includes `foundation-mcp`, a local MCP server that uses
newline-delimited JSON-RPC over standard input and output. It works with MCP
clients that can launch a local stdio server. The server reads reference pages,
templates and tools from the SDK it was installed with.

## Connect the SDK

Add the SDK's `bin` directory to your path. Run:

```sh
foundation-mcp config
```

Add the returned command and arguments to your client's local MCP server
configuration. Use `foundation` as the server name. The command points to the
installed executable. Use the same command with the `stdio` argument for an
editor, terminal agent or other client that accepts a command directly.

The server provides these tools:

| Tool | Arguments | Behavior |
| --- | --- | --- |
| `sdk_check_update` | None | Check for a newer stable SDK and read its release notes. |
| `guide` | optional `topic`, optional `heading` | Read how to write Foundation, an error code, or the signatures of a standard module. |
| `reference_search` | `query` | Search headings in this SDK's bundled reference, and the registry packages by name and description. |
| `reference_read` | `path`, optional `heading` | Read a page from the reference index or one of its sections. |
| `project_init` | `path`, `name`, `kind` | Create an application or library in a new directory. |
| `project_layout` | `path` | Read the package source and test roots and active FCS profile. |
| `project_verify` | `path` | Run the compiler and FCS checks with this SDK. |

Give the server an absolute path when the client and your command shell use
different working directories. Compiler diagnostics include their FDN or FCS
code and source location.

On startup, the server uses `curl`, if available, to check the latest stable
release on GitHub. It tells the client when a newer SDK is available. The
installed SDK stays in use until you choose to update it. Set
`FOUNDATION_MCP_OFFLINE=1` in the server environment to disable release checks.

## Read the guide

`foundationc guide` prints a short guide to writing Foundation, with the forms that differ from
other languages. It works offline and is about the installed SDK.

```sh
foundationc guide                # the guide
foundationc guide std            # the modules of the standard library
foundationc guide std.map        # every signature of one module
foundationc guide FDN2073        # what an error code wants
foundationc guide language tasks # a chapter of the language reference
```

The same files are in `skills/foundation` of the SDK. An agent that loads skills from a directory
can use that directory as it is.

## Create and verify a project

```sh
foundation-mcp init ./order example.order application
cd order
foundation-mcp verify .
foundationc test .
```

Use `library` as the last argument to create a library. Both templates declare
`language 1` and `fcs strict`, generate a lock for the current host, and include
`src/`, `tests/`, a short `AGENTS.md`, and a GitHub Actions workflow. The
workflow installs the same SDK version and runs the same verification command
before running tests with the runner's C toolchain. CI resolves a Linux lock when the starter was created
on another target.

The compiler reads the source and test roots from the manifest. Existing
projects keep their manifest's FCS profile. For a multi-package repository, verify each member at its own package directory.

## Change the order workflow

Ask your agent to add a `Cancelled` state and a `Cancel` transition from
`Submitted`. Add a test that submits a draft and then cancels it. Verify the
project and run the tests.

To see the checks respond, change the transition destination to `Canceled`
while the state is named `Cancelled`, then run `foundation-mcp verify .`.
The compiler reports `FDN1210` for the unknown state.
Restore the destination, remove the documentation above `Order`, and rerun
verification. FCS Strict reports `FCS2001` for the missing documentation. Restore the
comment and rerun both commands before committing.

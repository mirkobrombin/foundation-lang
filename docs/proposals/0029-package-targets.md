# 0029: Package targets

Status: proposed

## User problem

A package can select target-specific dependencies, native sources, and native links, but it cannot
say that the package as a whole exists only for some targets. A Linux system-interface package that
calls `syscall` compiles only for `linux`, because the intrinsic is valid only there (`FDN2531`).
Tools that check a package for every target, such as a registry that verifies a release for
`linux`, `macos`, and `windows`, see a compile failure for the other targets and cannot tell it
apart from a broken release. Consumers that resolve for an unsupported target learn about the
problem only from a compiler error inside the dependency's source.

## Design

`foundation.package` accepts a repeatable `target` directive with one selector:

```text
format foundation.package/v1
name foundation.linux
version 0.1.49
language 1
target linux
source src
```

A selector is `linux`, `macos`, `windows`, `freestanding`, or `hosted`, with the same meaning as the
`target` qualifier on `dependency`, `native_source`, and `native_link`. A package supports a target
when any of its `target` directives selects it. A manifest without `target` directives supports
every target, so existing manifests keep their behavior.

Each directive takes exactly one selector. Two directives cannot cover the same target, so
`target hosted` with `target macos` is rejected, as are duplicates and unknown names:

```text
target linux
target windows       # accepted: two disjoint targets
target hosted        # accepted: linux, macos, and windows
target linux windows # rejected: one selector per directive
target plan9         # rejected: unknown selector
```

The canonical manifest renders the directives in selector order, after the FCS directives and
before `source`. Because the canonical manifest is covered by the package digest, the declared
targets are part of the immutable release content.

Resolution, fetching, requirement reports, checking, and building compare the selected target with
the declared targets:

- When the root package does not support the selected target, `package resolve`, `package fetch
  --target`, `package requirements`, `package check`, and every command that loads a locked project
  fail with `FDN4056` before reading the lock.
- During version solving, a release that does not support the selected target is not a candidate.
  The solver selects the newest release that satisfies the requirement and supports the target.
  When every release that satisfies the requirement is unsupported, resolution fails with
  `FDN4056` naming the newest such release, its declared targets, and the requirement path.
- Loading a locked project checks every locked dependency again, so a lock written for an
  unsupported target fails with `FDN4056` instead of a compile error.

The lock does not repeat the declared targets. It already records the one selected target, and
every locked package's manifest is pinned by its digest, so the declaration cannot change without
changing the lock. Package Interface IR records the declared targets as a sorted `targets` array
after `target` and declares `abi_minor` 5 when the manifest declares targets. Interfaces for
packages without `target` directives keep their bytes.

## Compatibility

The directive is additive to `foundation.package/v1`. Manifests without it, their digests, their
locks, and their interfaces are unchanged. A toolchain released before this proposal reports
`FDN4012` for the unknown directive, so a package that declares targets requires a toolchain that
implements this proposal. Tools that must run on an older toolchain can read the directive from the
manifest text: it is one line of the form `target <selector>`.

PII minor 5 adds the optional `targets` field. The compatibility contract already allows PII minor
versions to add metadata fields within ABI major 1.

## Diagnostics

- `FDN4016`: a `target` directive has no selector, more than one selector, an unknown selector, or
  a selector that overlaps an earlier `target` directive.
- `FDN4056`: the root package or a dependency does not support the selected target. The message
  names the package, its version, the selected target, the declared targets, and, for a dependency,
  the requirement path or the consuming root package.

## Implementation

The stage0 and self-hosted compilers parse and render the directive in the manifest model, filter
candidates in the resolver, check the root in `package requirements` and `package fetch`, check the
root and every locked dependency when loading a locked project, and emit the `targets` PII field.
The package manifest documentation in `language.md`, the CLI notes in `compiler.md`, and the PII
notes in `compatibility.md` describe the directive.

## Tests

Package unit tests cover parsing, canonical rendering, overlap and syntax rejection, support
queries, PII rendering, version fallback to a release that supports the target, dependency
rejection with the requirement path, and root rejection for `hosted` under `freestanding`. The
`packages.targets` command test, which the self-hosted verification also runs, covers `inspect`,
`resolve`, `check`, `requirements`, and `fetch` for a Linux-only package, registry fallback and
rejection, a path dependency, and a lock rewritten for an unsupported target. The self-hosted
verification requires identical snapshots of a package that declares a target.

## Alternatives

Annotating every declaration with `@target` keeps the package compilable for every target, but a
package whose purpose is one operating system would then export an empty API elsewhere and fail
only at the consumer's call site. Letting registries skip targets that fail to compile hides real
regressions. Recording the targets in the lock would duplicate digest-pinned manifest content and
change the lock format for every package.

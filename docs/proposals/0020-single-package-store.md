# 0020: One package store

Status: accepted

## User problem

Two programs keep their own copy of every registry package:

- **`foundation`, the build tool.** It downloads releases into a versioned directory registry
  under `~/.cache/foundation/build/registry/<registry>/<name>/<version>`, then passes that
  directory to the compiler as a local registry.
- **`foundationc`.** It verifies and copies the same sources into its content-addressed cache
  under `~/.cache/foundation/packages/sha256/<digest>`.

The two copies drift apart, and users see the result as errors that do not describe the cause:

- **`FDN4105` "lock is stale".** The tool's mirror keeps every version it has ever downloaded.
  When a newer version of a dependency appears in it, resolution against the mirror selects that
  version and no longer matches a lock that pins the older one, even though the lock is valid
  against the registry.
- **`FDN4052` from `package resolve`.** Run directly, the compiler does not know the registry
  the tool would have mirrored.
- **Every build gets an isolated cache.** Build scripts give each package its own cache and home
  directory, only to avoid the two problems above.

## Design

### One store, owned by the compiler

`foundationc` owns the only package store:

```text
$FOUNDATION_HOME/store/sha256/<digest>/          verified package sources
$FOUNDATION_HOME/registries/<identity>/<name>.json  cached release index per package
```

`FOUNDATION_HOME` defaults to the platform cache directory followed by `foundation`. It replaces
`FOUNDATION_BUILD_CACHE` for package content and the default `--cache` path. Build artifacts stay
in a separate build cache, which the tool may keep.

### Remote registries in the compiler

`--registry <identity>=<url>` accepts HTTPS URLs as well as local directories. With a URL, the
compiler reads the registry's release index for the packages it needs, records it in the index
cache, and downloads only the releases resolution selects, straight into the store, verified by
digest. Configured registries are read from `$FOUNDATION_HOME/registries.conf`, so every command
finds them without flags.

### Resolution against the lock

- With a lock, `fetch`, `check`, `build`, and `test` use the locked releases exactly. They verify
  that each locked digest is present in the store, or download that exact release. They never
  resolve again, so a newer release in any cache cannot make a valid lock stale.
- `FDN4105` is reported only when the manifest's requirements no longer accept the locked
  versions. The message names the package, the locked version, and the requirement.
- `package resolve` and `package update <name>` are the only commands that select new versions,
  and they read the registry index, not the store.

### The build tool

`foundation` becomes a thin driver over `foundationc package` and `foundationc build`. It keeps
workspaces, the scheduler, the build cache, and publishing, but no longer holds package sources
or a registry mirror. Its `--registry` option is passed through to the compiler.

### Offline and reproducible builds

- `--offline` forbids network access: every locked digest must already be in the store.
- `foundationc package vendor <project> -o <dir>` copies the locked releases into a directory
  registry for air-gapped builds. Distribution build systems use it instead of one cache per
  package.

### Migration

On first use, the compiler imports verified entries from the old compiler cache into the store,
by digest, without network access. The old build-tool mirror is ignored and can be deleted;
`foundation cache clean --legacy` removes it.

## Compatibility

Lock and manifest formats are unchanged. `--cache` keeps working and selects a store root.
`FOUNDATION_BUILD_CACHE` keeps selecting the build artifact cache. Builds that passed before keep
passing. Builds that failed with a spurious `FDN4105` now pass.

## Diagnostics

- `FDN4105` now reports only a manifest requirement that rejects a locked version, with package,
  locked version, and requirement in the message.
- `FDN4130`: `--offline` and a locked digest missing from the store.
- `FDN4131`: a registry URL that does not answer with a valid release index; the HTTP status or
  network error is attached.

## Implementation

- Stage0 and the self-hosted compiler: the store layout, the HTTPS registry client (the
  self-hosted compiler uses `std.net` and the existing TLS provider), lock-exact fetching,
  `registries.conf`, `--offline`, `package vendor`, and the migration.
- `foundation-build`: removal of the mirror; pass-through of registry options.

## Tests

- A lock pinning version 1.0.0 builds while the store and the registry also hold 1.1.0.
- A manifest requirement changed to `^2.0.0` reports `FDN4105` naming the package and the locked
  version.
- `package resolve` run alone finds the configured registry.
- `--offline` with a complete store succeeds, and reports `FDN4130` with a missing digest.
- `package vendor` output builds in a network namespace with no network.
- Two projects that share a dependency store it once.
- Migration imports an old cache and the next build downloads nothing.

## Alternatives

- Keep both caches and synchronize them. Rejected: it keeps two sources of truth and every
  synchronization bug becomes a stale-lock error.
- Make the build tool own the store and the compiler read it. Rejected: the compiler must work
  without the tool, for editors, CI, and direct use.

# Benchmarks

`benchmarks/bench.fn` records reproducible build and size measurements for the current
toolchain. It is a Foundation script that runs with the SDK shell or `fnsh` and uses
`std.process`, `std.time`, `std.fs`, and `std.path`; it does not depend on Python. It does not
publish comparative claims; a result is a measurement with the toolchain, target, and compiler
path recorded alongside it.

## Run

```sh
fnsh benchmarks/bench.fn --smoke --compiler build/dev/foundationc
fnsh benchmarks/bench.fn --full --compiler build/dev/foundationc --json bench.json
# or, from a build tree without an installed fnsh next to foundationc:
build/dev/foundationc shell-run benchmarks/bench.fn --smoke --compiler build/dev/foundationc
```

`--smoke` measures `check`, `emit-js`, C11 build and execution of a small deterministic
program. It is suitable for a CI job because it checks that every measured path succeeds.
`--full` adds the LLVM build and incremental cache measurements when Clang and LLD are
available for the host target.

## Metrics

- `check_seconds`: front-end check of the fixture file.
- `emit_js_seconds` and `emit_js_bytes`: JavaScript emission time and output size.
- `c_build_seconds`, `c_binary_bytes`, `c_run_seconds`: C11 backend build and execution.
- `llvm_build_seconds`, `llvm_binary_bytes`: LLVM backend build when requested.
- `incremental_cold_seconds`, `incremental_warm_seconds`: first and repeated incremental
  cache builds when requested.

## Methodology

Each measurement runs in a fresh temporary directory so no previous output is reused.
The fixture is a fixed Foundation program with one loop and one function call. Timings
include process startup and use the host wall clock. Results are preliminary unless they
are recorded in a release report with the exact commit, toolchain archive, target
triple, CPU, and compiler flags. Compare only runs with the same fixture, host class,
and toolchain mode. Never present a single run as a statistical benchmark without the raw
JSON.

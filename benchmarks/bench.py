#!/usr/bin/env python3
"""Reproducible Foundation build measurements.

Usage:
  python3 benchmarks/bench.py --smoke --compiler build/dev/foundationc
  python3 benchmarks/bench.py --full --compiler build/dev/foundationc --json out.json

The smoke profile checks that every measured step succeeds and records raw timings.
The full profile also measures incremental builds when the target host supports an
incremental cache (LLVM backend with Clang and LLD).
"""
import argparse
import json
import os
import shutil
import subprocess
import sys
import tempfile
import time
from pathlib import Path

PROGRAM = """package bench.program

fn sumTo(limit i32) i32 {
    var index i32 = 0
    var total i32 = 0
    while index < limit {
        total = total + index
        index = index + 1
    }
    total
}

fn main() i32 {
    const result = sumTo(1000)
    if result != 499500 return 1
    print("ok")
    0
}
"""


def run(command, cwd, env):
    started = time.perf_counter()
    result = subprocess.run(
        command, cwd=cwd, env=env, text=True,
        stdout=subprocess.PIPE, stderr=subprocess.PIPE, timeout=600,
    )
    elapsed = time.perf_counter() - started
    if result.returncode != 0:
        sys.stderr.write(
            "command failed: " + " ".join(command) + "\n" +
            result.stdout + result.stderr)
        raise SystemExit(result.returncode)
    return elapsed, result.stdout


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--smoke", action="store_true")
    parser.add_argument("--full", action="store_true")
    parser.add_argument("--compiler", default="foundationc")
    parser.add_argument("--json", default="")
    args = parser.parse_args()
    if not args.smoke and not args.full:
        args.smoke = True
    compiler = str(Path(args.compiler).resolve())
    env = dict(os.environ)
    env.setdefault("FOUNDATION_SDK_ROOT", str(Path(compiler).parent.parent))
    env.setdefault("FOUNDATIONC", compiler)
    with tempfile.TemporaryDirectory(prefix="foundation-bench-") as directory:
        work = Path(directory)
        source = work / "program.fn"
        source.write_text(PROGRAM, encoding="utf-8")
        metrics = {}
        elapsed, _ = run([compiler, "check", str(source)], work, env)
        metrics["check_seconds"] = elapsed
        elapsed, _ = run([compiler, "emit-js", str(source), "-o", "program.mjs"], work, env)
        metrics["emit_js_seconds"] = elapsed
        js_size = (work / "program.mjs").stat().st_size
        metrics["emit_js_bytes"] = js_size
        c_binary = work / "program-c"
        elapsed, _ = run(
            [compiler, "build", str(source), "-o", str(c_binary), "--backend", "c"],
            work, env)
        metrics["c_build_seconds"] = elapsed
        metrics["c_binary_bytes"] = c_binary.stat().st_size
        elapsed, _ = run([str(c_binary)], work, env)
        metrics["c_run_seconds"] = elapsed
        if args.full:
            llvm_binary = work / "program-llvm"
            elapsed, _ = run(
                [compiler, "build", str(source), "-o", str(llvm_binary), "--backend", "llvm"],
                work, env)
            metrics["llvm_build_seconds"] = elapsed
            metrics["llvm_binary_bytes"] = llvm_binary.stat().st_size
            cache = work / "cache"
            elapsed, _ = run(
                [compiler, "build", str(source), "-o", str(llvm_binary),
                 "--backend", "llvm", "--incremental-cache", str(cache)],
                work, env)
            metrics["incremental_cold_seconds"] = elapsed
            source.write_text(PROGRAM + "\n", encoding="utf-8")
            elapsed, _ = run(
                [compiler, "build", str(source), "-o", str(llvm_binary),
                 "--backend", "llvm", "--incremental-cache", str(cache)],
                work, env)
            metrics["incremental_warm_seconds"] = elapsed
        payload = {"schema": "foundation.benchmarks/v1", "metrics": metrics}
        text = json.dumps(payload, sort_keys=True, indent=2)
        print(text)
        if args.json:
            Path(args.json).write_text(text + "\n", encoding="utf-8")


if __name__ == "__main__":
    main()

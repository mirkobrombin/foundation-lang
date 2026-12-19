#!/usr/bin/env python3
"""Compare Foundation IR output across C11, LLVM, and JavaScript backends."""
import argparse
import os
import subprocess
import sys
import tempfile
from pathlib import Path

FIXTURES = {
    "arithmetic": """fn main() i32 {
    var total i32 = 0
    var index i32 = 0
    while index < 20 {
        total = total + index * 3
        index = index + 1
    }
    print("total=")
    print("")
    if total != 570 return 1
    print("570")
    0
}
""",
    "ownership": """struct Bucket {
    value i32
}

fn main() i32 {
    var bucket Bucket = Bucket { value = 7 }
    const first = bucket.value
    bucket.value = first + 35
    const result = bucket.value
    if result != 42 return 1
    print("42")
    0
}
""",
}


def run(command, cwd, env, timeout=120):
    return subprocess.run(
        command, cwd=cwd, env=env, text=True,
        stdout=subprocess.PIPE, stderr=subprocess.PIPE, timeout=timeout,
    )


def require(command, cwd, env):
    result = run(command, cwd, env)
    if result.returncode != 0:
        sys.stderr.write("failed: " + " ".join(command) + "\n" +
                         result.stdout + result.stderr)
        raise SystemExit(result.returncode)
    return result


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--compiler", default="foundationc")
    parser.add_argument("--engines", default="c,js,llvm")
    args = parser.parse_args()
    compiler = str(Path(args.compiler).resolve())
    engines = [engine for engine in args.engines.split(",") if engine]
    env = dict(os.environ)
    env.setdefault("FOUNDATION_SDK_ROOT", str(Path(compiler).parent.parent))
    env.setdefault("FOUNDATIONC", compiler)
    with tempfile.TemporaryDirectory(prefix="foundation-differential-") as directory:
        work = Path(directory)
        for name, source in FIXTURES.items():
            path = work / (name + ".fn")
            path.write_text(source, encoding="utf-8")
            outputs = {}
            if "c" in engines:
                binary = work / (name + "-c")
                require([compiler, "build", str(path), "-o", str(binary),
                         "--backend", "c"], work, env)
                outputs["c"] = require([str(binary)], work, env)
            if "llvm" in engines:
                binary = work / (name + "-llvm")
                require([compiler, "build", str(path), "-o", str(binary),
                         "--backend", "llvm"], work, env)
                outputs["llvm"] = require([str(binary)], work, env)
            if "js" in engines:
                module = work / (name + ".mjs")
                require([compiler, "emit-js", str(path), "-o", str(module)],
                        work, env)
                runner = work / (name + "-js-run.mjs")
                runner.write_text(
                    "import('./" + name + ".mjs').then(async m => {\n"
                    "  const code = await (m.main ? m.main() : 0);\n"
                    "  process.exit(typeof code === 'number' ? code : 0);\n"
                    "});\n", encoding="utf-8")
                result = run(["node", str(runner)], work, env)
                if result.returncode != 0:
                    sys.stderr.write("js run failed for " + name + ": " +
                                     result.stdout + result.stderr)
                    raise SystemExit(1)
                outputs["js"] = result
            if not outputs:
                sys.stderr.write("no engine ran for " + name + "\n")
                raise SystemExit(1)
            for engine in engines:
                if engine not in outputs:
                    sys.stderr.write("missing engine output: " + engine + "\n")
                    raise SystemExit(1)
            baseline = next(iter(outputs.items()))
            for engine, result in outputs.items():
                if (result.returncode != baseline[1].returncode or
                        result.stdout != baseline[1].stdout):
                    sys.stderr.write(
                        f"differential mismatch {name}: {baseline[0]} vs {engine}\n")
                    raise SystemExit(1)
            print(name + ": " + ", ".join(sorted(outputs)) + " match")


if __name__ == "__main__":
    main()

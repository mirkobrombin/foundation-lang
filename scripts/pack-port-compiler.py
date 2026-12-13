import gzip
import json
from pathlib import Path
import re
import shutil
import sys

sdk, work, out = map(Path, sys.argv[1:])
llvm = work / "package" / "compiler"
loader = (llvm / "Compiler.js").read_text()
package = re.search(r"loadPackage\(\{files:\[(.*?)\],remote_package_size:\d+\}\)", loader)
source = (llvm / "Compiler.data").read_bytes()
headers = {"float.h", "limits.h", "stdbool.h", "stddef.h", "stdint.h", "stdatomic.h"}
data = bytearray()
files = []
for name, start, end in re.findall(r'\{filename:"([^"]+)",start:(\d+),end:(\d+)\}', package[1]):
    prefix = "/lib/clang/23/include/"
    relative = name.removeprefix(prefix)
    if name.startswith(prefix) and (relative in headers or relative.startswith(("__stddef_", "__float_"))):
        offset = len(data)
        data.extend(source[int(start):int(end)])
        files.append(f"{{filename:{json.dumps(name)},start:{offset},end:{len(data)}}}")
assert len(files) >= len(headers)
manifest = "loadPackage({files:[" + ",".join(files) + f"],remote_package_size:{len(data)}}})"
(out / "llvm.mjs").write_text(loader[:package.start()] + manifest + loader[package.end():])
(out / "Compiler.data").write_bytes(data)
for name, binary in (("llvm", llvm / "Compiler.wasm"), ("foundation", out / "foundation.wasm")):
    with binary.open("rb") as source, (out / (name + ".wasm.gz")).open("wb") as target:
        with gzip.GzipFile(fileobj=target, mode="wb", compresslevel=5, mtime=0) as compressed:
            shutil.copyfileobj(source, compressed)
(out / "foundation.wasm").unlink()
shutil.copytree(llvm / "licenses", out / "llvm-licenses", dirs_exist_ok=True)
for name in ("LICENSE-APACHE", "LICENSE-MIT"):
    shutil.copyfile(sdk / name, out / ("foundation-" + name))

sources = {}
for path in (sdk / "std").rglob("*.fn"):
    sources["/sdk/" + path.relative_to(sdk).as_posix()] = path.read_text()
project = Path("examples/website")
for name in ("foundation.package", "foundation.lock"):
    sources["/app/" + name] = (project / name).read_text()
for unit in ("list", "queue"):
    contents = (sdk / f"std/collections/{unit}.fn").read_text()
    contents = contents.replace("package std.collections", "package website.examples")
    sources[f"/app/src/{unit}.fn"] = re.sub(r"^(import std.concurrent|@concurrent\.Transferable\(\))\n", "", contents, flags=re.M)
sources["/app/src/bridge.fn"] = Path("examples/port/adapter.fn").read_text()
(out / "sources.json").write_text(json.dumps(sources, separators=(",", ":")))

headers = {}
runtime = sdk / "runtime"
for directory, prefix in (("include/foundation", "foundation/"), ("src", "")):
    for path in (runtime / directory).glob("*.h"):
        headers["/build/include/" + prefix + path.name] = path.read_text()
headers["/build/include/website_examples.h"] = "fdn_string render_note(const fdn_string *);\n"
for name in ("core", "core_print"):
    headers[f"/build/{name}.c"] = (runtime / "src" / (name + ".c")).read_text()
host = (project / "host.c").read_text().split("__attribute__", 1)[0]
host = host.replace("storage[65536]", "storage[2097152]").replace("name[256]", "name[16384]")
headers["/build/host.c"] = host + Path("examples/port/input.c").read_text()
(out / "runtime.json").write_text(json.dumps(headers, separators=(",", ":")))

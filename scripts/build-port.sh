#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
out=public/port-runtime
work=${1:?Pass a runtime build directory}
mkdir -p "$out" "$work"
GOOS=js GOARCH=wasm go build -p 2 -trimpath -ldflags="-s -w" -o "$out/notes.wasm" examples/port/notes.go examples/port/browser.go
cp "$(go env GOROOT)/lib/wasm/wasm_exec.js" "$out/"
cp "$(go env GOROOT)/LICENSE" "$out/LICENSE"
rustc --target wasm32-unknown-unknown --crate-type cdylib \
    -C opt-level=s -C strip=symbols examples/port/browser.rs -o "$out/rust.wasm"
mkdir -p "$out/py" "$out/ts"
npm pack --silent --ignore-scripts --pack-destination "$work" pyodide@0.27.7 typescript@5.9.3
tar xzf "$work/pyodide-0.27.7.tgz" -C "$out/py" --strip-components=1 \
    package/pyodide.js package/pyodide.asm.js package/pyodide.asm.wasm package/python_stdlib.zip package/pyodide-lock.json
tar xzf "$work/typescript-5.9.3.tgz" -C "$out/ts" --strip-components=1 package/lib/typescript.js package/LICENSE.txt

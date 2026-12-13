#!/bin/sh
set -eu

cd "$(dirname "$0")/.."
work=$(mktemp -d "${TMPDIR:-$PWD}/foundation-web-examples.XXXXXX")
trap 'rm -rf "$work"' EXIT
compiler=${FOUNDATIONC:-foundationc}
clang=${CLANG:-clang}
project=examples/website
output=public/examples/runtime
mkdir -p "$output"

"$compiler" build-library "$project" -o "$work/dist" --kind static \
    --target freestanding --triple wasm32-unknown-unknown --backend llvm --cc "$clang"
"$clang" --target=wasm32-unknown-unknown -fuse-ld=lld -ffreestanding -nostdlib -O2 \
    -I "$work/dist/include" -Wl,--no-entry -Wl,--export-memory \
    -Wl,--export=example_transition,--export=example_workflow,--export=example_channel,--export=example_http \
    -Wl,--export=knot_project \
    -Wl,--export=orbit_gravity,--export=orbit_contact,--export=orbit_score \
    "$project/host.c" "$work/dist/lib/"*.a -o "$work/examples.wasm"
cp "$work/examples.wasm" "$output/examples.wasm"

"$compiler" check "examples/ownership/valid.fn"
if "$compiler" check "examples/ownership/moved.fn" > "$work/ownership.txt" 2>&1; then
    printf '%s
' 'Expected the use-after-move check to fail.' >&2
    exit 1
fi
sed 's|^.*ownership/moved.fn:|moved.fn:|' "$work/ownership.txt" > "$output/ownership.txt"

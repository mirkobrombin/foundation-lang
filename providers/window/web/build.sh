#!/bin/sh
# Builds a web page from a program that uses foundation.ui.window.
# usage: build.sh PROJECT FOLDER
# Needs foundationc, and Clang and wasm-ld 21 or newer. The variables FOUNDATIONC,
# CLANG and WASM_LD can name them.
set -eu
project=${1:?usage: build.sh PROJECT FOLDER}
folder=${2:?usage: build.sh PROJECT FOLDER}
here=$(cd "$(dirname "$0")" && pwd)
foundationc=${FOUNDATIONC:-foundationc}
clang=${CLANG:-clang}
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
cp -r "$project/." "$work/project"
# The lock of the project is for the system that it was made on.
rm -f "$work/project/foundation.lock"
"$foundationc" package resolve "$work/project" --target freestanding
"$foundationc" build-library "$work/project" -o "$work/library" --kind static --target freestanding \
    --triple wasm32-unknown-unknown --cc "$clang"
mkdir -p "$folder"
"${WASM_LD:-wasm-ld}" --no-entry --gc-sections --strip-all -z stack-size=1048576 --whole-archive \
    "$work"/library/lib/*.a -o "$folder/program.wasm"
cp "$here/window.mjs" "$here/shaders.mjs" "$here/mono.ttf" "$here/DEJAVU-LICENSE.txt" "$folder"
[ -e "$folder/index.html" ] || cp "$here/index.html" "$folder"

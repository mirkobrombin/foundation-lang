#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
sdk=${FOUNDATION_SDK_ROOT:?Set FOUNDATION_SDK_ROOT to the release SDK}
work=${1:?Pass a compiler build directory}
out=$PWD/public/port-runtime
mkdir -p "$work" "$out"
git archive "v$(node --input-type=module -e 'import { sdkVersion } from "./src/site.mjs"; console.log(sdkVersion)')" compiler/selfhost |
    tar -xf - -C "$work"
project=$work/compiler/selfhost
cp examples/port/compiler/main.fn "$project/src/main.fn"
"$sdk/bin/foundationc" package resolve "$project"
"$sdk/bin/foundationc" emit-c "$project" -o "$work/compiler.c"
emcc "$work/compiler.c" examples/port/compiler/executable.c \
    "$sdk/runtime/src/core.c" "$sdk/runtime/src/runtime.c" "$sdk/runtime/src/fs_host.c" \
    "$sdk/runtime/src/parse.c" "$sdk/runtime/src/crypto.c" \
    -I"$sdk/runtime/include" -Iexamples/port/compiler -std=gnu11 -O1 \
    -sMODULARIZE -sEXPORT_ES6 -sFORCE_FILESYSTEM -sALLOW_MEMORY_GROWTH \
    -sSTACK_SIZE=16777216 -sINITIAL_MEMORY=33554432 -sMAXIMUM_MEMORY=268435456 \
    -sEXPORTED_RUNTIME_METHODS=FS,callMain,ENV -o "$out/foundation.mjs"
npm pack --silent --ignore-scripts --pack-destination "$work" llvm-explorer@0.11.0
printf '%s  %s\n' defcc196bc5f2fc5f9c5ed42c13ea5515c4341f16cb8279c562b79e88b048eab "$work/llvm-explorer-0.11.0.tgz" | sha256sum -c
tar -xzf "$work/llvm-explorer-0.11.0.tgz" -C "$work" package/compiler/Compiler.js \
    package/compiler/Compiler.wasm package/compiler/Compiler.data package/compiler/licenses
python3 scripts/pack-port-compiler.py "$sdk" "$work" "$out"

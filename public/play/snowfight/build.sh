#!/bin/sh
# Builds snow.wasm with the Foundation SDK, Clang and LLD.
set -e
cd "$(dirname "$0")"
sdk=${FOUNDATION_SDK_ROOT:?Set FOUNDATION_SDK_ROOT to the Foundation SDK}
foundationc="$sdk/bin/foundationc"
target="--target freestanding --triple wasm32-unknown-unknown"

"$foundationc" package resolve . --target freestanding
"$foundationc" build-library . -o build --kind static $target --cc clang
"$foundationc" emit-llvm . -o build/game.ll $target
# The page shows no traces, so the module leaves them out.
sed -i '/call void @fdn_frame_\(enter\|leave\)/d' build/game.ll

flags="--target=wasm32-unknown-unknown -ffreestanding -nostdlib -O3 -flto -mbulk-memory -msimd128 -mnontrapping-fptoint"
clang $flags -I build/include -I "$sdk/runtime/include" -c host.c -o build/host.o
clang $flags -Wno-override-module -c build/game.ll -o build/game.o
clang $flags -fuse-ld=lld -Wl,--no-entry -Wl,--export-memory -Wl,--lto-O3 -Wl,-z,stack-size=262144 \
    build/host.o build/game.o build/lib/*.a -o snow.wasm

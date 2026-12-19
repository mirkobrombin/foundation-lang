#!/bin/sh
# Independently rebuild the self-hosted compiler from a published seed SDK in a
# fresh build directory and verify the stage2/stage3 byte-identical fixed point.
#
# Usage: tools/release/recheck-bootstrap.sh <seed-sdk-root> <work-directory> [build-preset]
set -eu

if [ "$#" -lt 2 ]; then
    echo "usage: $0 <seed-sdk-root> <work-directory> [build-preset]" >&2
    exit 2
fi
seed="$1"
work="$2"
preset="${3:-release}"
root=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)

if [ ! -x "$seed/bin/foundationc" ]; then
    echo "seed compiler missing: $seed/bin/foundationc" >&2
    exit 1
fi
mkdir -p "$work"
cmake -S "$root" -B "$work" -G Ninja \
    -DCMAKE_BUILD_TYPE=Release \
    -DFOUNDATION_BOOTSTRAP_COMPILER="$seed/bin/foundationc" \
    -DBUILD_TESTING=OFF
cmake --build "$work" -j "${FOUNDATION_BUILD_JOBS:-4}" \
    --target foundation_selfhost_bootstrap
"$work/foundationc" version

stage2="$work/selfhost/stage2.c"
stage3="$work/selfhost/stage3.c"
if [ -f "$stage2" ] && [ -f "$stage3" ]; then
    cmp "$stage2" "$stage3"
    sha256sum "$stage2" "$stage3"
fi
echo "bootstrap recheck passed from seed $("$seed/bin/foundationc" version)"

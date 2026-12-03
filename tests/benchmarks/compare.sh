#!/usr/bin/env bash
# Compares the LLVM backend with the C backend built with whole-program optimization.
#
# Usage: tests/benchmarks/compare.sh <foundationc> <work-directory> [runs]
#
# Each kernel is built twice: with `foundationc build` (LLVM, runtime bitcode, LTO) and with
# `foundationc emit-c` compiled together with the runtime sources by the C compiler at -O2 -flto.
# The script reports the best wall time of the runs, the stripped executable size, and the build
# time, then the time to build the self-hosted compiler both ways. It exits with status 1 when the
# LLVM backend loses a measurement by more than the tolerance (default 3 percent, BENCH_TOLERANCE).

set -euo pipefail

if [ "$#" -lt 2 ]; then
    echo "usage: $0 <foundationc> <work-directory> [runs]" >&2
    exit 2
fi

compiler=$(realpath "$1")
work=$2
runs=${3:-5}
root=$(cd "$(dirname "$0")/../.." && pwd)
cc=${CC:-cc}
tolerance=${BENCH_TOLERANCE:-3}
export FOUNDATION_SDK_ROOT=${FOUNDATION_SDK_ROOT:-$root}

mkdir -p "$work"
work=$(realpath "$work")

runtime_sources=()
for name in core runtime fs_host process process_stream_posix process_stream_windows pty_posix \
    pty_windows terminal desktop crypto parse task cancellation channel blocking pool reactor \
    watch resiliency net plugin plugin_sandbox; do
    runtime_sources+=("$root/runtime/src/$name.c")
done

platform_links=(-pthread)
case "$(uname -s)" in
    Linux) platform_links+=(-ldl -lutil -lm) ;;
    Darwin) platform_links+=(-lm -framework ApplicationServices) ;;
esac

now() {
    date +%s.%N
}

elapsed() {
    awk -v start="$1" -v end="$2" 'BEGIN { printf "%.3f", end - start }'
}

best_run() {
    local executable=$1 best="" start end value
    for _ in $(seq "$runs"); do
        start=$(now)
        "$executable" >/dev/null
        end=$(now)
        value=$(elapsed "$start" "$end")
        if [ -z "$best" ] || awk -v a="$value" -v b="$best" 'BEGIN { exit !(a < b) }'; then
            best=$value
        fi
    done
    echo "$best"
}

stripped_size() {
    cp "$1" "$1.stripped"
    strip "$1.stripped"
    wc -c <"$1.stripped" | tr -d ' '
}

build_c_lto() {
    local source=$1 output=$2
    "$compiler" emit-c "$source" -o "$output.c"
    "$cc" -std=c11 -O2 -flto "$output.c" "${runtime_sources[@]}" -I "$root/runtime/include" \
        "${platform_links[@]}" -o "$output"
}

# Prints "win", "tie", or "loss" for the LLVM value against the C value; smaller is better.
verdict() {
    awk -v llvm="$1" -v c="$2" -v tolerance="$tolerance" 'BEGIN {
        if (llvm <= c) { print "win"; exit }
        if (llvm <= c * (1 + tolerance / 100)) { print "tie"; exit }
        print "loss"
    }'
}

losses=0
report() {
    local label=$1 llvm=$2 c=$3 result
    result=$(verdict "$llvm" "$c")
    if [ "$result" = "loss" ]; then
        losses=$((losses + 1))
    fi
    printf '%-34s %14s %14s  %s\n' "$label" "$llvm" "$c" "$result"
}

printf '%-34s %14s %14s  %s\n' "measurement" "llvm" "c+lto" "llvm"
for kernel in oscillator timestamps mixing fft json; do
    source="$root/tests/benchmarks/$kernel.fn"
    start=$(now)
    "$compiler" build "$source" -o "$work/$kernel-llvm"
    end=$(now)
    llvm_build=$(elapsed "$start" "$end")
    start=$(now)
    build_c_lto "$source" "$work/$kernel-c"
    end=$(now)
    c_build=$(elapsed "$start" "$end")
    llvm_output=$("$work/$kernel-llvm")
    c_output=$("$work/$kernel-c")
    if [ "$llvm_output" != "$c_output" ]; then
        echo "$kernel output differs: llvm '$llvm_output', c '$c_output'" >&2
        exit 1
    fi
    report "$kernel run (s)" "$(best_run "$work/$kernel-llvm")" "$(best_run "$work/$kernel-c")"
    report "$kernel stripped size (bytes)" "$(stripped_size "$work/$kernel-llvm")" \
        "$(stripped_size "$work/$kernel-c")"
    report "$kernel build (s)" "$llvm_build" "$c_build"
done

if [ "${BENCH_SELFHOST:-1}" = "1" ]; then
    selfhost="$root/compiler/selfhost"
    start=$(now)
    "$compiler" build "$selfhost" -o "$work/foundationc-selfhost-llvm"
    end=$(now)
    llvm_build=$(elapsed "$start" "$end")
    start=$(now)
    build_c_lto "$selfhost" "$work/foundationc-selfhost-c"
    end=$(now)
    c_build=$(elapsed "$start" "$end")
    report "self-hosted compiler build (s)" "$llvm_build" "$c_build"
    report "self-hosted compiler size (bytes)" \
        "$(stripped_size "$work/foundationc-selfhost-llvm")" \
        "$(stripped_size "$work/foundationc-selfhost-c")"
    for side in llvm c; do
        start=$(now)
        "$work/foundationc-selfhost-$side" emit-c "$root/examples/language-tour" \
            -o "$work/language-tour-$side.c"
        end=$(now)
        printf -v "check_$side" '%s' "$(elapsed "$start" "$end")"
    done
    report "self-hosted emit-c language-tour (s)" "$check_llvm" "$check_c"
fi

if [ "$losses" -ne 0 ]; then
    echo "LLVM loses $losses measurement(s)" >&2
    exit 1
fi
echo "LLVM matches or beats C with LTO on every measurement"

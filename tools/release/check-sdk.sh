#!/bin/sh
# Runs an installed SDK away from the machine that built it.
set -eu

root=$1
version=$2
suffix=${3:-}
if [ "$suffix" = .exe ]; then
    root=$(cygpath -u "$root")
    TMPDIR=$(cygpath -u "$TMPDIR")
    export TMPDIR
fi
work=$(mktemp -d)
stage="compiler versions"
cleanup() {
    status=$?
    if [ "$status" -ne 0 ]; then
        printf 'SDK check failed during %s\n' "$stage" >&2
        for output in server.out mcp-project.jsonl cli.out mcp.out; do
            if [ -f "$work/$output" ]; then
                printf '\n%s\n' "$output" >&2
                cat "$work/$output" >&2
            fi
        done
    fi
    rm -rf "$work"
    exit "$status"
}
trap cleanup EXIT

for tool in foundationc foundationc-selfhost; do
    actual=$("$root/bin/$tool$suffix" version)
    test "$(printf '%s' "$actual" | tr -d '\r')" = "foundationc $version"
done

cmp -s "$root/bin/foundationc$suffix" "$root/bin/foundationc-selfhost$suffix"

stage="language server"
initialize='{"jsonrpc":"2.0","id":1,"method":"initialize","params":{"processId":null,"rootUri":null,"capabilities":{}}}'
shutdown='{"jsonrpc":"2.0","id":2,"method":"shutdown"}'
exit_notification='{"jsonrpc":"2.0","method":"exit"}'
for message in "$initialize" "$shutdown" "$exit_notification"; do
    printf 'Content-Length: %d\r\n\r\n%s' "${#message}" "$message"
done | "$root/bin/foundation-ls$suffix" > "$work/server.out"
grep -q "\"serverInfo\":{\"name\":\"foundation-ls\",\"version\":\"$version\"}" "$work/server.out"

stage="C and LLVM builds"
cd "$work"
cat > hello.fn <<'EOF'
@threadlocal
var Greeting String = "hello from foundation"

fn main() i32 {
    Greeting.With(fn(message String) void {
        print(message)
    })
    0
}
EOF
for backend in llvm c; do
    "$root/bin/foundationc$suffix" build hello.fn -o "hello-$backend$suffix" --backend "$backend"
    actual=$("./hello-$backend$suffix")
    test "$(printf '%s' "$actual" | tr -d '\r')" = "hello from foundation"
done

stage="Linux shell"
if [ "$(uname -s)" = Linux ]; then
    export PATH="$root/bin:$PATH"
    export XDG_CONFIG_HOME="$work/config"
    mkdir "$XDG_CONFIG_HOME"
    printf '%s\n' 'const value = 6 * 7' 'value' 'exit(0)' | fnsh > fnsh.out
    grep -q '42$' fnsh.out

    printf '%s\n' '#!/usr/bin/env fnsh' 'print("hello from fnsh")' > script.fn
    chmod +x script.fn
    test "$(./script.fn)" = "hello from fnsh"
    test "$(./script.fn)" = "hello from fnsh"
    foundationc shell-build script.fn -o standalone
    test "$(./standalone)" = "hello from fnsh"
    test "$(fnsh-sh-compact -c 'printf hello | cat')" = hello
    printf '%s\n' '{"jsonrpc":"2.0","id":1,"method":"resources/list"}' |
        FOUNDATION_MCP_OFFLINE=1 fnsh --mcp > fnsh-mcp.jsonl
    grep -q 'foundation://fnsh/guide' fnsh-mcp.jsonl
fi

stage="packages of the registry"
mkdir -p downloaded/src
cat > downloaded/foundation.package <<'EOF'
format foundation.package/v1
name example.downloaded
version 0.1.0
language 1
source src
dependency science.math ^0.1.0 registry foundation
EOF
cat > downloaded/src/main.fn <<'EOF'
package main

import science.math

fn main() i32 {
    if math.Sqrt(9.0) == 3.0 { 0 } else { 1 }
}
EOF
"$root/bin/foundation$suffix" package update downloaded
grep -q 'science.math' downloaded/foundation.lock
"$root/bin/foundationc$suffix" build downloaded -o "downloaded-program$suffix"
"./downloaded-program$suffix"

stage="a package that the registry has"
printf 'import regex\n\nfn main() i32 { 0 }\n' > registry-hint.fn
if "$root/bin/foundationc$suffix" check registry-hint.fn > registry-hint.txt 2>&1; then
    exit 1
fi
grep -q 'dependency regex [0-9.]* registry foundation' registry-hint.txt

stage="MCP tools and scaffolding"
mcp="$root/bin/foundation-mcp$suffix"
"$mcp" config > mcp-config.json
grep -q 'foundation-mcp' mcp-config.json
grep -q '"stdio"' mcp-config.json

FOUNDATION_MCP_OFFLINE=1 "$mcp" stdio > mcp-project.jsonl <<'JSON'
{"jsonrpc":"2.0","id":1,"method":"initialize","params":{"protocolVersion":"2025-11-25","capabilities":{},"clientInfo":{"name":"sdk-check","version":"1"}}}
{"jsonrpc":"2.0","method":"notifications/initialized"}
{"jsonrpc":"2.0","id":2,"method":"tools/list"}
{"jsonrpc":"2.0","id":3,"method":"tools/call","params":{"name":"reference_search","arguments":{"query":"Foundation Code Standard"}}}
{"jsonrpc":"2.0","id":4,"method":"tools/call","params":{"name":"reference_read","arguments":{"path":"foundation-code-standard.md","heading":"Profiles"}}}
{"jsonrpc":"2.0","id":5,"method":"tools/call","params":{"name":"project_init","arguments":{"path":"order demo","name":"example.order","kind":"application"}}}
{"jsonrpc":"2.0","id":6,"method":"tools/call","params":{"name":"project_verify","arguments":{"path":"order demo"}}}
{"jsonrpc":"2.0","id":7,"method":"tools/call","params":{"name":"reference_read","arguments":{"path":"../README.md"}}}
{"jsonrpc":"2.0","id":8,"method":"tools/call","params":{"name":"project_init","arguments":{"path":"order demo","name":"example.other","kind":"library"}}}
{"jsonrpc":"2.0","id":9,"method":"tools/call","params":{"name":"sdk_check_update"}}
{"jsonrpc":"2.0","id":10,"method":"tools/call","params":{"name":"guide","arguments":{"topic":"std.map"}}}
{"jsonrpc":"2.0","id":11,"method":"tools/call","params":{"name":"reference_search","arguments":{"query":"regex"}}}
JSON
grep -q "\"name\":\"foundation-mcp\",\"version\":\"$version\"" mcp-project.jsonl
grep '"id":2,' mcp-project.jsonl | grep -q '"name":"project_verify"'
grep '"id":3,' mcp-project.jsonl | grep -q 'foundation-code-standard.md'
grep '"id":4,' mcp-project.jsonl | grep -q 'Profiles'
grep '"id":5,' mcp-project.jsonl | grep -q '"isError":false'
grep '"id":6,' mcp-project.jsonl | grep -q '"status":0'
grep '"id":7,' mcp-project.jsonl | grep -q '"isError":true'
grep '"id":8,' mcp-project.jsonl | grep -q '"isError":true'
grep '"id":1,' mcp-project.jsonl | grep -qv '"instructions"'
grep '"id":2,' mcp-project.jsonl | grep -q '"name":"sdk_check_update"'
grep '"id":9,' mcp-project.jsonl | grep -q 'Unable to check for Foundation SDK updates.'
grep '"id":10,' mcp-project.jsonl | grep -q 'fn Find<K, V>'
grep '"id":11,' mcp-project.jsonl | grep -q 'dependency regex [0-9.]* registry foundation'
grep -q '^name example.order$' 'order demo/foundation.package'
test -f 'order demo/foundation.lock'
test -f 'order demo/.github/workflows/foundation.yml'
stage="scaffolded project tests"
"$root/bin/foundationc$suffix" test 'order demo'

"$mcp" init library example.library library
"$mcp" verify library
"$root/bin/foundationc$suffix" test library

stage="MCP diagnostics"
cp 'order demo/src/main.fn' original.fn
for breakage in compiler fcs; do
    case "$breakage" in
        compiler) sed 's/from Draft to Submitted/from Draft to Missing/' original.fn > 'order demo/src/main.fn' ;;
        fcs) sed '/^\/\/\/ Tracks an order/d' original.fn > 'order demo/src/main.fn' ;;
    esac
    if "$mcp" verify 'order demo' > cli.out; then
        exit 1
    fi
    printf '%s\n' '{"jsonrpc":"2.0","id":1,"method":"tools/call","params":{"name":"project_verify","arguments":{"path":"order demo"}}}' |
        "$mcp" stdio > mcp.out
    grep -q '"isError":true' mcp.out
    case "$breakage" in
        compiler) code=$(grep -o 'FDN[0-9][0-9][0-9][0-9]' cli.out | head -n 1) ;;
        fcs) code=FCS2001 ;;
    esac
    test -n "$code"
    grep -q "$code" cli.out
    grep -q "$code" mcp.out
done
cp original.fn 'order demo/src/main.fn'
"$mcp" verify 'order demo'

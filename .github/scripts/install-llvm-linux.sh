#!/bin/sh
set -eu

# The runner's Microsoft feed is unrelated to LLVM and can reject apt updates.
for source in /etc/apt/sources.list.d/*.list /etc/apt/sources.list.d/*.sources; do
    if [ -f "$source" ] && grep -q 'packages\.microsoft\.com' "$source"; then
        sudo mv "$source" "$RUNNER_TEMP/"
    fi
done

retry() { sh "$(dirname "$0")/retry.sh" "$@"; }
retry wget -qO "$RUNNER_TEMP/llvm.sh" https://apt.llvm.org/llvm.sh
chmod +x "$RUNNER_TEMP/llvm.sh"
retry sudo "$RUNNER_TEMP/llvm.sh" 21
retry sudo apt-get install --no-install-recommends -y llvm-21-dev "$@"

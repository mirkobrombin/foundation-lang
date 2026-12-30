#!/bin/sh
# Runs a command that needs the network, up to three times.
set -eu

for pause in 5 20; do
    if "$@"; then
        exit 0
    fi
    echo "failed, next try in $pause seconds: $1" >&2
    sleep "$pause"
done
exec "$@"

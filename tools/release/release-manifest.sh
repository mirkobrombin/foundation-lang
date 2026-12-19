#!/bin/sh
# Produce a deterministic SHA-256 manifest for the twelve SDK assets of a release.
# Usage: tools/release/release-manifest.sh <tag> <asset-directory> <output-json>
set -eu
if [ "$#" -ne 3 ]; then
    echo "usage: $0 <tag> <asset-directory> <output-json>" >&2
    exit 2
fi
tag="$1"
directory="$2"
output="$3"
commit=$(git rev-parse "refs/tags/$tag^{commit}" 2>/dev/null || git rev-parse HEAD)
repo="${GITHUB_REPOSITORY:-mirkobrombin/foundation-lang}"
run="${GITHUB_RUN_ID:-local}"
{
    printf '{\n'
    printf '  "schema": "foundation.release-manifest/v1",\n'
    printf '  "tag": "%s",\n' "$tag"
    printf '  "commit": "%s",\n' "$commit"
    printf '  "repository": "%s",\n' "$repo"
    printf '  "workflow_run": "%s",\n' "$run"
    printf '  "assets": [\n'
    first=1
    for file in "$directory"/foundation-*; do
        if [ ! -f "$file" ]; then
            continue
        fi
        name=$(basename "$file")
        digest=$(sha256sum "$file" | cut -d ' ' -f 1)
        if [ "$first" -eq 0 ]; then
            printf ',\n'
        fi
        printf '    {"name": "%s", "sha256": "%s"}' "$name" "$digest"
        first=0
    done
    printf '\n  ]\n}\n'
} > "$output"

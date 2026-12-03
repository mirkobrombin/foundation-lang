#!/bin/sh
set -eu

profile="$RUNNER_TEMP/foundation-generator-sandbox.apparmor"
helper="$GITHUB_WORKSPACE/$1/libexec/foundation/generator-sandbox"

cat > "$profile" <<EOF
abi <abi/4.0>,
include <tunables/global>

profile foundation-generator-sandbox "$helper" flags=(unconfined) {
    userns,
}
EOF
sudo apparmor_parser -r "$profile"

#!/bin/sh
# Writes native/shaders.inc from the shaders of this directory.
# Needs glslangValidator and spirv-cross.
set -eu
cd "$(dirname "$0")"
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
out=../native/shaders.inc
echo "/* Made by shaders/build.sh from shape.vert and shape.frag. */" > "$out"
bytes() {
    printf 'static const unsigned char %s[] = {\n' "$1" >> "$out"
    od -An -v -tu1 -w16 "$2" | sed 's/^ */    /; s/  */, /g; s/^, /    /; s/$/,/' >> "$out"
    printf '};\n' >> "$out"
}
for stage in vert frag; do
    glslangValidator -V --quiet -o "$work/$stage.spv" "shape.$stage"
    spirv-cross "$work/$stage.spv" --msl --msl-version 20100 --output "$work/$stage.msl"
    bytes "shape_${stage}_spv" "$work/$stage.spv"
    bytes "shape_${stage}_msl" "$work/$stage.msl"
done

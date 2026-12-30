#!/bin/sh
# Writes native/shaders.inc and web/shaders.mjs from the shaders of this directory.
# Needs glslangValidator and spirv-cross. A function keeps its name in the text for Metal, so it cannot have
# the name of a type of metal_stdlib, such as quad.
set -eu
cd "$(dirname "$0")"
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
out=../native/shaders.inc
web=../web/shaders.mjs
echo "/* Made by shaders/build.sh from shape.vert and shape.frag. */" > "$out"
echo "// Made by shaders/build.sh from shape.vert and shape.frag." > "$web"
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
    spirv-cross "$work/$stage.spv" --hlsl --shader-model 51 --output "$work/$stage.hlsl"
    bytes "shape_${stage}_hlsl" "$work/$stage.hlsl"
    spirv-cross "$work/$stage.spv" --es --version 300 --output "$work/$stage.glsl"
    { printf 'export const %s = `' "$stage"; cat "$work/$stage.glsl"; printf '`;\n'; } >> "$web"
done

#version 450
layout(set = 2, binding = 0) uniform sampler2D letters;
layout(location = 0) in vec2 at;
layout(location = 1) flat in vec4 a;
layout(location = 2) flat in vec4 b;
layout(location = 3) flat in vec4 c;
layout(location = 4) flat in vec4 d;
layout(location = 5) flat in vec4 color;
layout(location = 6) flat in vec4 fold;
layout(location = 7) flat in vec4 sheen;
layout(location = 0) out vec4 result;

// How far a point is from the line between two others.
float side(vec2 from, vec2 to) {
    vec2 along = to - from;
    return (along.y * (at.x - from.x) - along.x * (at.y - from.y)) / max(length(along), 0.0001);
}

vec4 fourSides() {
    vec2 p1 = a.xy;
    vec2 p2 = a.zw;
    vec2 p3 = b.xy;
    vec2 p4 = b.zw;
    vec2 one = p3 - p1;
    vec2 two = p4 - p2;
    // The corners can go around either way.
    float turn = one.x * two.y - one.y * two.x < 0.0 ? -1.0 : 1.0;
    float far = max(max(side(p1, p2) * turn, side(p2, p3) * turn), max(side(p3, p4) * turn, side(p4, p1) * turn));
    return vec4(color.rgb, color.a * clamp(0.5 - far, 0.0, 1.0));
}

// Where a point is in the area of a letter, or below zero outside of it.
vec2 inside() {
    vec2 q = vec2(at.x + c.y * (at.y - c.z), at.y) - a.xy;
    // Half a pixel around a leaning letter stays soft, and the others are copied as they are.
    return q.x < 0.0 || q.y < 0.0 || q.x > a.z || q.y > a.w ? vec2(-1.0) : q;
}

float letter(vec2 from) {
    return textureLod(letters, from / 1024.0, 0.0).r;
}

vec4 glyph() {
    vec2 q = inside();
    return q.x < 0.0 ? vec4(0.0) : vec4(color.rgb, color.a * letter(b.xy + q));
}

// A letter with its own colors, which are in four areas side by side.
vec4 picture() {
    vec2 q = inside();
    if (q.x < 0.0) return vec4(0.0);
    vec2 way = vec2(c.w, 0.0);
    vec2 from = b.xy + q;
    return vec4(letter(from), letter(from + way), letter(from + way * 2.0), letter(from + way * 3.0)) * color.a;
}

vec4 box() {
    vec2 middle = a.xy + a.zw * 0.5;
    vec2 q = vec2(at.x + b.w * (at.y - middle.y), at.y);
    vec2 out4 = abs(q - middle) - a.zw * 0.5;
    float far = max(out4.x * inversesqrt(1.0 + b.w * b.w), out4.y);
    float radius = q.x > middle.x && q.y < middle.y ? b.y : b.x;
    if (radius > 0.0) {
        vec2 v = out4 + radius;
        far = max(far, min(max(v.x, v.y), 0.0) + length(max(v, vec2(0.0))) - radius);
    }
    vec2 corner = vec2(a.x + a.z - b.z, a.y);
    if (b.z > 0.0) far = max(far, (q.x - corner.x - (q.y - corner.y)) * 0.70710678);
    // A ring keeps only the part of the box that is near its sides.
    if (d.w > 0.0 && d.z >= 0.0) far = max(far, -far - d.w);
    vec3 shade = color.rgb;
    if (sheen.a > 0.0) shade = mix(shade, sheen.rgb, sheen.a * clamp(dot(q - middle, c.yz) - c.w + 0.5, 0.0, 1.0));
    if (d.z > 0.0) shade = mix(shade, vec3(1.0), 0.34 * clamp(1.0 - distance(at, d.xy) / d.z, 0.0, 1.0));
    // A wave from a point is a light below zero, and its strength is in the place of the ring.
    if (d.z < 0.0) shade = mix(shade, sheen.rgb, d.w * clamp(0.5 - d.z - distance(at, d.xy), 0.0, 1.0));
    if (b.z > 0.0 && fold.a > 0.0) {
        float under = clamp(q.x - corner.x + 0.5, 0.0, 1.0) * clamp(corner.y + b.z - q.y + 0.5, 0.0, 1.0);
        shade = mix(shade, fold.rgb, fold.a * under);
    }
    return vec4(shade, color.a * clamp(0.5 - far, 0.0, 1.0));
}

void main() {
    if (c.x > 2.5) {
        // These colors are multiplied by their alpha already.
        result = picture();
        return;
    }
    vec4 shown = c.x > 1.5 ? glyph() : c.x > 0.5 ? fourSides() : box();
    result = vec4(shown.rgb * shown.a, shown.a);
}

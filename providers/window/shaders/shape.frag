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

vec4 quad() {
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

vec4 glyph() {
    vec2 q = vec2(at.x + c.y * (at.y - c.z), at.y);
    // Half a pixel around a leaning letter stays soft, and the others are copied as they are.
    vec2 inside = q - a.xy;
    if (inside.x < 0.0 || inside.y < 0.0 || inside.x > a.z || inside.y > a.w) return vec4(0.0);
    return vec4(color.rgb, color.a * textureLod(letters, (b.xy + inside) / 1024.0, 0.0).r);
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
    if (d.w > 0.0) far = max(far, -far - d.w);
    vec3 shade = color.rgb;
    if (sheen.a > 0.0) shade = mix(shade, sheen.rgb, sheen.a * clamp(dot(q - middle, c.yz) - c.w + 0.5, 0.0, 1.0));
    if (d.z > 0.0) shade = mix(shade, vec3(1.0), 0.34 * clamp(1.0 - distance(at, d.xy) / d.z, 0.0, 1.0));
    if (b.z > 0.0 && fold.a > 0.0) {
        float under = clamp(q.x - corner.x + 0.5, 0.0, 1.0) * clamp(corner.y + b.z - q.y + 0.5, 0.0, 1.0);
        shade = mix(shade, fold.rgb, fold.a * under);
    }
    return vec4(shade, color.a * clamp(0.5 - far, 0.0, 1.0));
}

void main() {
    vec4 shown = c.x > 1.5 ? glyph() : c.x > 0.5 ? quad() : box();
    result = vec4(shown.rgb * shown.a, shown.a);
}

#version 450
// Draws every shape of a window as two triangles around it. The fragments find its real sides.
layout(location = 0) in vec4 inA;
layout(location = 1) in vec4 inB;
layout(location = 2) in vec4 inC;
layout(location = 3) in vec4 inD;
layout(location = 4) in vec4 inColor;
layout(location = 5) in vec4 inFold;
layout(location = 6) in vec4 inSheen;
layout(set = 1, binding = 0, std140) uniform Target { vec4 size; } target;
layout(location = 0) out vec2 at;
layout(location = 1) flat out vec4 a;
layout(location = 2) flat out vec4 b;
layout(location = 3) flat out vec4 c;
layout(location = 4) flat out vec4 d;
layout(location = 5) flat out vec4 color;
layout(location = 6) flat out vec4 fold;
layout(location = 7) flat out vec4 sheen;

void main() {
    int corner = gl_VertexIndex;
    vec2 part = vec2(corner == 1 || corner == 2 || corner == 4 ? 1.0 : 0.0, corner == 2 || corner >= 4 ? 1.0 : 0.0);
    vec2 low = inA.xy;
    vec2 high = inA.xy + inA.zw;
    float lean = abs(inB.w) * inA.w * 0.5;
    if (inC.x > 1.5) {
        lean = abs(inC.y) * inA.w;
    } else if (inC.x > 0.5) {
        low = min(min(inA.xy, inA.zw), min(inB.xy, inB.zw));
        high = max(max(inA.xy, inA.zw), max(inB.xy, inB.zw));
        lean = 0.0;
    }
    vec2 more = vec2(lean + 1.0, 1.0);
    at = mix(low - more, high + more, part);
    a = inA;
    b = inB;
    c = inC;
    d = inD;
    color = inColor;
    fold = inFold;
    sheen = inSheen;
    gl_Position = vec4(at.x / target.size.x * 2.0 - 1.0, 1.0 - at.y / target.size.y * 2.0, 0.0, 1.0);
}

// Made by shaders/build.sh from shape.vert and shape.frag.
export const vert = `#version 300 es

layout(std140) uniform Target
{
    vec4 size;
} target;

layout(location = 0) in vec4 inA;
layout(location = 1) in vec4 inB;
layout(location = 2) in vec4 inC;
out vec2 at;
flat out vec4 a;
flat out vec4 b;
flat out vec4 c;
flat out vec4 d;
layout(location = 3) in vec4 inD;
flat out vec4 color;
layout(location = 4) in vec4 inColor;
flat out vec4 fold;
layout(location = 5) in vec4 inFold;
flat out vec4 sheen;
layout(location = 6) in vec4 inSheen;

void main()
{
    int corner = gl_VertexID;
    vec2 part = vec2(float(((corner == 1) || (corner == 2)) || (corner == 4)), float((corner == 2) || (corner >= 4)));
    vec2 low = inA.xy;
    vec2 high = inA.xy + inA.zw;
    float lean = (abs(inB.w) * inA.w) * 0.5;
    if (inC.x > 1.5)
    {
        lean = abs(inC.y) * inA.w;
    }
    else
    {
        if (inC.x > 0.5)
        {
            low = min(min(inA.xy, inA.zw), min(inB.xy, inB.zw));
            high = max(max(inA.xy, inA.zw), max(inB.xy, inB.zw));
            lean = 0.0;
        }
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
    gl_Position = vec4(((at.x / target.size.x) * 2.0) - 1.0, 1.0 - ((at.y / target.size.y) * 2.0), 0.0, 1.0);
}

`;
export const frag = `#version 300 es
precision mediump float;
precision highp int;

uniform highp sampler2D letters;

in highp vec2 at;
flat in highp vec4 a;
flat in highp vec4 b;
flat in highp vec4 color;
flat in highp vec4 c;
flat in highp vec4 d;
flat in highp vec4 sheen;
flat in highp vec4 fold;
layout(location = 0) out highp vec4 result;

highp vec4 glyph()
{
    highp vec2 q = vec2(at.x + (c.y * (at.y - c.z)), at.y);
    highp vec2 inside = q - a.xy;
    bool _172 = inside.x < 0.0;
    bool _179;
    if (!_172)
    {
        _179 = inside.y < 0.0;
    }
    else
    {
        _179 = _172;
    }
    bool _188;
    if (!_179)
    {
        _188 = inside.x > a.z;
    }
    else
    {
        _188 = _179;
    }
    bool _197;
    if (!_188)
    {
        _197 = inside.y > a.w;
    }
    else
    {
        _197 = _188;
    }
    if (_197)
    {
        return vec4(0.0);
    }
    return vec4(color.xyz, color.w * textureLod(letters, (b.xy + inside) / vec2(1024.0), 0.0).x);
}

highp float side(highp vec2 from, highp vec2 to)
{
    highp vec2 along = to - from;
    return ((along.y * (at.x - from.x)) - (along.x * (at.y - from.y))) / max(length(along), 9.9999997473787516355514526367188e-05);
}

highp vec4 quad()
{
    highp vec2 p1 = a.xy;
    highp vec2 p2 = a.zw;
    highp vec2 p3 = b.xy;
    highp vec2 p4 = b.zw;
    highp vec2 one = p3 - p1;
    highp vec2 two = p4 - p2;
    highp float turn = (((one.x * two.y) - (one.y * two.x)) < 0.0) ? (-1.0) : 1.0;
    highp vec2 param = p1;
    highp vec2 param_1 = p2;
    highp vec2 param_2 = p2;
    highp vec2 param_3 = p3;
    highp vec2 param_4 = p3;
    highp vec2 param_5 = p4;
    highp vec2 param_6 = p4;
    highp vec2 param_7 = p1;
    highp float far = max(max(side(param, param_1) * turn, side(param_2, param_3) * turn), max(side(param_4, param_5) * turn, side(param_6, param_7) * turn));
    return vec4(color.xyz, color.w * clamp(0.5 - far, 0.0, 1.0));
}

highp vec4 box()
{
    highp vec2 middle = a.xy + (a.zw * 0.5);
    highp vec2 q = vec2(at.x + (b.w * (at.y - middle.y)), at.y);
    highp vec2 out4 = abs(q - middle) - (a.zw * 0.5);
    highp float far = max(out4.x * inversesqrt(1.0 + (b.w * b.w)), out4.y);
    bool _277 = q.x > middle.x;
    bool _285;
    if (_277)
    {
        _285 = q.y < middle.y;
    }
    else
    {
        _285 = _277;
    }
    highp float _286;
    if (_285)
    {
        _286 = b.y;
    }
    else
    {
        _286 = b.x;
    }
    highp float radius = _286;
    if (radius > 0.0)
    {
        highp vec2 v = out4 + vec2(radius);
        far = max(far, (min(max(v.x, v.y), 0.0) + length(max(v, vec2(0.0)))) - radius);
    }
    highp vec2 corner = vec2((a.x + a.z) - b.z, a.y);
    if (b.z > 0.0)
    {
        far = max(far, ((q.x - corner.x) - (q.y - corner.y)) * 0.707106769084930419921875);
    }
    if (d.w > 0.0)
    {
        far = max(far, (-far) - d.w);
    }
    highp vec3 shade = color.xyz;
    if (sheen.w > 0.0)
    {
        shade = mix(shade, sheen.xyz, vec3(sheen.w * clamp((dot(q - middle, c.yz) - c.w) + 0.5, 0.0, 1.0)));
    }
    if (d.z > 0.0)
    {
        shade = mix(shade, vec3(1.0), vec3(0.3400000035762786865234375 * clamp(1.0 - (distance(at, d.xy) / d.z), 0.0, 1.0)));
    }
    bool _415 = b.z > 0.0;
    bool _422;
    if (_415)
    {
        _422 = fold.w > 0.0;
    }
    else
    {
        _422 = _415;
    }
    if (_422)
    {
        highp float under = clamp((q.x - corner.x) + 0.5, 0.0, 1.0) * clamp(((corner.y + b.z) - q.y) + 0.5, 0.0, 1.0);
        shade = mix(shade, fold.xyz, vec3(fold.w * under));
    }
    return vec4(shade, color.w * clamp(0.5 - far, 0.0, 1.0));
}

void main()
{
    highp vec4 _472;
    if (c.x > 1.5)
    {
        _472 = glyph();
    }
    else
    {
        highp vec4 _480;
        if (c.x > 0.5)
        {
            _480 = quad();
        }
        else
        {
            _480 = box();
        }
        _472 = _480;
    }
    highp vec4 shown = _472;
    result = vec4(shown.xyz * shown.w, shown.w);
}

`;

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

highp vec2 inside()
{
    highp vec2 q = vec2(at.x + (c.y * (at.y - c.z)), at.y) - a.xy;
    bool _179 = q.x < 0.0;
    bool _186;
    if (!_179)
    {
        _186 = q.y < 0.0;
    }
    else
    {
        _186 = _179;
    }
    bool _195;
    if (!_186)
    {
        _195 = q.x > a.z;
    }
    else
    {
        _195 = _186;
    }
    bool _204;
    if (!_195)
    {
        _204 = q.y > a.w;
    }
    else
    {
        _204 = _195;
    }
    bvec2 _208 = bvec2(_204);
    return vec2(_208.x ? vec2(-1.0).x : q.x, _208.y ? vec2(-1.0).y : q.y);
}

highp float letter(highp vec2 from)
{
    return textureLod(letters, from / vec2(1024.0), 0.0).x;
}

highp vec4 picture()
{
    highp vec2 q = inside();
    if (q.x < 0.0)
    {
        return vec4(0.0);
    }
    highp vec2 way = vec2(c.w, 0.0);
    highp vec2 from = b.xy + q;
    highp vec2 param = from;
    highp vec2 param_1 = from + way;
    highp vec2 param_2 = from + (way * 2.0);
    highp vec2 param_3 = from + (way * 3.0);
    return vec4(letter(param), letter(param_1), letter(param_2), letter(param_3)) * color.w;
}

highp vec4 glyph()
{
    highp vec2 q = inside();
    highp vec4 _231;
    if (q.x < 0.0)
    {
        _231 = vec4(0.0);
    }
    else
    {
        highp vec2 param = b.xy + q;
        _231 = vec4(color.xyz, color.w * letter(param));
    }
    return _231;
}

highp float side(highp vec2 from, highp vec2 to)
{
    highp vec2 along = to - from;
    return ((along.y * (at.x - from.x)) - (along.x * (at.y - from.y))) / max(length(along), 9.9999997473787516355514526367188e-05);
}

highp vec4 fourSides()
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
    bool _349 = q.x > middle.x;
    bool _357;
    if (_349)
    {
        _357 = q.y < middle.y;
    }
    else
    {
        _357 = _349;
    }
    highp float _358;
    if (_357)
    {
        _358 = b.y;
    }
    else
    {
        _358 = b.x;
    }
    highp float radius = _358;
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
    bool _426 = d.w > 0.0;
    bool _432;
    if (_426)
    {
        _432 = d.z >= 0.0;
    }
    else
    {
        _432 = _426;
    }
    if (_432)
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
    if (d.z < 0.0)
    {
        shade = mix(shade, sheen.xyz, vec3(d.w * clamp((0.5 - d.z) - distance(at, d.xy), 0.0, 1.0)));
    }
    bool _515 = b.z > 0.0;
    bool _522;
    if (_515)
    {
        _522 = fold.w > 0.0;
    }
    else
    {
        _522 = _515;
    }
    if (_522)
    {
        highp float under = clamp((q.x - corner.x) + 0.5, 0.0, 1.0) * clamp(((corner.y + b.z) - q.y) + 0.5, 0.0, 1.0);
        shade = mix(shade, fold.xyz, vec3(fold.w * under));
    }
    return vec4(shade, color.w * clamp(0.5 - far, 0.0, 1.0));
}

void main()
{
    if (c.x > 2.5)
    {
        result = picture();
        return;
    }
    highp vec4 _581;
    if (c.x > 1.5)
    {
        _581 = glyph();
    }
    else
    {
        highp vec4 _589;
        if (c.x > 0.5)
        {
            _589 = fourSides();
        }
        else
        {
            _589 = box();
        }
        _581 = _589;
    }
    highp vec4 shown = _581;
    result = vec4(shown.xyz * shown.w, shown.w);
}

`;

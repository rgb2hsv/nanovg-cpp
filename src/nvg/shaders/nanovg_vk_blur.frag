#version 450
// One step of an image blur, as planned by nanovg_blur.h. Must match the GL blur shader in nanovg_gl.hpp.
layout(location = 0) in vec2 uv;
layout(location = 0) out vec4 outColor;
layout(set = 0, binding = 0) uniform sampler2D tex;

// Must match BlurPush in nanovg_vk.hpp (112 bytes, within the 128 guaranteed for push constants).
layout(push_constant) uniform Blur {
    vec2 texel;       // 1 / size of the texture read
    uint flags;       // bits 0-3 mode (0 copy, 1 linear horizontal, 2 linear vertical, 3 Kawase), 4-8 tap count,
                      // 9 premultiply what is read, 10 un-premultiply what is written
    float param;      // linear: center weight; Kawase: offset in texels
    vec4 weights[4];  // linear: weight of each of +offset and -offset, 16 taps
    uvec4 offsets[2]; // linear: 16 tap offsets in texels, packed as half floats in pairs
} pc;

vec4 fetch(vec2 p)
{
    vec4 c = texture(tex, p);
    if ((pc.flags & 512u) != 0u) c.rgb *= c.a;
    return c;
}

void main()
{
    const uint mode = pc.flags & 15u;
    vec4 c;
    if (mode == 0u) {
        c = fetch(uv);
    } else if (mode == 3u) {
        vec2 o = pc.param * pc.texel;
        c = 0.25 * (fetch(uv + vec2(o.x, o.y)) + fetch(uv + vec2(-o.x, o.y)) + fetch(uv + vec2(o.x, -o.y)) + fetch(uv + vec2(-o.x, -o.y)));
    } else {
        const vec2 d = mode == 1u ? vec2(pc.texel.x, 0.0) : vec2(0.0, pc.texel.y);
        const int ntaps = int((pc.flags >> 4) & 31u);
        c = pc.param * fetch(uv);
        for (int i = 0; i < ntaps; i++) {
            const vec2 pair = unpackHalf2x16(pc.offsets[i / 8][(i / 2) % 4]);
            const float o = (i % 2) == 0 ? pair.x : pair.y;
            c += pc.weights[i / 4][i % 4] * (fetch(uv + d * o) + fetch(uv - d * o));
        }
    }
    if ((pc.flags & 1024u) != 0u) c.rgb = c.a > 0.0 ? c.rgb / c.a : vec3(0.0);
    outColor = c;
}

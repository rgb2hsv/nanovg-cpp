#version 450
// Adds level `level` of a variable blur, weighted by the amount at this pixel (see nanovg_blur.h). Must match
// nvg__blurVarPosition / nvg__blurVarWeight and the GL combine shader in nanovg_gl.hpp.
layout(location = 0) in vec2 uv;
layout(location = 0) out vec4 outColor;
layout(set = 0, binding = 0) uniform sampler2D tex;

// Must match CombinePush in nanovg_vk.hpp (76 bytes, within BlurPush's range).
layout(push_constant) uniform Combine {
    vec4 xrow;     // gradient space x = dot(xrow.xyz, (p, 1)), p in src pixels from the top as drawn
    vec4 yrow;
    vec4 shape;    // extent.xy, radius, feather of the gradient's rounded box
    vec2 alphas;   // amount inside, outside
    vec2 srcSize;
    float level;
    float levels;
    uint flipY;    // src is stored bottom-up
} pc;

float sdroundrect(vec2 pt, vec2 ext, float rad)
{
    vec2 ext2 = ext - vec2(rad, rad);
    vec2 d = abs(pt) - ext2;
    return min(max(d.x, d.y), 0.0) + length(max(d, 0.0)) - rad;
}

void main()
{
    vec2 p = vec2(uv.x, pc.flipY != 0u ? 1.0 - uv.y : uv.y) * pc.srcSize;
    vec2 pt = vec2(dot(pc.xrow.xyz, vec3(p, 1.0)), dot(pc.yrow.xyz, vec3(p, 1.0)));
    float d = clamp((sdroundrect(pt, pc.shape.xy, pc.shape.z) + pc.shape.w * 0.5) / max(pc.shape.w, 1e-4), 0.0, 1.0);
    float t = clamp(mix(pc.alphas.x, pc.alphas.y, d), 0.0, 1.0) * exp2(pc.levels - 1.0);
    float f = t < 1.0 ? t : min(1.0 + log2(t), pc.levels);
    outColor = texture(tex, uv) * max(0.0, 1.0 - abs(f - pc.level));
}

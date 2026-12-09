#version 450
// Full-screen triangle for the image blur passes (see nanovg_blur.h). uv (0,0) is the first texel row, so
// texels keep their orientation from the source to the target.
layout(location = 0) out vec2 uv;

void main()
{
    vec2 p = vec2((gl_VertexIndex << 1) & 2, gl_VertexIndex & 2);
    uv = p;
    gl_Position = vec4(p * 2.0 - 1.0, 0.0, 1.0);
}

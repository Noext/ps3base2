#version 450
layout(location = 1) in vec4 in_col0;
layout(location = 2) in vec4 in_col1;
layout(location = 3) in vec4 in_fog;
layout(location = 4) in vec4 in_tex0;
layout(location = 5) in vec4 in_tex1;
layout(location = 6) in vec4 in_tex2;
layout(location = 7) in vec4 in_tex3;
layout(location = 8) in vec4 in_tex4;
layout(location = 9) in vec4 in_tex5;
layout(location = 10) in vec4 in_tex6;
layout(location = 11) in vec4 in_tex7;
layout(location = 12) in vec4 in_tex8;
layout(location = 13) in vec4 in_tex9;
layout(location = 14) in vec4 in_bfc0;
layout(location = 15) in vec4 in_bfc1;
layout(location = 0) flat in uint v_draw_id;
struct DrawRecord { uint uoff[4]; uint tex[8]; uint smp[8]; };
layout(std430, set = 0, binding = 0) readonly buffer Recs { DrawRecord rec[]; };
layout(std430, set = 0, binding = 1) readonly buffer Consts { vec4 cc[]; };
layout(set = 0, binding = 32) uniform texture2D tex0[8];
layout(set = 0, binding = 96) uniform sampler tex0_samp[8];
layout(location = 0) out vec4 out_color0;
void main() {
    DrawRecord dr = rec[v_draw_id];
    vec4 fc1 = cc[dr.uoff[2] / 16u + 1u];
    vec4 window = cc[dr.uoff[3] / 16u + 0u];
    vec4 fog = cc[dr.uoff[3] / 16u + 1u];
    vec4 texscale2 = cc[dr.uoff[3] / 16u + 5u];
    uvec4 fflags = uvec4(cc[dr.uoff[3] / 16u + 2u]);
    vec4 a = texture(sampler2D(tex0[dr.tex[0]], tex0_samp[dr.smp[0]]), in_tex0.xy);
    vec4 b = fc1 * a + window + fog + vec4(fflags.y);
    out_color0 = b * in_col0 + (texscale2 * in_bfc0) * in_tex7;
}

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
layout(std140, set = 0, binding = 2) uniform FragmentConstants { vec4 fc[8]; };
layout(std140, set = 0, binding = 3) uniform FragmentState { vec4 window; vec4 fog; uvec4 fflags; vec4 texscale[4]; };
layout(set = 0, binding = 32) uniform texture2D tex0;
layout(set = 0, binding = 96) uniform sampler tex0_samp;
layout(location = 0) out vec4 out_color0;
void main() {
    vec4 a = texture(sampler2D(tex0, tex0_samp), in_tex0.xy);
    vec4 b = fc[1] * a + window + fog + vec4(fflags.y);
    out_color0 = b * in_col0 + (texscale[2] * in_bfc0) * in_tex7;
}

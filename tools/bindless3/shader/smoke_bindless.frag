#version 450
layout(location = 0) flat in uint v_id;
layout(std430, set = 0, binding = 0) readonly buffer R { uvec4 rec[]; };
layout(std430, set = 0, binding = 1) readonly buffer C { vec4 cc[]; };
layout(set = 0, binding = 32) uniform texture2D tex0[512];
layout(set = 0, binding = 96) uniform sampler tex0_samp[512];
layout(location = 0) out vec4 o;
void main() {
    uint s = rec[v_id * 16u + 6u][0];
    o = texture(sampler2D(tex0[s], tex0_samp[s]), vec2(0.5)) + cc[rec[v_id * 16u].z >> 4u];
}

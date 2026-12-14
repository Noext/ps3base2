#version 450
/* The boot smoke pair: the exact constructs the bindless decompilers emit.
 * Compiled by glslang and validated by spirv-val off console; created as a real
 * pipeline (naga -> HLSL on D3D12) at boot by bindless_smoke() before the
 * bindless layout replaces the per-draw one. */
layout(std430, set = 0, binding = 0) readonly buffer R { uvec4 rec[]; };
layout(std430, set = 0, binding = 1) readonly buffer C { vec4 cc[]; };
layout(set = 0, binding = 32) uniform texture2D tex0[512];
layout(set = 0, binding = 96) uniform sampler tex0_samp[512];
layout(location = 0) flat out uint v_id;
void main() {
    uint id = uint(gl_InstanceIndex);
    v_id = id;
    uint s = rec[id * 16u + 6u][0];
    vec4 c = cc[rec[id * 16u].z >> 4u];
    vec2 p = c.xy * 0.0 + texture(sampler2D(tex0[s], tex0_samp[s]), vec2(0.5)).xy * 0.0;
    gl_Position = vec4(p, 0.0, 1.0);
}

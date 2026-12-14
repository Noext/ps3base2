#pragma once

#include <cstdint>
#include <string>

namespace gpu {

struct VertexProgramInfo {
    std::string glsl;
    uint32_t input_mask = 0;
    uint32_t texture_mask = 0;
    bool valid = false;
};

VertexProgramInfo decompile_vertex_program(const uint32_t* ucode, uint32_t start_slot);
/* The same program written for the WebGPU backend: samplers are emitted as
 * separate texture + sampler bindings. A combined sampler compiles to an
 * OpTypeSampledImage variable and naga -- wgpu-native SPIR-V translator --
 * rejects it with "invalid id". The Vulkan entry point is unchanged.
 */
VertexProgramInfo decompile_vertex_program_wgpu(const uint32_t* ucode, uint32_t start_slot);

/* BINDLESS3 form: one bind group per pass (record SSBO + constants arena +
 * texture binding arrays), draw id = gl_InstanceIndex, flat varying at
 * location 0. The binding form changes; the arithmetic does not. */
VertexProgramInfo decompile_vertex_program_bindless(const uint32_t* ucode, uint32_t start_slot);

/* TARGET WGSL: off by default. When on, the emitted GLSL avoids the two
 * constructs WGSL has no equivalent for -- the gl_PerVertex block with
 * gl_PointSize, and combined sampler types -- so glslang output converts.
 * The native path never sets it, so its GLSL is unchanged. */
void set_wgsl_target(bool on);
bool wgsl_target();

}

#pragma once

#include "vk_context.h"

#include <array>
#include <cstdint>
#include <vector>

namespace gpu {

struct TextureRegs {
    uint32_t offset = 0;
    uint32_t format = 0;
    uint32_t address = 0;
    uint32_t control0 = 0;
    uint32_t control1 = 0;
    uint32_t filter = 0;
    uint32_t rect = 0;
    uint32_t control3 = 0;
    uint32_t border = 0;
};

struct TextureRegion {
    uint64_t offset = 0;
    uint32_t level = 0;
    uint32_t layer = 0;
    uint32_t width = 0;
    uint32_t height = 0;
    uint32_t depth = 1;
};

/* One level of the decoded mip chain, layer 0 only. The precomputed form of
 * the per-draw loop in rsx_renderer.cpp: the decoder kind of the texture
 * (its layout.regions) is a property of the texture, not of the draw, so it
 * is computed once here instead of on every draw that binds the texture.
 * Fields mirror wgpu::DrawInputs::Texture::MipRegion exactly. */
struct MipDesc {
    uint64_t offset = 0;
    uint32_t level = 0;
    uint32_t width = 0;
    uint32_t height = 0;
};

struct TextureLayout {
    VkFormat format = VK_FORMAT_UNDEFINED;
    VkComponentMapping mapping{};
    VkImageViewType view_type = VK_IMAGE_VIEW_TYPE_2D;
    uint32_t base = 0;
    uint32_t width = 0;
    uint32_t height = 0;
    uint32_t depth = 1;
    uint32_t levels = 1;
    uint32_t layers = 1;
    uint32_t source_size = 0;
    uint64_t decoded_size = 0;
    /* Bytes the DECODER writes per texel. It is the format's real width (1 for
     * R8, 2 for the packed 16-bit ones, 4 for the 32-bit ones, 8/16 for the
     * block formats), NOT always 4. The WebGPU mirror has to know it: it was
     * reading width*height*4 bytes out of a buffer that can be four times
     * smaller, which is a read past the end -- measured as a SIGSEGV in
     * wgpu::upload_texture with the fault address one past the vector. */
    uint32_t out_bytes = 4;
    bool is_depth = false;
    std::vector<TextureRegion> regions;
    /* The decoded mip chain the WebGPU mirror binds, precomputed by the
     * caller of describe_texture (bind_texture's decode path): layer 0
     * regions in order, first 16. Computed at decode time, stored on the
     * Texture, copied verbatim per draw. */
    std::array<MipDesc, 16> mip_descs{};
    uint32_t mip_desc_count = 0;
};

/* Build `out.mip_descs` from `out.regions`: layer 0 only, in order, first
 * 16 entries. The single place that defines the mirror's chain. */
void build_mip_descs(TextureLayout& out);

bool describe_texture(const TextureRegs& regs, TextureLayout& out);
/* Dump the per-format decode histogram (PS3BASE_TEX_LOG). */
void tex_stats_dump();

void decode_texture(const uint8_t* src, const TextureRegs& regs, const TextureLayout& layout, uint8_t* dst);
VkComponentMapping texture_mapping(uint32_t base_format, uint32_t control1);
VkComponentMapping remap_mapping(const VkComponentSwizzle base[4], bool remap, uint32_t control1);

}

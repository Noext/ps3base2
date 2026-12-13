#pragma once

#include <cstdint>

namespace gpu {

bool init();
void shutdown();
void set_display_buffer(uint32_t id, uint32_t offset, uint32_t pitch, uint32_t width, uint32_t height);
void flip(uint32_t id);

/* End a frame on a host that has no Vulkan.
 *
 * The Vulkan path ends a frame inside its present: that is where the per-frame
 * serial advances (which rotates the decoder's ring buffer to the other slot and
 * releases the previous frame's surfaces). A console never reaches it, so the
 * serial stayed at 0, ring_alloc never rotated, and every allocation after the
 * first frame failed -- measured on the console as "ring buffer exhausted in one
 * frame" 22 915 times in one run, with the draws skipped and the panel black. */
void end_frame_host();
bool enabled();
/* Monotonic count of presentations vkQueuePresentKHR accepted, including
 * VK_SUBOPTIMAL_KHR; a flip that produced no present is not counted. */
uint64_t presented_count();
/* presentq3 probe: last measured acquire/queuePresent waits (us) and the
 * swapchain image count read back by create_swapchain(). 0 while unarmed
 * or never measured. */
double presentq_acquire_us();
double presentq_present_us();
uint32_t presentq_images();
bool display_buffer(uint32_t id, uint32_t& offset, uint32_t& pitch, uint32_t& width, uint32_t& height);

}

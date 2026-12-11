#include "ring.h"
#include "runtime/log.h"
#include "gpu/presenter.h"
#include "vk_context.h"

#include <cstdlib>
#include <cstring>
#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <sys/mman.h>
#endif

namespace gpu {

namespace {

constexpr VkDeviceSize RING_SIZE = 256ull << 20;   /* per frame slot, Vulkan path */
/* The host fallback is sized for what the decoder stages per frame: vertices,
 * indices and uniforms. A packaged app has a 1 GB budget and the decoder was
 * already holding ~290 MB, so reserving the Vulkan size here is what made the
 * allocation fail and skip every draw (measured on a Series X). */
/* 64 MiB per frame, not 8. Measured on the console: "ring buffer exhausted
 * in one frame" 23 657 times -- a single 1280x720 texture decode is ~3.7 MB,
 * the game uploads several per frame, the ring filled up and every later
 * allocation (vertex data included) failed silently. */
constexpr VkDeviceSize HOST_SLOT = 64ull << 20;
constexpr VkDeviceSize RING_SLOTS = 2;

VkBuffer g_buffer = VK_NULL_HANDLE;
VkDeviceMemory g_memory = VK_NULL_HANDLE;
uint8_t* g_ptr = nullptr;
VkDeviceSize g_slot = RING_SIZE;   /* bytes per frame slot */
VkDeviceSize g_head = 0;
VkDeviceSize g_base = 0;
uint64_t g_serial = ~0ull;

/* Plain host memory. VirtualAlloc rather than the CRT allocator: _aligned_malloc
 * of the Vulkan-sized block failed on the console without saying why, and this
 * reports failure honestly and has no hidden arena. */
bool create_host() {
    g_slot = HOST_SLOT;
    /* The host fallback is the same on both hosts: one anonymous mapping, so the
     * slots stay page-aligned and a bad offset faults instead of corrupting. The
     * Windows build used VirtualAlloc unconditionally and the file stopped
     * compiling on Linux -- which is how a Windows-only edit silently broke the
     * port this tree is developed on. */
#if defined(_WIN32)
    g_ptr = static_cast<uint8_t*>(
        VirtualAlloc(nullptr, HOST_SLOT * RING_SLOTS, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
#else
    void* m = mmap(nullptr, HOST_SLOT * RING_SLOTS, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    g_ptr = (m == MAP_FAILED) ? nullptr : static_cast<uint8_t*>(m);
#endif
    if (!g_ptr) {
        LOG_WARN("gpu", "ring: host allocation failed (%llu MiB)",
                 static_cast<unsigned long long>((HOST_SLOT * RING_SLOTS) >> 20));
        return false;
    }
    std::memset(g_ptr, 0, HOST_SLOT * RING_SLOTS);
    g_buffer = VK_NULL_HANDLE;
    LOG_INFO("gpu", "ring buffer in host memory (%llu MiB per slot, no Vulkan)",
             static_cast<unsigned long long>(HOST_SLOT >> 20));
    return true;
}

bool create() {
    /* A Vulkan *device* is the honest test. With no loader every vk* entry point
     * is a no-op, and the presenter can look "enabled" while there is nothing to
     * create a buffer on -- which is exactly how the ring ended up unavailable. */
    if (vk().device == VK_NULL_HANDLE) return create_host();
    g_slot = RING_SIZE;
    const VkCtx& c = vk();
    VkBufferCreateInfo bi{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
    bi.size = RING_SIZE * RING_SLOTS;
    bi.usage = VK_BUFFER_USAGE_VERTEX_BUFFER_BIT | VK_BUFFER_USAGE_INDEX_BUFFER_BIT | VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT | VK_BUFFER_USAGE_STORAGE_BUFFER_BIT |
               VK_BUFFER_USAGE_TRANSFER_SRC_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT;
    if (vkCreateBuffer(c.device, &bi, nullptr, &g_buffer) != VK_SUCCESS) return false;
    VkMemoryRequirements req;
    vkGetBufferMemoryRequirements(c.device, g_buffer, &req);
    VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
    ai.allocationSize = req.size;
    ai.memoryTypeIndex = find_memory(req.memoryTypeBits, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
    if (vkAllocateMemory(c.device, &ai, nullptr, &g_memory) != VK_SUCCESS) return false;
    vkBindBufferMemory(c.device, g_buffer, g_memory, 0);
    vkMapMemory(c.device, g_memory, 0, RING_SIZE * RING_SLOTS, 0, reinterpret_cast<void**>(&g_ptr));
    return g_ptr != nullptr;
}

}  // namespace

bool ring_alloc(VkDeviceSize size, VkDeviceSize align, RingAlloc& out) {
    if (!g_ptr && !create()) return false;
    uint64_t serial = frame_serial();
    if (serial != g_serial) {
        g_serial = serial;
        g_base = (serial % RING_SLOTS) * g_slot;
        g_head = 0;
    }
    VkDeviceSize start = (g_head + align - 1) & ~(align - 1);
    if (start + size > g_slot) {
        /* A guest frame that outgrows its slot must stream, not drop draws:
         * submit what is recorded, recycle this slot, and retry once on the
         * fresh slot. Only a request bigger than a whole slot still fails.
         * The bound is g_slot, not RING_SIZE: the host fallback slot is 64 MiB,
         * and a RING_SIZE test here would read 256 MiB past it. */
        if (!ring_recycle_now()) {
            LOG_WARN("gpu", "ring recycle failed (%llu bytes requested)", static_cast<unsigned long long>(size));
            return false;
        }
        serial = frame_serial();
        if (serial != g_serial) {
            g_serial = serial;
            g_base = (serial % RING_SLOTS) * g_slot;
            g_head = 0;
        }
        start = (g_head + align - 1) & ~(align - 1);
        if (start + size > g_slot) {
            LOG_WARN("gpu", "ring request bigger than one slot (%llu bytes)", static_cast<unsigned long long>(size));
            return false;
        }
    }
    g_head = start + size;
    out.buffer = g_buffer;
    out.offset = g_base + start;
    out.ptr = g_ptr + g_base + start;
    return true;
}

}  // namespace gpu

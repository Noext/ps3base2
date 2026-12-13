#include "runtime/placement.h"
#include "runtime/window_title.h"
#include "runtime/host.h"
#include "gpu/presenter.h"
#include "gpu/rsx.h"
#include "gpu/wgpu_backend.h"
#include "vk_context.h"
#include "dlssg.h"
#include "dlssnr.h"
#include "osd.h"
#include "runtime/bench_events.h"
#include "runtime/log.h"
#include "runtime/regions.h"
#include "runtime/memory.h"
#include "runtime/hooks.h"
#include "runtime/frametimeline.h"

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <condition_variable>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <thread>
#include <vector>
#include <filesystem>

#ifndef _WIN32
#include <SDL3/SDL.h>
#include <SDL3/SDL_vulkan.h>
#endif

/* Generated in vk_nop.cpp: assigns a no-op to every vk* entry point volk
 * declares, so recording commands without a device cannot call a null. */
void install_vk_nops();

namespace gpu {

namespace {

/* Same base as the region table, so compacting the map moves the presenter too. */
const uint32_t LOCAL_BASE = vm::region_bases().video;

struct DisplayBuffer {
    uint32_t offset = 0;
    uint32_t pitch = 0;
    uint32_t width = 0;
    uint32_t height = 0;
};

constexpr uint32_t kFrames = 2;

struct Slot {
    std::vector<VkCommandBuffer> inflight_cmds;
    VkFence fence = VK_NULL_HANDLE;
    VkQueryPool gpu_time = VK_NULL_HANDLE;
    bool gpu_time_valid = false;
    uint32_t ts_used = 0;
    VkSemaphore acquired = VK_NULL_HANDLE;
    VkSemaphore rendered = VK_NULL_HANDLE;
};

struct State {
#ifdef _WIN32
    HWND hwnd = nullptr;
#else
    SDL_Window* window = nullptr;
    bool window_failed = false;
#endif
    VkInstance instance = VK_NULL_HANDLE;
    VkSurfaceKHR surface = VK_NULL_HANDLE;
    VkPhysicalDevice phys = VK_NULL_HANDLE;
    VkDevice device = VK_NULL_HANDLE;
    uint32_t queue_family = 0;
    VkQueue queue = VK_NULL_HANDLE;
    VkSwapchainKHR swapchain = VK_NULL_HANDLE;
    VkFormat swap_format = VK_FORMAT_B8G8R8A8_UNORM;
    VkExtent2D swap_extent{};
    std::vector<VkImage> swap_images;
    VkCommandPool pool = VK_NULL_HANDLE;
    VkCommandBuffer cmd = VK_NULL_HANDLE;
    VkCommandBuffer pre = VK_NULL_HANDLE;
    bool pre_recording = false;
    std::vector<VkCommandBuffer> spare_cmds;
    std::vector<VkCommandBuffer> inflight_cmds;
    VkFence fence = VK_NULL_HANDLE;
    VkQueryPool gpu_time = VK_NULL_HANDLE;
    float ts_period = 1.0f;
    bool gpu_time_valid = false;
    uint32_t ts_used = 0;
    VkSemaphore acquired = VK_NULL_HANDLE;
    VkSemaphore rendered = VK_NULL_HANDLE;
    VkBuffer staging = VK_NULL_HANDLE;
    VkDeviceMemory staging_mem = VK_NULL_HANDLE;
    void* staging_ptr = nullptr;
    VkDeviceSize staging_size = 0;
    VkImage frame = VK_NULL_HANDLE;
    VkDeviceMemory frame_mem = VK_NULL_HANDLE;
    uint32_t frame_w = 0;
    uint32_t frame_h = 0;
    /* 256, not 8: lv2/rsx.cpp hands set_display_buffer the id as `a3 & 0xFF`,
     * and flip() deliberately no longer returns early on a high id (that early
     * return froze the picture after eight flips). Eight entries made ids 8..255
     * write past the array; 256 covers the whole masked range for ~4 KiB. */
    DisplayBuffer buffers[256];
    std::mutex m;
    bool ready = false;
    bool resized = false;
    bool recording = false;
    VkCtx ctx;
    VkPhysicalDeviceFeatures features{};
    Slot slots[kFrames];
    uint32_t slot = 0;
    bool sync_all = false;
};

State g;
std::atomic<bool> g_enabled{false};
double g_last_fence_ms = 0.0;
double g_last_gpu_ms = 0.0;
/* presentq3: last measured waits published for frametimeline (us). Written
 * by acquire()/submit_and_present() on the presenter thread, read by the
 * FIFO thread at emit time; plain doubles (same pattern as g_last_*_ms). */
double g_presentq_acquire_us = 0.0;
double g_presentq_present_us = 0.0;
uint32_t g_presentq_images = 0;
constexpr uint32_t kTimestamps = 256;

void ts_mark(bool end) {
    if (!g.gpu_time || end != ((g.ts_used & 1) != 0)) return;
    if (!end && g.ts_used + 2 > kTimestamps) return;
    vkCmdWriteTimestamp(g.cmd, end ? VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT : VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, g.gpu_time, g.ts_used++);
}

uint64_t g_cmd_generation = 0;

float window_scale() {
    float s = dlssnr::mode() == 2 ? 2.0f : 1.0f;
    if (const char* e = std::getenv("GOWA_RES_SCALE")) s = std::max(s, std::clamp(static_cast<float>(std::atof(e)), 1.0f, 4.0f));
    return s;
}

bool want_fullscreen() {
    const char* e = std::getenv("GOWA_FULLSCREEN");
    return e && std::atoi(e) != 0;
}

void fit_window(int& w, int& h, int max_w, int max_h) {
    if (max_w <= 0 || max_h <= 0 || (w <= max_w && h <= max_h)) return;
    double k = std::min(double(max_w) / w, double(max_h) / h);
    w = static_cast<int>(w * k);
    h = static_cast<int>(h * k);
}

#ifdef _WIN32
WINDOWPLACEMENT g_placement{sizeof(WINDOWPLACEMENT)};

void toggle_fullscreen(HWND h) {
    LONG style = GetWindowLongW(h, GWL_STYLE);
    if (style & WS_OVERLAPPEDWINDOW) {
        MONITORINFO mi{sizeof mi};
        if (GetWindowPlacement(h, &g_placement) && GetMonitorInfoW(MonitorFromWindow(h, MONITOR_DEFAULTTOPRIMARY), &mi)) {
            SetWindowLongW(h, GWL_STYLE, (style & ~WS_OVERLAPPEDWINDOW) | WS_POPUP);
            SetWindowPos(h, HWND_TOP, mi.rcMonitor.left, mi.rcMonitor.top, mi.rcMonitor.right - mi.rcMonitor.left, mi.rcMonitor.bottom - mi.rcMonitor.top, SWP_NOOWNERZORDER | SWP_FRAMECHANGED);
        }
    } else {
        SetWindowLongW(h, GWL_STYLE, (style & ~WS_POPUP) | WS_OVERLAPPEDWINDOW);
        SetWindowPlacement(h, &g_placement);
        SetWindowPos(h, nullptr, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOOWNERZORDER | SWP_FRAMECHANGED);
    }
}

LRESULT CALLBACK wnd_proc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_CLOSE:
        LOG_INFO("gpu", "window closed, exiting");
        ExitProcess(0);
    case WM_SIZE:
        g.resized = true;
        return 0;
    case WM_SYSKEYDOWN:
        if (wp == VK_RETURN && (lp & (1 << 29))) {
            toggle_fullscreen(h);
            return 0;
        }
        return DefWindowProcW(h, msg, wp, lp);
    case WM_KEYDOWN:
        if (wp == VK_F11) {
            toggle_fullscreen(h);
            return 0;
        }
        return DefWindowProcW(h, msg, wp, lp);
    default:
        return DefWindowProcW(h, msg, wp, lp);
    }
}
#endif

uint32_t find_memory_impl(uint32_t bits, VkMemoryPropertyFlags flags) {
    VkPhysicalDeviceMemoryProperties props;
    vkGetPhysicalDeviceMemoryProperties(g.phys, &props);
    for (uint32_t i = 0; i < props.memoryTypeCount; i++) {
        if ((bits & (1u << i)) && (props.memoryTypes[i].propertyFlags & flags) == flags) return i;
    }
    return UINT32_MAX;
}

bool create_swapchain() {
    VkSurfaceCapabilitiesKHR caps;
    vkGetPhysicalDeviceSurfaceCapabilitiesKHR(g.phys, g.surface, &caps);
#ifndef _WIN32
    if (caps.currentExtent.width == UINT32_MAX) {
        int w = 0, h = 0;
        SDL_GetWindowSizeInPixels(g.window, &w, &h);
        caps.currentExtent.width = std::clamp(static_cast<uint32_t>(w), caps.minImageExtent.width, caps.maxImageExtent.width);
        caps.currentExtent.height = std::clamp(static_cast<uint32_t>(h), caps.minImageExtent.height, caps.maxImageExtent.height);
    }
#endif
    if (caps.currentExtent.width == 0 || caps.currentExtent.height == 0) return false;
    uint32_t n = 0;
    vkGetPhysicalDeviceSurfaceFormatsKHR(g.phys, g.surface, &n, nullptr);
    std::vector<VkSurfaceFormatKHR> formats(n);
    vkGetPhysicalDeviceSurfaceFormatsKHR(g.phys, g.surface, &n, formats.data());
    g.swap_format = formats[0].format;
    VkColorSpaceKHR space = formats[0].colorSpace;
    for (auto& f : formats) {
        if (f.format == VK_FORMAT_B8G8R8A8_UNORM) {
            g.swap_format = f.format;
            space = f.colorSpace;
        }
    }
    g.swap_extent = caps.currentExtent;
    VkSwapchainCreateInfoKHR ci{VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR};
    ci.surface = g.surface;
    /* presentq3: PS3BASE_PRESENT_IMAGES borne [2,4], defaut 2 (= min+1
     * historique). 3 = file plus profonde, mode Fifo inchange. */
    uint32_t want_images = caps.minImageCount + 1;
    if (const char* e = std::getenv("PS3BASE_PRESENT_IMAGES")) {
        const long n = std::atol(e);
        if (n >= 2 && n <= 4) want_images = uint32_t(n);
    }
    ci.minImageCount = want_images;
    if (caps.maxImageCount && ci.minImageCount > caps.maxImageCount) ci.minImageCount = caps.maxImageCount;
    ci.imageFormat = g.swap_format;
    ci.imageColorSpace = space;
    ci.imageExtent = g.swap_extent;
    ci.imageArrayLayers = 1;
    ci.imageUsage = VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
    ci.imageSharingMode = VK_SHARING_MODE_EXCLUSIVE;
    ci.preTransform = caps.currentTransform;
    ci.compositeAlpha = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR;
    ci.presentMode = VK_PRESENT_MODE_FIFO_KHR;
    if (hooks::fps_unlock_target() > 60.5 || dlssg::want_low_latency_present()) {
        uint32_t pm = 0;
        vkGetPhysicalDeviceSurfacePresentModesKHR(g.ctx.phys, g.surface, &pm, nullptr);
        std::vector<VkPresentModeKHR> modes(pm);
        vkGetPhysicalDeviceSurfacePresentModesKHR(g.ctx.phys, g.surface, &pm, modes.data());
        bool immediate = dlssg::want_low_latency_present() && std::find(modes.begin(), modes.end(), VK_PRESENT_MODE_IMMEDIATE_KHR) != modes.end();
        if (immediate) ci.presentMode = VK_PRESENT_MODE_IMMEDIATE_KHR;
        else if (std::find(modes.begin(), modes.end(), VK_PRESENT_MODE_MAILBOX_KHR) != modes.end()) ci.presentMode = VK_PRESENT_MODE_MAILBOX_KHR;
        else if (std::find(modes.begin(), modes.end(), VK_PRESENT_MODE_IMMEDIATE_KHR) != modes.end()) ci.presentMode = VK_PRESENT_MODE_IMMEDIATE_KHR;
    }
    ci.clipped = VK_TRUE;
    ci.oldSwapchain = g.swapchain;
    VkSwapchainKHR sc;
    if (VkResult r = vkCreateSwapchainKHR(g.device, &ci, nullptr, &sc); r != VK_SUCCESS) {
        LOG_ERROR("gpu", "vkCreateSwapchainKHR %ux%u failed %d", g.swap_extent.width, g.swap_extent.height, int(r));
        return false;
    }
    if (g.swapchain) vkDestroySwapchainKHR(g.device, g.swapchain, nullptr);
    g.swapchain = sc;
    vkGetSwapchainImagesKHR(g.device, g.swapchain, &n, nullptr);
    g_presentq_images = n;
    g.swap_images.resize(n);
    vkGetSwapchainImagesKHR(g.device, g.swapchain, &n, g.swap_images.data());
    dlssg::set_backbuffer(g.swap_extent.width, g.swap_extent.height);
    LOG_INFO("gpu", "swapchain %ux%u, %u images, present mode %d", g.swap_extent.width, g.swap_extent.height, n, int(ci.presentMode));
    return true;
}

bool ensure_frame(uint32_t w, uint32_t h) {
    if (g.frame && g.frame_w == w && g.frame_h == h) return true;
    vkDeviceWaitIdle(g.device);
    if (g.frame) {
        vkDestroyImage(g.device, g.frame, nullptr);
        vkFreeMemory(g.device, g.frame_mem, nullptr);
        vkDestroyBuffer(g.device, g.staging, nullptr);
        vkFreeMemory(g.device, g.staging_mem, nullptr);
    }
    VkImageCreateInfo ii{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
    ii.imageType = VK_IMAGE_TYPE_2D;
    ii.format = VK_FORMAT_B8G8R8A8_UNORM;
    ii.extent = {w, h, 1};
    ii.mipLevels = 1;
    ii.arrayLayers = 1;
    ii.samples = VK_SAMPLE_COUNT_1_BIT;
    ii.tiling = VK_IMAGE_TILING_OPTIMAL;
    ii.usage = VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
    ii.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    if (vkCreateImage(g.device, &ii, nullptr, &g.frame) != VK_SUCCESS) return false;
    VkMemoryRequirements req;
    vkGetImageMemoryRequirements(g.device, g.frame, &req);
    VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
    ai.allocationSize = req.size;
    ai.memoryTypeIndex = find_memory_impl(req.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    vkAllocateMemory(g.device, &ai, nullptr, &g.frame_mem);
    vkBindImageMemory(g.device, g.frame, g.frame_mem, 0);
    g.staging_size = VkDeviceSize(w) * h * 4;
    VkBufferCreateInfo bi{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
    bi.size = g.staging_size;
    bi.usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT;
    vkCreateBuffer(g.device, &bi, nullptr, &g.staging);
    vkGetBufferMemoryRequirements(g.device, g.staging, &req);
    ai.allocationSize = req.size;
    ai.memoryTypeIndex = find_memory_impl(req.memoryTypeBits, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
    vkAllocateMemory(g.device, &ai, nullptr, &g.staging_mem);
    vkBindBufferMemory(g.device, g.staging, g.staging_mem, 0);
    vkMapMemory(g.device, g.staging_mem, 0, g.staging_size, 0, &g.staging_ptr);
    g.frame_w = w;
    g.frame_h = h;
    return true;
}

uint64_t g_frame_serial = 0;

struct PresentSnap {
    double every = 0.0;
    double next = 0.0;
    uint64_t freq = 0, start = 0;
    VkBuffer buf = VK_NULL_HANDLE;
    VkDeviceMemory mem = VK_NULL_HANDLE;
    void* ptr = nullptr;
    VkDeviceSize size = 0;
    uint32_t w = 0, h = 0;
    bool pending = false;
    bool by_count = false;
    /* PS3BASE_PRESENT_SNAP_ONCE=<path>: capture exactly one frame at that path.
     * The requested path is used verbatim (no directory, no present counter) so
     * a harness can name the capture it wants. It reuses the periodic capture
     * machinery: the copy is taken after osd::draw(), flushed on a successful
     * present and discarded when the display did not take the frame. */
    bool once_pending = false;
    char once_path[512] = {};
    char path[512] = {};
};

PresentSnap g_snap;

void snap_write() {
    if (!g_snap.pending) return;
    g_snap.pending = false;
    FILE* f = std::fopen(g_snap.path, "wb");
    if (!f) return;
    std::fprintf(f, "P6\n%u %u\n255\n", g_snap.w, g_snap.h);
    const uint8_t* src = static_cast<const uint8_t*>(g_snap.ptr);
    bool bgra = g.swap_format == VK_FORMAT_B8G8R8A8_UNORM || g.swap_format == VK_FORMAT_B8G8R8A8_SRGB;
    std::vector<uint8_t> row(size_t(g_snap.w) * 3);
    for (uint32_t y = 0; y < g_snap.h; y++) {
        const uint8_t* p = src + size_t(y) * g_snap.w * 4;
        for (uint32_t x = 0; x < g_snap.w; x++) {
            row[x * 3 + 0] = p[x * 4 + (bgra ? 2 : 0)];
            row[x * 3 + 1] = p[x * 4 + 1];
            row[x * 3 + 2] = p[x * 4 + (bgra ? 0 : 2)];
        }
        std::fwrite(row.data(), 1, row.size(), f);
    }
    std::fclose(f);
    LOG_INFO("gpu", "present snapshot %s", g_snap.path);
}

void snap_discard() { g_snap.pending = false; }

/* The capture is recorded after osd::draw() in blit_to_swapchain(), so what is
 * copied is the composed image and not the game frame underneath it. Writing it
 * on the next begin_frame() used to leave the last capture pending forever when
 * the run ended right after a present; submit_and_present() now flushes the copy
 * as soon as the submission fence signals. */
constexpr uint64_t kSnapFenceTimeoutNs = 2ull * 1000 * 1000 * 1000;

/* The copy is read on the host, so the submission must have finished. The wait
 * is bounded: a device that never signals used to hang this call forever behind
 * UINT64_MAX. A timeout drops the capture and logs it instead -- the frame is
 * lost, the run and the log are not. */
void snap_flush() {
    if (!g_snap.pending) return;
    if (g.device && g.fence) {
        const VkResult r = vkWaitForFences(g.device, 1, &g.fence, VK_TRUE, kSnapFenceTimeoutNs);
        if (r != VK_SUCCESS) {
            static int reported = 0;
            if (reported++ < 5) {
                if (r == VK_TIMEOUT)
                    LOG_ERROR("gpu", "present snapshot fence wait timed out after 2 s; dropping capture");
                else
                    LOG_ERROR("gpu", "present snapshot fence wait failed %d; dropping capture", int(r));
            }
            snap_discard();
            return;
        }
    }
    snap_write();
}

bool snap_due() {
    if (!g_snap.freq) {
        g_snap.freq = host::qpf();
        g_snap.start = host::qpc();
        const char* e = std::getenv("GOWA_PRESENT_SNAP");
        g_snap.every = e ? std::atof(e) : 0.0;
        g_snap.next = g_snap.every;
        /* GOWA_PRESENT_SNAP_NAMES=present names a capture after the present it
         * is about to become (present_0000123.ppm) instead of the elapsed
         * seconds since init. The default stays time-based. */
        const char* names = std::getenv("GOWA_PRESENT_SNAP_NAMES");
        g_snap.by_count = names && (std::strcmp(names, "present") == 0 || std::strcmp(names, "counter") == 0);
        const char* once = std::getenv("PS3BASE_PRESENT_SNAP_ONCE");
        if (once && *once) {
            std::snprintf(g_snap.once_path, sizeof g_snap.once_path, "%s", once);
            g_snap.once_pending = true;
        }
    }
    /* The one-shot capture is armed by env at init and fires on the next frame,
     * independently of GOWA_PRESENT_SNAP. Clearing the flag here makes it truly
     * one-shot: a failed present discards the copy rather than retrying. */
    if (g_snap.once_pending) {
        g_snap.once_pending = false;
        std::snprintf(g_snap.path, sizeof g_snap.path, "%s", g_snap.once_path);
        return true;
    }
    if (g_snap.every <= 0.0) return false;
    uint64_t now;
    now = host::qpc();
    double t = double(now - g_snap.start) / double(g_snap.freq);
    if (t < g_snap.next) return false;
    while (g_snap.next <= t) g_snap.next += g_snap.every;
    const char* d = std::getenv("GOWA_SNAP_DIR");
    if (g_snap.by_count) {
        /* The capture is queued before the present call, so the ordinal of the
         * frame being copied is the next successful present. The counter only
         * advances when vkQueuePresentKHR accepts the image, and a failed
         * present discards this capture, so this name never describes a frame
         * the display did not receive. */
        std::snprintf(g_snap.path, sizeof g_snap.path, "%s/present_%07llu.ppm", d ? d : ".",
                      static_cast<unsigned long long>(bench_events::present_count() + 1));
    } else {
        std::snprintf(g_snap.path, sizeof g_snap.path, "%s/present_%07.1f.ppm", d ? d : ".", t);
    }
    return true;
}

void snap_record(VkImage img) {
    VkDeviceSize need = VkDeviceSize(g.swap_extent.width) * g.swap_extent.height * 4;
    if (g_snap.size < need) {
        if (g_snap.buf) {
            vkDestroyBuffer(g.device, g_snap.buf, nullptr);
            vkFreeMemory(g.device, g_snap.mem, nullptr);
        }
        VkBufferCreateInfo bi{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
        bi.size = need;
        bi.usage = VK_BUFFER_USAGE_TRANSFER_DST_BIT;
        vkCreateBuffer(g.device, &bi, nullptr, &g_snap.buf);
        VkMemoryRequirements req;
        vkGetBufferMemoryRequirements(g.device, g_snap.buf, &req);
        VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
        ai.allocationSize = req.size;
        ai.memoryTypeIndex = find_memory_impl(req.memoryTypeBits, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT | VK_MEMORY_PROPERTY_HOST_CACHED_BIT);
        if (ai.memoryTypeIndex == UINT32_MAX) ai.memoryTypeIndex = find_memory_impl(req.memoryTypeBits, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
        vkAllocateMemory(g.device, &ai, nullptr, &g_snap.mem);
        vkBindBufferMemory(g.device, g_snap.buf, g_snap.mem, 0);
        vkMapMemory(g.device, g_snap.mem, 0, need, 0, &g_snap.ptr);
        g_snap.size = need;
    }
    VkBufferImageCopy c{};
    c.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
    c.imageExtent = {g.swap_extent.width, g.swap_extent.height, 1};
    vkCmdCopyImageToBuffer(g.cmd, img, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, g_snap.buf, 1, &c);
    g_snap.w = g.swap_extent.width;
    g_snap.h = g.swap_extent.height;
    g_snap.pending = true;
}

void save_slot() {
    Slot& s = g.slots[g.slot];
    s.inflight_cmds.swap(g.inflight_cmds);
    g.inflight_cmds.clear();
    s.fence = g.fence;
    s.gpu_time = g.gpu_time;
    s.gpu_time_valid = g.gpu_time_valid;
    s.ts_used = g.ts_used;
    s.acquired = g.acquired;
    s.rendered = g.rendered;
}

void load_slot(uint32_t i) {
    Slot& s = g.slots[i];
    g.slot = i;
    g.inflight_cmds.swap(s.inflight_cmds);
    s.inflight_cmds.clear();
    g.fence = s.fence;
    g.gpu_time = s.gpu_time;
    g.gpu_time_valid = s.gpu_time_valid;
    g.ts_used = s.ts_used;
    g.acquired = s.acquired;
    g.rendered = s.rendered;
}

void recycle(std::vector<VkCommandBuffer>& cmds) {
    for (VkCommandBuffer c : cmds) {
        vkResetCommandBuffer(c, 0);
        g.spare_cmds.push_back(c);
    }
    cmds.clear();
}

VkCommandBuffer spare_cmd();

void wait_all_frames() {
    VkFence fences[kFrames];
    for (uint32_t i = 0; i < kFrames; i++) fences[i] = g.slots[i].fence;
    vkWaitForFences(g.device, kFrames, fences, VK_TRUE, UINT64_MAX);
}

void retire_cmds(const VkCommandBuffer* cmds, uint32_t n, bool had_pre) {
    for (uint32_t i = 0; i < n; i++) g.inflight_cmds.push_back(cmds[i]);
    if (had_pre) g.pre = spare_cmd();
}

void begin_frame() {
    if (g.recording) return;
    uint64_t a, b, f;
    a = host::qpc();
    static const bool single = std::getenv("GOWA_FRAMES_IN_FLIGHT") && std::atoi(std::getenv("GOWA_FRAMES_IN_FLIGHT")) <= 1;
    uint32_t why = (single ? 32u : 0u) | (g.sync_all ? 64u : 0u) | (g_snap.pending ? 128u : 0u) | (dlssg::active() || dlssnr::active() ? 256u : 0u) | gpu::rsx::needs_full_wait();
    bool full = why != 0;
    static uint32_t full_n = 0, why_mask = 0;
    full_n += full;
    why_mask |= why;
    g.sync_all = false;
    uint32_t prev = g.slot, next = (g.slot + 1) % kFrames;
    save_slot();
    VkFence fences[kFrames];
    uint32_t nf = 0;
    if (full) {
        for (uint32_t i = 0; i < kFrames; i++) fences[nf++] = g.slots[i].fence;
    } else {
        fences[nf++] = g.slots[next].fence;
    }
    if (VkResult wr = vkWaitForFences(g.device, nf, fences, VK_TRUE, UINT64_MAX); wr != VK_SUCCESS) {
        static int reported = 0;
        if (reported++ < 5) LOG_ERROR("gpu", "vkWaitForFences failed %d", int(wr));
    }
    b = host::qpc();
    if (full) recycle(g.slots[prev].inflight_cmds);
    load_slot(next);
    snap_write();
    f = host::qpf();
    static double total = 0;
    static uint64_t n = 0;
    g_last_fence_ms = double(b - a) * 1000.0 / double(f);
    total += g_last_fence_ms;
    static double gpu_total = 0;
    if (g.gpu_time && g.gpu_time_valid && g.ts_used >= 2) {
        uint64_t ts[kTimestamps] = {};
        uint32_t n = g.ts_used & ~1u;
        if (vkGetQueryPoolResults(g.device, g.gpu_time, 0, n, n * sizeof ts[0], ts, sizeof ts[0], VK_QUERY_RESULT_64_BIT) == VK_SUCCESS) {
            uint64_t busy = 0, last_end = 0;
            for (uint32_t i = 0; i + 1 < n; i += 2) {
                uint64_t a0 = std::max(ts[i], last_end);
                if (ts[i + 1] > a0) busy += ts[i + 1] - a0;
                last_end = std::max(last_end, ts[i + 1]);
            }
            g_last_gpu_ms = double(busy) * g.ts_period * 1e-6;
            gpu_total += g_last_gpu_ms;
        }
    }
    if (++n % 60 == 0) {
        LOG_INFO("gpu", "fence wait %.2f ms, gpu %.2f ms per frame, %u/60 full waits (0x%x)", total / 60.0, gpu_total / 60.0, full_n, why_mask);
        full_n = why_mask = 0;
        total = 0;
        gpu_total = 0;
    }
    recycle(g.inflight_cmds);
    gpu::rsx::frame_complete(full);
    g_frame_serial++;
    g.cmd = spare_cmd();
    VkCommandBufferBeginInfo begin{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
    begin.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    vkBeginCommandBuffer(g.cmd, &begin);
    g_cmd_generation++;
    if (g.gpu_time) {
        vkCmdResetQueryPool(g.cmd, g.gpu_time, 0, kTimestamps);
        g.ts_used = 0;
        ts_mark(false);
    }
    g.recording = true;
}

void barrier(VkImage img, VkImageLayout from, VkImageLayout to, VkAccessFlags src, VkAccessFlags dst) {
    VkImageMemoryBarrier b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
    b.oldLayout = from;
    b.newLayout = to;
    b.srcAccessMask = src;
    b.dstAccessMask = dst;
    b.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    b.image = img;
    b.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    vkCmdPipelineBarrier(g.cmd, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 0, nullptr, 0, nullptr, 1, &b);
}


/* PS3BASE_DUMP_FRAMES=<n>: write every n-th presented buffer to a PNG. The FIFO
 * statistics report how many draws a frame contains; only the pixels say whether
 * those draws put anything on screen. The source is exactly what convert() feeds
 * the swapchain: LOCAL_BASE + offset, pitch bytes per row, XRGB8888 big-endian.
 */
static void dump_frame_png(const DisplayBuffer& d, uint64_t index)
{
    const char* dir_env = std::getenv("PS3BASE_FRAME_DIR");
    const std::string dir = dir_env ? dir_env : "frames";
    std::error_code ec;
    std::filesystem::create_directories(dir, ec);

    std::vector<uint8_t> rgb(size_t(d.width) * d.height * 3);
    uint64_t nonblack = 0;
    for (uint32_t y = 0; y < d.height; y++) {
        const uint8_t* row = vm::ptr(LOCAL_BASE + d.offset + y * d.pitch);
        for (uint32_t x = 0; x < d.width; x++) {
            uint32_t v;
            std::memcpy(&v, row + x * 4, 4);
            v = __builtin_bswap32(v);
            const uint8_t r = (v >> 16) & 0xFF, g2 = (v >> 8) & 0xFF, b = v & 0xFF;
            uint8_t* o = rgb.data() + (size_t(y) * d.width + x) * 3;
            o[0] = r; o[1] = g2; o[2] = b;
            if (r || g2 || b) nonblack++;
        }
    }
    const uint64_t total = uint64_t(d.width) * d.height;
    LOG_INFO("frame", "flip %llu %ux%u nonblack %llu/%llu (%.2f%%)",
             static_cast<unsigned long long>(index), d.width, d.height,
             static_cast<unsigned long long>(nonblack),
             static_cast<unsigned long long>(total),
             total ? 100.0 * double(nonblack) / double(total) : 0.0);

    char name[512];
    std::snprintf(name, sizeof name, "%s/frame_%06llu.ppm", dir.c_str(),
                  static_cast<unsigned long long>(index));
    FILE* f = std::fopen(name, "wb");
    if (!f) return;
    std::fprintf(f, "P6\n%u %u\n255\n", d.width, d.height);
    std::fwrite(rgb.data(), 1, rgb.size(), f);
    std::fclose(f);
}

void convert(const DisplayBuffer& d) {
    wait_all_frames();
    auto* dst = static_cast<uint32_t*>(g.staging_ptr);
    for (uint32_t y = 0; y < d.height; y++) {
        const uint8_t* row = vm::ptr(LOCAL_BASE + d.offset + y * d.pitch);
        uint32_t* out = dst + size_t(y) * d.width;
        for (uint32_t x = 0; x < d.width; x++) {
            uint32_t v;
            std::memcpy(&v, row + x * 4, 4);
            out[x] = __builtin_bswap32(v) | 0xFF000000u;
        }
    }
}

}

bool enabled() { return g_enabled; }

double last_fence_wait_ms() { return g_last_fence_ms; }

double last_gpu_ms() { return g_last_gpu_ms; }

uint64_t cmd_generation() { return g_cmd_generation; }

/* The window handle, for a second API that needs one (the wgpu mirror's
 * surface). A UWP build has none: it presents through a SwapChainPanel. */
#if defined(PS3BASE_UWP)
void* native_window() { return nullptr; }
#elif defined(_WIN32)
void* native_window() { return reinterpret_cast<void*>(g.hwnd); }
#else
void* native_window() { return g.window; }
#endif

/* A Vulkan entry point that does nothing. Every function the decoder might
 * call is pointed here when the host has no Vulkan, so recording commands is
 * harmless and the decoded draws still reach the wgpu backend. */

bool init() {
    if (std::getenv("GOWA_HEADLESS")) return false;
    /* PS3BASE_NO_VK reproduces, on a desktop, the state a console is always in:
     * no Vulkan at all. Same code path as a missing loader, but deliberate, so
     * the Vulkan-free decode can be debugged where symbols and a debugger exist. */
    if (std::getenv("PS3BASE_NO_VK")) {
        LOG_WARN("gpu", "Vulkan disabled on request, running the wgpu path");
        install_vk_nops();
        /* 0.8.105.0 FENETRE D3D12-SEUL: PS3BASE_NO_VK coupait aussi la creation
         * de la fenetre Win32, donc PS3BASE_WGPU_PRESENT n avait aucune surface
         * a presenter (mesure run12/run13: 'present requested but no surface',
         * aucune fenetre dans la session). Meme classe/titre/thread que le
         * chemin Vulkan ci-dessous, appele AVANT wgpu::init (main.cpp: gpu::init
         * puis wgpu::init) pour que native_window() rende le HWND a la surface
         * wgpu. Aucun swapchain Vulkan cree: g_enabled reste faux. */
#ifdef _WIN32
        if (std::getenv("PS3BASE_WGPU_PRESENT")) {
            std::mutex wm2; std::condition_variable wcv2;
            std::thread([&] {
                host::set_thread_name("Window");
                placement::apply("window");
                WNDCLASSW wc{};
                wc.lpfnWndProc = wnd_proc;
                wc.hInstance = GetModuleHandleW(nullptr);
                wc.lpszClassName = L"ps3base";
                wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
                RegisterClassW(&wc);
                float ws = window_scale();
                int cw = int(1280 * ws), ch = int(720 * ws);
                RECT work{};
                SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
                RECT frame{0, 0, 0, 0};
                AdjustWindowRect(&frame, WS_OVERLAPPEDWINDOW, FALSE);
                fit_window(cw, ch, (work.right - work.left) - (frame.right - frame.left), (work.bottom - work.top) - (frame.bottom - frame.top));
                RECT r{0, 0, cw, ch};
                AdjustWindowRect(&r, WS_OVERLAPPEDWINDOW, FALSE);
                HWND h = CreateWindowExW(0, L"ps3base", ps3base::window_title_w().c_str(), WS_OVERLAPPEDWINDOW | WS_VISIBLE, CW_USEDEFAULT, CW_USEDEFAULT, r.right - r.left, r.bottom - r.top, nullptr, nullptr, wc.hInstance, nullptr);
                if (h && want_fullscreen()) toggle_fullscreen(h);
                { std::lock_guard lk(wm2); g.hwnd = h; }
                wcv2.notify_all();
                MSG msg;
                while (GetMessageW(&msg, nullptr, 0, 0) > 0) { TranslateMessage(&msg); DispatchMessageW(&msg); }
            }).detach();
            std::unique_lock lk(wm2);
            wcv2.wait(lk, [&] { return g.hwnd != nullptr; });
            LOG_INFO("gpu", "window for wgpu surface: hwnd %p (Win32, PS3BASE_NO_VK)", (void*)g.hwnd);
        }
#endif
        return false;
    }
    if (!dlssg::load_vulkan() && volkInitialize() != VK_SUCCESS) {
        LOG_WARN("gpu", "Vulkan loader not available, running headless");
        /* No Vulkan, but the RSX decoder must still run: on a console the wgpu
         * backend is the renderer, and it takes the same decoded draws. The
         * decoder does record commands as it goes, so every vk* entry point has
         * to be callable. Point them all at one no-op instead of leaving them
         * null -- a null call was an immediate access violation at 1.2 s. */
        ::install_vk_nops();
        LOG_INFO("gpu", "all Vulkan entry points are no-ops, decoding continues");
        return false;
    }
    std::mutex wm;
    std::condition_variable wcv;
#ifdef _WIN32
    std::thread([&] {
        host::set_thread_name("Window");
        placement::apply("window");
        WNDCLASSW wc{};
        wc.lpfnWndProc = wnd_proc;
        wc.hInstance = GetModuleHandleW(nullptr);
        wc.lpszClassName = L"ps3base";
        wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
        RegisterClassW(&wc);
        float ws = window_scale();
        int cw = static_cast<int>(1280 * ws), ch = static_cast<int>(720 * ws);
        RECT work{};
        SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
        RECT frame{0, 0, 0, 0};
        AdjustWindowRect(&frame, WS_OVERLAPPEDWINDOW, FALSE);
        fit_window(cw, ch, (work.right - work.left) - (frame.right - frame.left), (work.bottom - work.top) - (frame.bottom - frame.top));
        RECT r{0, 0, cw, ch};
        AdjustWindowRect(&r, WS_OVERLAPPEDWINDOW, FALSE);
        /* The title is the disc's own (window_title_w reads TITLE from PARAM.SFO);
         * it was hardcoded to the fork's origin game, which is the wrong name on
         * every other title and the wrong name on a console build. */
        HWND h = CreateWindowExW(0, L"ps3base", ps3base::window_title_w().c_str(), WS_OVERLAPPEDWINDOW | WS_VISIBLE, CW_USEDEFAULT, CW_USEDEFAULT, r.right - r.left,
                                 r.bottom - r.top, nullptr, nullptr, wc.hInstance, nullptr);
        if (h && want_fullscreen()) toggle_fullscreen(h);
        {
            std::lock_guard lk(wm);
            g.hwnd = h;
        }
        wcv.notify_all();
        if (std::getenv("GOWA_FOCUS")) SetTimer(h, 1, 2000, nullptr);
        MSG msg;
        while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
            if (msg.message == WM_TIMER && msg.hwnd == h && GetForegroundWindow() != h) {
                keybd_event(VK_MENU, 0, 0, 0);
                keybd_event(VK_MENU, 0, KEYEVENTF_KEYUP, 0);
                SetForegroundWindow(h);
            }
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
    }).detach();
    {
        std::unique_lock lk(wm);
        wcv.wait(lk, [] { return g.hwnd != nullptr; });
    }
    std::vector<const char*> exts = {VK_KHR_SURFACE_EXTENSION_NAME, VK_KHR_WIN32_SURFACE_EXTENSION_NAME};
#else
    std::thread([&] {
        host::set_thread_name("Window");
        placement::apply("window");
        SDL_Window* w = nullptr;
        if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMEPAD)) {
            float ws = window_scale();
            int cw = static_cast<int>(1280 * ws), ch = static_cast<int>(720 * ws);
            SDL_Rect usable{};
            if (SDL_GetDisplayUsableBounds(SDL_GetPrimaryDisplay(), &usable)) fit_window(cw, ch, usable.w, usable.h - 40);
            w = SDL_CreateWindow(ps3base::window_title().c_str(), cw, ch, SDL_WINDOW_VULKAN | SDL_WINDOW_RESIZABLE | (want_fullscreen() ? SDL_WINDOW_FULLSCREEN : 0));
        }
        if (!w) LOG_ERROR("gpu", "SDL window creation failed: %s", SDL_GetError());
        {
            std::lock_guard lk(wm);
            g.window = w;
            g.window_failed = !w;
        }
        wcv.notify_all();
        if (!w) return;
        int npads = 0;
        if (SDL_JoystickID* ids = SDL_GetGamepads(&npads)) {
            for (int i = 0; i < npads; i++) {
                if (SDL_GetGamepadFromID(ids[i])) continue;
                if (SDL_Gamepad* p = SDL_OpenGamepad(ids[i])) LOG_INFO("input", "gamepad connected: %s", SDL_GetGamepadName(p));
            }
            SDL_free(ids);
        }
        /* A container has no /dev/input, so no physical pad can ever appear.
         * A virtual one keeps the gamepad path alive and gives a human without
         * a controller something to drive; it defers to a real pad when one is
         * present. See host::attach_virtual_pad. */
        host::attach_virtual_pad();
        for (;;) {
            SDL_Event e;
            if (!SDL_WaitEventTimeout(&e, 100)) continue;
            switch (e.type) {
            case SDL_EVENT_QUIT:
            case SDL_EVENT_WINDOW_CLOSE_REQUESTED:
                LOG_INFO("gpu", "window closed, exiting");
                std::fflush(nullptr);
                std::_Exit(0);
            case SDL_EVENT_WINDOW_RESIZED:
            case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED:
                g.resized = true;
                break;
            case SDL_EVENT_KEY_DOWN:
                /* Report every key to the pad layer: a tap shorter than one poll
                 * interval would otherwise be lost (see host::note_key). */
                host::note_key(static_cast<int>(e.key.scancode), true);
                if (!e.key.repeat && (e.key.key == SDLK_F11 || (e.key.key == SDLK_RETURN && (e.key.mod & SDL_KMOD_ALT)))) SDL_SetWindowFullscreen(w, !(SDL_GetWindowFlags(w) & SDL_WINDOW_FULLSCREEN));
                break;
            case SDL_EVENT_KEY_UP:
                host::note_key(static_cast<int>(e.key.scancode), false);
                break;
            case SDL_EVENT_GAMEPAD_ADDED:
                if (SDL_GetGamepadFromID(e.gdevice.which)) break;
                if (SDL_Gamepad* p = SDL_OpenGamepad(e.gdevice.which)) LOG_INFO("input", "gamepad connected: %s", SDL_GetGamepadName(p));
                break;
            default:
                break;
            }
        }
    }).detach();
    {
        std::unique_lock lk(wm);
        wcv.wait(lk, [] { return g.window != nullptr || g.window_failed; });
    }
    if (!g.window) return false;
    std::vector<const char*> exts;
    Uint32 sdl_n = 0;
    if (const char* const* se = SDL_Vulkan_GetInstanceExtensions(&sdl_n)) exts.assign(se, se + sdl_n);
    /* The headless presentation target needs its instance extension enabled HERE,
     * before vkCreateInstance: vkCreateHeadlessSurfaceEXT is not reachable otherwise. */
    static const bool want_headless = [] {
        const char* e = std::getenv("GOWA_HEADLESS_SURFACE");
        return e && e[0] == '1';
    }();
    if (want_headless) exts.push_back("VK_EXT_headless_surface");
#endif
    VkApplicationInfo app{VK_STRUCTURE_TYPE_APPLICATION_INFO};
    app.pApplicationName = "ps3base";
    app.apiVersion = VK_API_VERSION_1_3;
    VkInstanceCreateInfo ici{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
    ici.pApplicationInfo = &app;
    ici.enabledExtensionCount = static_cast<uint32_t>(exts.size());
    ici.ppEnabledExtensionNames = exts.data();
    if (VkResult r = vkCreateInstance(&ici, nullptr, &g.instance); r != VK_SUCCESS) {
        LOG_ERROR("gpu", "vkCreateInstance failed %d", int(r));
        return false;
    }
    volkLoadInstance(g.instance);
#ifdef _WIN32
    VkWin32SurfaceCreateInfoKHR sci{VK_STRUCTURE_TYPE_WIN32_SURFACE_CREATE_INFO_KHR};
    sci.hinstance = GetModuleHandleW(nullptr);
    sci.hwnd = g.hwnd;
    if (vkCreateWin32SurfaceKHR(g.instance, &sci, nullptr, &g.surface) != VK_SUCCESS) return false;
#else
    if (!SDL_Vulkan_CreateSurface(g.window, g.instance, nullptr, &g.surface)) {
        LOG_ERROR("gpu", "SDL_Vulkan_CreateSurface failed: %s", SDL_GetError());
        return false;
    }
    /* THE HEADLESS SURFACE FALLBACK (piste A tour 54): a container has only
     * /dev/dri/renderD128 and no DRI3, and RADV refuses a DRI3 XCB surface
     * ("No DRI3 support detected - required for presentation"). The device loop
     * below then finds only llvmpipe, so the discrete card is never selected --
     * that is the wall tours 51, 52 and 53 kept hitting, and it is a fact of the
     * ENVIRONMENT, not of the runtime.
     *
     * MEASURED on the RX 6600 in harbor: with an xcb surface RADV answers
     * present=NO, llvmpipe present=YES; with VK_EXT_headless_surface RADV answers
     * present=YES and 2 formats. So the same card can render and present into a
     * headless surface, and the swapchain below works unchanged.
     *
     * The SDL window is KEPT: it is where SDL delivers key events, which is how
     * the pad is driven. Only the Vulkan presentation target changes.
     *
     * Off by default; GOWA_HEADLESS_SURFACE=1 asks for it. The reason it is a
     * switch rather than a fallback is that on a real desktop the DRI3 surface is
     * the one a human can see, and silently choosing headless there would hide
     * every frame. */
    if (want_headless) {
        auto mk = reinterpret_cast<PFN_vkCreateHeadlessSurfaceEXT>(vkGetInstanceProcAddr(g.instance, "vkCreateHeadlessSurfaceEXT"));
        if (!mk) {
            LOG_ERROR("gpu", "GOWA_HEADLESS_SURFACE=1 but VK_EXT_headless_surface was not enabled on the instance");
            return false;
        }
        VkHeadlessSurfaceCreateInfoEXT hci{VK_STRUCTURE_TYPE_HEADLESS_SURFACE_CREATE_INFO_EXT};
        if (VkResult hr = mk(g.instance, &hci, nullptr, &g.surface); hr != VK_SUCCESS) {
            LOG_ERROR("gpu", "vkCreateHeadlessSurfaceEXT failed %d", int(hr));
            return false;
        }
        LOG_INFO("gpu", "presenting into a HEADLESS surface (GOWA_HEADLESS_SURFACE=1): the card is selected by its own present support");
    }
#endif
    uint32_t n = 0;
    vkEnumeratePhysicalDevices(g.instance, &n, nullptr);
    std::vector<VkPhysicalDevice> devs(n);
    vkEnumeratePhysicalDevices(g.instance, &n, devs.data());
    for (VkPhysicalDevice d : devs) {
        VkPhysicalDeviceProperties p;
        vkGetPhysicalDeviceProperties(d, &p);
        uint32_t qn = 0;
        vkGetPhysicalDeviceQueueFamilyProperties(d, &qn, nullptr);
        std::vector<VkQueueFamilyProperties> qs(qn);
        vkGetPhysicalDeviceQueueFamilyProperties(d, &qn, qs.data());
        for (uint32_t i = 0; i < qn; i++) {
            VkBool32 present = VK_FALSE;
            vkGetPhysicalDeviceSurfaceSupportKHR(d, i, g.surface, &present);
            if ((qs[i].queueFlags & VK_QUEUE_GRAPHICS_BIT) && present) {
                if (!g.phys || p.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU) {
                    g.phys = d;
                    g.queue_family = i;
                }
                break;
            }
        }
    }
    if (!g.phys) {
        LOG_ERROR("gpu", "no Vulkan device with graphics+present support (%u devices)", n);
        return false;
    }
    VkPhysicalDeviceProperties props;
    vkGetPhysicalDeviceProperties(g.phys, &props);
    float prio = 1.0f;
    VkDeviceQueueCreateInfo qci{VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO};
    qci.queueFamilyIndex = g.queue_family;
    qci.queueCount = 1;
    qci.pQueuePriorities = &prio;
    std::vector<const char*> dexts = {VK_KHR_SWAPCHAIN_EXTENSION_NAME, VK_KHR_PUSH_DESCRIPTOR_EXTENSION_NAME};
    if (dlssg::active() || dlssnr::requested()) {
        uint32_t en = 0;
        vkEnumerateDeviceExtensionProperties(g.phys, nullptr, &en, nullptr);
        std::vector<VkExtensionProperties> avail_exts(en);
        vkEnumerateDeviceExtensionProperties(g.phys, nullptr, &en, avail_exts.data());
        for (const char* want : {"VK_NVX_binary_import", "VK_NVX_image_view_handle"}) {
            for (auto& e : avail_exts) {
                if (std::strcmp(e.extensionName, want) == 0) dexts.push_back(want);
            }
        }
    }
    VkPhysicalDeviceFeatures avail{};
    vkGetPhysicalDeviceFeatures(g.phys, &avail);
    VkPhysicalDeviceVulkan13Features a13{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES};
    VkPhysicalDeviceFeatures2 a2{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2};
    a2.pNext = &a13;
    vkGetPhysicalDeviceFeatures2(g.phys, &a2);
    VkPhysicalDeviceVulkan13Features f13{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES};
    f13.dynamicRendering = VK_TRUE;
    f13.pipelineCreationCacheControl = a13.pipelineCreationCacheControl;
    VkPhysicalDeviceVulkan12Features a12{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES};
    VkPhysicalDeviceFeatures2 q2{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2};
    q2.pNext = &a12;
    vkGetPhysicalDeviceFeatures2(g.phys, &q2);
    VkPhysicalDeviceVulkan12Features f12{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES};
    f12.bufferDeviceAddress = a12.bufferDeviceAddress;
    f12.timelineSemaphore = a12.timelineSemaphore;
    if (dlssg::active() || dlssnr::requested()) f13.pNext = &f12;
    VkPhysicalDeviceFeatures2 f2{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2};
    f2.pNext = &f13;
    f2.features.samplerAnisotropy = avail.samplerAnisotropy;
    f2.features.fillModeNonSolid = avail.fillModeNonSolid;
    f2.features.depthBounds = avail.depthBounds;
    f2.features.depthClamp = avail.depthClamp;
    f2.features.logicOp = avail.logicOp;
    f2.features.independentBlend = avail.independentBlend;
    f2.features.wideLines = avail.wideLines;
    f2.features.largePoints = avail.largePoints;
    f2.features.textureCompressionBC = avail.textureCompressionBC;
    f2.features.shaderClipDistance = avail.shaderClipDistance;
    f2.features.occlusionQueryPrecise = avail.occlusionQueryPrecise;
    f2.features.shaderFloat64 = avail.shaderFloat64;
    f2.features.shaderInt64 = avail.shaderInt64;
    g.features = f2.features;
    VkDeviceCreateInfo dci{VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO};
    dci.pNext = &f2;
    dci.queueCreateInfoCount = 1;
    dci.pQueueCreateInfos = &qci;
    dci.enabledExtensionCount = static_cast<uint32_t>(dexts.size());
    dci.ppEnabledExtensionNames = dexts.data();
    if (VkResult r = vkCreateDevice(g.phys, &dci, nullptr, &g.device); r != VK_SUCCESS) {
        LOG_ERROR("gpu", "vkCreateDevice failed %d", int(r));
        return false;
    }
    volkLoadDevice(g.device);
    vkGetDeviceQueue(g.device, g.queue_family, 0, &g.queue);
    dlssg::device_ready(g.phys, g.device);
    dlssnr::device_ready(g.instance, g.phys, g.device);
    g.ctx = {g.phys, g.device, g.queue, g.queue_family, g.features, a13.pipelineCreationCacheControl == VK_TRUE};
    if (!create_swapchain()) {
        LOG_ERROR("gpu", "swapchain creation failed");
        return false;
    }
    VkCommandPoolCreateInfo pci{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
    pci.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
    pci.queueFamilyIndex = g.queue_family;
    vkCreateCommandPool(g.device, &pci, nullptr, &g.pool);
    VkCommandBufferAllocateInfo cai{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
    cai.commandPool = g.pool;
    cai.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    cai.commandBufferCount = 1;
    vkAllocateCommandBuffers(g.device, &cai, &g.cmd);
    vkAllocateCommandBuffers(g.device, &cai, &g.pre);
    g.ts_period = props.limits.timestampPeriod;
    for (Slot& sl : g.slots) {
        VkFenceCreateInfo fci{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
        fci.flags = VK_FENCE_CREATE_SIGNALED_BIT;
        vkCreateFence(g.device, &fci, nullptr, &sl.fence);
        if (props.limits.timestampComputeAndGraphics) {
            VkQueryPoolCreateInfo qci{VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO};
            qci.queryType = VK_QUERY_TYPE_TIMESTAMP;
            qci.queryCount = kTimestamps;
            if (vkCreateQueryPool(g.device, &qci, nullptr, &sl.gpu_time) != VK_SUCCESS) sl.gpu_time = VK_NULL_HANDLE;
        }
        VkSemaphoreCreateInfo sei{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
        vkCreateSemaphore(g.device, &sei, nullptr, &sl.acquired);
        vkCreateSemaphore(g.device, &sei, nullptr, &sl.rendered);
    }
    load_slot(0);
    g.ready = true;
    /* no device, no presenter: with the Vulkan no-ops installed the calls
     * above "succeed" and this used to set g_enabled = true on the CONSOLE,
     * which silently disabled the host hand-over (flip() only captures in the
     * !g_enabled branch). Measured: exactly ONE frame published in 50 s. */
    g_enabled = g.device != VK_NULL_HANDLE;
    LOG_INFO("gpu", "presenter enabled=%d (device %p)", int(g_enabled), (void*)g.device);
    bench_events::stage("presenter_ready");
    LOG_INFO("gpu", "Vulkan presenter on %s, swapchain %ux%u", props.deviceName, g.swap_extent.width, g.swap_extent.height);
    return true;
}

void shutdown() {
    if (!g.device) return;
    /* A capture recorded but not yet written describes the last frame on screen;
     * flush it before the device goes away so the final image survives exit. */
    if (!g.recording) snap_flush();
    vkDeviceWaitIdle(g.device);
    dlssnr::shutdown();
    dlssg::shutdown();
}

void set_display_buffer(uint32_t id, uint32_t offset, uint32_t pitch, uint32_t width, uint32_t height) {
    /* id >= 8 guards ONLY the dump (it indexes g.buffers[id]). Returning here killed
     * the host hand-over after eight flips: measured as ONE published frame in 50 s
     * and a frozen picture on the TV. */
    std::lock_guard lk(g.m);
    g.buffers[id] = {offset, pitch, width, height};
    LOG_INFO("gpu", "display buffer %u: offset 0x%x pitch %u %ux%u", id, offset, pitch, width, height);
}

const VkCtx& vk() { return g.ctx; }

uint64_t frame_serial() { return g_frame_serial; }

void end_frame_host() {
    gpu::rsx::frame_complete(false);
    g_frame_serial++;
}

/* Frames the display actually received: successful vkQueuePresentKHR calls,
 * not guest flips and not queued submits. */
uint64_t presented_count() { return bench_events::present_count(); }
double presentq_acquire_us() { return g_presentq_acquire_us; }
double presentq_present_us() { return g_presentq_present_us; }
uint32_t presentq_images() { return g_presentq_images; }

VkCommandBuffer frame_cmd() {
    begin_frame();
    return g.cmd;
}

VkCommandBuffer pre_cmd() {
    begin_frame();
    if (!g.pre_recording) {
        vkResetCommandBuffer(g.pre, 0);
        VkCommandBufferBeginInfo begin{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
        begin.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
        vkBeginCommandBuffer(g.pre, &begin);
        g.pre_recording = true;
    }
    return g.pre;
}

uint32_t find_memory(uint32_t bits, VkMemoryPropertyFlags flags) { return find_memory_impl(bits, flags); }

void image_barrier(VkCommandBuffer cmd, VkImage img, VkImageAspectFlags aspect, VkImageLayout from, VkImageLayout to) {
    if (from == to) return;
    VkImageMemoryBarrier b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
    b.oldLayout = from;
    b.newLayout = to;
    b.srcAccessMask = VK_ACCESS_MEMORY_WRITE_BIT;
    b.dstAccessMask = VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT;
    b.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    b.image = img;
    b.subresourceRange = {aspect, 0, 1, 0, 1};
    vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 0, nullptr, 0, nullptr, 1, &b);
}

namespace {

uint32_t gather_cmds(VkCommandBuffer out[2]) {
    uint32_t n = 0;
    if (g.pre_recording) {
        VkMemoryBarrier mb{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
        mb.srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
        mb.dstAccessMask = VK_ACCESS_VERTEX_ATTRIBUTE_READ_BIT | VK_ACCESS_SHADER_READ_BIT;
        vkCmdPipelineBarrier(g.pre, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_VERTEX_INPUT_BIT | VK_PIPELINE_STAGE_VERTEX_SHADER_BIT, 0, 1, &mb, 0, nullptr, 0, nullptr);
        vkEndCommandBuffer(g.pre);
        g.pre_recording = false;
        out[n++] = g.pre;
    }
    out[n++] = g.cmd;
    return n;
}

VkCommandBuffer spare_cmd() {
    if (!g.spare_cmds.empty()) {
        VkCommandBuffer c = g.spare_cmds.back();
        g.spare_cmds.pop_back();
        return c;
    }
    VkCommandBufferAllocateInfo cai{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
    cai.commandPool = g.pool;
    cai.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    cai.commandBufferCount = 1;
    VkCommandBuffer c = VK_NULL_HANDLE;
    vkAllocateCommandBuffers(g.device, &cai, &c);
    return c;
}

void submit_and_present(uint32_t index) {
    gpu::rsx::sync_decodes();
    dlssg::pre_submit(g.cmd, g.swap_extent.width, g.swap_extent.height);
    ts_mark(true);
    g.gpu_time_valid = g.gpu_time != VK_NULL_HANDLE;
    vkEndCommandBuffer(g.cmd);
    g.recording = false;
    vkResetFences(g.device, 1, &g.fence);
    VkPipelineStageFlags wait_stage = VK_PIPELINE_STAGE_TRANSFER_BIT;
    VkCommandBuffer cmds[2];
    bool had_pre = g.pre_recording;
    VkSubmitInfo si{VK_STRUCTURE_TYPE_SUBMIT_INFO};
    si.waitSemaphoreCount = 1;
    si.pWaitSemaphores = &g.acquired;
    si.pWaitDstStageMask = &wait_stage;
    si.commandBufferCount = gather_cmds(cmds);
    si.pCommandBuffers = cmds;
    si.signalSemaphoreCount = 1;
    si.pSignalSemaphores = &g.rendered;
    const VkResult sr = vkQueueSubmit(g.queue, 1, &si, g.fence);
    if (sr != VK_SUCCESS) {
        static int reported = 0;
        if (reported++ < 5) LOG_ERROR("gpu", "vkQueueSubmit failed %d", int(sr));
    }
    retire_cmds(cmds, si.commandBufferCount, had_pre);
    VkPresentInfoKHR pi{VK_STRUCTURE_TYPE_PRESENT_INFO_KHR};
    pi.waitSemaphoreCount = 1;
    pi.pWaitSemaphores = &g.rendered;
    pi.swapchainCount = 1;
    pi.pSwapchains = &g.swapchain;
    pi.pImageIndices = &index;
    dlssg::post_submit();
    dlssg::present_begin();
    const int64_t pq_a = frametimeline::armed() ? frametimeline::now_ns() : 0;
    VkResult r = vkQueuePresentKHR(g.queue, &pi);
    if (pq_a) g_presentq_present_us = double(frametimeline::now_ns() - pq_a) * 1e-3;
    dlssg::present_end();
    /* Count what the display actually received. A flip is a guest request; the
     * present is the frame that reached the swapchain. VK_SUBOPTIMAL still
     * displayed the image, VK_ERROR_OUT_OF_DATE_KHR did not. */
    const bool presented = r == VK_SUCCESS || r == VK_SUBOPTIMAL_KHR;
    if (presented) bench_events::present(index, g_frame_serial);
    /* The capture is named after the present it was recorded for. Only write
     * it once that present succeeded: a failed present leaves the ordinal
     * unchanged, and writing here would put a never-displayed frame under the
     * next present's name. A failed submit has no copied image to read either.
     * Waiting is only meaningful in the success case; a failed submit leaves
     * the fence unsignalled and the next begin_frame() reports it, which is the
     * pre-existing recovery path. */
    if (sr == VK_SUCCESS && presented)
        snap_flush();
    else
        snap_discard();
    if (r == VK_ERROR_OUT_OF_DATE_KHR || r == VK_SUBOPTIMAL_KHR) g.resized = true;
}

void flush_without_present() {
    if (!g.recording) return;
    gpu::rsx::sync_decodes();
    ts_mark(true);
    g.gpu_time_valid = g.gpu_time != VK_NULL_HANDLE;
    vkEndCommandBuffer(g.cmd);
    g.recording = false;
    vkResetFences(g.device, 1, &g.fence);
    VkCommandBuffer cmds[2];
    bool had_pre = g.pre_recording;
    VkSubmitInfo si{VK_STRUCTURE_TYPE_SUBMIT_INFO};
    si.commandBufferCount = gather_cmds(cmds);
    si.pCommandBuffers = cmds;
    if (VkResult sr = vkQueueSubmit(g.queue, 1, &si, g.fence); sr != VK_SUCCESS) {
        static int reported = 0;
        if (reported++ < 5) LOG_ERROR("gpu", "vkQueueSubmit failed %d", int(sr));
    }
    retire_cmds(cmds, si.commandBufferCount, had_pre);
}

bool acquire(uint32_t& index) {
    if (g.resized) {
        flush_without_present();
        vkDeviceWaitIdle(g.device);
        if (!create_swapchain()) return false;
        g.resized = false;
        begin_frame();
    }
    const int64_t pq_a = frametimeline::armed() ? frametimeline::now_ns() : 0;
    VkResult r = vkAcquireNextImageKHR(g.device, g.swapchain, UINT64_MAX, g.acquired, VK_NULL_HANDLE, &index);
    if (pq_a) g_presentq_acquire_us = double(frametimeline::now_ns() - pq_a) * 1e-3;
    if (r == VK_ERROR_OUT_OF_DATE_KHR) {
        g.resized = true;
        flush_without_present();
        return false;
    }
    return true;
}

void blit_to_swapchain(VkImage src, uint32_t w, uint32_t h, uint32_t index) {
    VkImage dst = g.swap_images[index];
    barrier(dst, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 0, VK_ACCESS_TRANSFER_WRITE_BIT);
    VkImageBlit blit{};
    blit.srcSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
    blit.srcOffsets[1] = {int32_t(w), int32_t(h), 1};
    blit.dstSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
    blit.dstOffsets[1] = {int32_t(g.swap_extent.width), int32_t(g.swap_extent.height), 1};
    vkCmdBlitImage(g.cmd, src, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, dst, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &blit, VK_FILTER_LINEAR);
    barrier(dst, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_TRANSFER_WRITE_BIT);
    osd::game_frame();
    osd::draw(g.cmd, dst, g.swap_format, g.swap_extent.width, g.swap_extent.height);
    if (snap_due()) {
        barrier(dst, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_TRANSFER_READ_BIT);
        snap_record(dst);
        barrier(dst, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_IMAGE_LAYOUT_PRESENT_SRC_KHR, VK_ACCESS_TRANSFER_READ_BIT, 0);
        return;
    }
    barrier(dst, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_PRESENT_SRC_KHR, VK_ACCESS_TRANSFER_WRITE_BIT, 0);
}

}

void submit_partial() {
    if (!g_enabled || !g.recording) return;
    gpu::rsx::sync_decodes();
    ts_mark(true);
    vkEndCommandBuffer(g.cmd);
    VkCommandBuffer cmds[2];
    bool had_pre = g.pre_recording;
    VkSubmitInfo si{VK_STRUCTURE_TYPE_SUBMIT_INFO};
    si.commandBufferCount = gather_cmds(cmds);
    si.pCommandBuffers = cmds;
    if (VkResult sr = vkQueueSubmit(g.queue, 1, &si, VK_NULL_HANDLE); sr != VK_SUCCESS) {
        static int reported = 0;
        if (reported++ < 5) LOG_ERROR("gpu", "partial vkQueueSubmit failed %d", int(sr));
    }
    for (uint32_t i = 0; i < si.commandBufferCount; i++) g.inflight_cmds.push_back(cmds[i]);
    if (had_pre) g.pre = spare_cmd();
    g.cmd = spare_cmd();
    VkCommandBufferBeginInfo begin{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
    begin.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    vkBeginCommandBuffer(g.cmd, &begin);
    g_cmd_generation++;
    ts_mark(false);
}

void present_image(VkImage img, VkImageLayout& layout, uint32_t w, uint32_t h) {
    if (!g_enabled) return;
    std::lock_guard lk(g.m);
    begin_frame();
    uint32_t index = 0;
    if (!acquire(index)) return;
    image_barrier(g.cmd, img, VK_IMAGE_ASPECT_COLOR_BIT, layout, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
    layout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
    blit_to_swapchain(img, w, h, index);
    submit_and_present(index);
}

void flip(uint32_t id) {
    /* NOT an early return: see the note above. Only the dump is guarded. */
    /* The frame dump works whether or not there is a GPU: it reads guest memory
     * directly. Headless runs are exactly where it is needed. */
    {
        static const long every = std::getenv("PS3BASE_DUMP_FRAMES")
                                      ? std::atol(std::getenv("PS3BASE_DUMP_FRAMES"))
                                      : 0;
        static std::atomic<uint64_t> n{0};
        const uint64_t k = n.fetch_add(1, std::memory_order_relaxed);
        if (every > 0 && id < 256 && (k % static_cast<uint64_t>(every)) == 0) {
            std::lock_guard lk(g.m);
            dump_frame_png(g.buffers[id], k);
        }
    }
    /* The wgpu backend is the only renderer on a host without Vulkan, and this is
     * the frame boundary the guest actually reaches: rsx::present() is the Vulkan
     * path and a console never gets there. Without this call the mirror drew and
     * nothing was ever presented -- measured as a panel that kept whatever the
     * shell last put in it. */
    if (!g_enabled) {
        /* The host (the UWP shell) cannot read the wgpu device from its own
         * thread, so the frame is captured here, on the game thread. */
        if (gpu::wgpu::device_ready()) gpu::wgpu::capture_frame_for_host();
        {
            /* Readback proof: the runtime renders offscreen, so dump what it
             * would hand to a host. PPM, every PS3BASE_WGPU_READBACK frames. */
            static const long every = std::getenv("PS3BASE_WGPU_READBACK") ? std::atol(std::getenv("PS3BASE_WGPU_READBACK")) : 0;
            static uint64_t n = 0;
            if (every > 0 && (n++ % uint64_t(every)) == 0 && gpu::wgpu::device_ready()) {
                std::vector<uint8_t> px;
                uint32_t w = 0, h = 0;
                if (gpu::wgpu::read_frame(px, w, h)) {
                    const char* dir = std::getenv("PS3BASE_FRAME_DIR") ? std::getenv("PS3BASE_FRAME_DIR") : "frames";
                    char nm[512];
                    std::snprintf(nm, sizeof nm, "%s/readback.ppm", dir);
                    if (FILE* f = std::fopen(nm, "wb")) {
                        std::fprintf(f, "P6\n%u %u\n255\n", w, h);
                        for (uint32_t i = 0; i < w * h; i++) {
                            std::fwrite(&px[size_t(i) * 4], 1, 3, f);
                        }
                        std::fclose(f);
                        LOG_INFO("wgpu", "readback %ux%u -> %s", w, h, nm);
                    }
                }
            }
        }
        /* rsx::present() a deja ferme la trame wgpu de ce flip et ecrit le plan
         * (rsx_renderer.cpp:5669-5670) : ce fallback ne remet que les pixels. */
        if (gpu::wgpu::device_ready()) gpu::wgpu::present_frame();
        return;
    }
    /* The id is read from guest memory when the low nibble does not name a
     * buffer (lv2/rsx.cpp:215-217), so it is data, not an index: refuse it
     * rather than read past the table. This sits after the wgpu block on
     * purpose -- that path never touches g.buffers, and returning earlier
     * would stop publishing frames on a build with no Vulkan. */
    if (id >= 256) {
        static int reported = 0;
        if (reported++ < 5) LOG_WARN("gpu", "flip: display buffer id %u out of range, nothing presented", id);
        return;
    }
    std::lock_guard lk(g.m);
    const DisplayBuffer d = g.buffers[id];
    if (!d.width || !d.height || !d.pitch) return;
    begin_frame();
    if (!ensure_frame(d.width, d.height)) return;
    uint32_t index = 0;
    if (!acquire(index)) return;
    convert(d);
    barrier(g.frame, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 0, VK_ACCESS_TRANSFER_WRITE_BIT);
    VkBufferImageCopy copy{};
    copy.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
    copy.imageExtent = {d.width, d.height, 1};
    vkCmdCopyBufferToImage(g.cmd, g.staging, g.frame, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &copy);
    barrier(g.frame, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_TRANSFER_READ_BIT);
    blit_to_swapchain(g.frame, d.width, d.height, index);
    submit_and_present(index);
}

bool display_buffer(uint32_t id, uint32_t& offset, uint32_t& pitch, uint32_t& width, uint32_t& height) {
    if (id >= 256) return false;
    std::lock_guard lk(g.m);
    offset = g.buffers[id].offset;
    pitch = g.buffers[id].pitch;
    width = g.buffers[id].width;
    height = g.buffers[id].height;
    return width != 0;
}

/* Called from ring_alloc when the current slot cannot hold another request:
 * submit the frame being recorded (without presenting it) and start a fresh
 * frame on the recycled slot. The guest keeps its draws; only the submit
 * boundary moves. Returns false when nothing is recording. */
bool ring_recycle_now() {
    if (!g.recording) return false;
    flush_without_present();
    begin_frame();
    return true;
}

}

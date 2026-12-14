#include <webgpu/webgpu.h>
#include "runtime/host.h"
#include "runtime/log.h"

#include <cstdarg>
#include <cstdio>
#include <cstdint>

namespace logging {
void write(Level, const char*, const char* fmt, ...) {
    va_list ap; va_start(ap, fmt);
    std::vfprintf(stderr, fmt, ap);
    va_end(ap);
    std::fputc('\n', stderr);
}
void set_level(Level) {}
void mirror_to(const char*) {}
bool enabled(Level) { return true; }
double uptime() { return 0.0; }
unsigned long long uptime_ns() { return 0; }
}

namespace host { void sleep_ms(uint32_t) {} }

namespace gpu {
void end_frame_host() {}
namespace overlay {
int level() { return 0; }
namespace stats {
void draw() {}
void pipeline_created() {}
void shader_created(uint64_t) {}
void tex_upload(uint64_t) {}
void buf_upload(uint64_t) {}
}
}
}

namespace lv2 { uint64_t rsx_flip_count() { return 0; } }

extern "C" WGPUSurface wgpuInstanceCreateSurface(WGPUInstance, WGPUSurfaceDescriptor const*) { return nullptr; }

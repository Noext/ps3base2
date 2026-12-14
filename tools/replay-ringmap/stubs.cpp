#include <webgpu/webgpu.h>
#include "runtime/host.h"
#include "runtime/log.h"

#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <string>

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

/* session:: : frametimeline (hist portable) en depend ; le rejeu ne l'arme
 * jamais (aucune sentinelle sessionframes), donc des stubs inertes suffisent. */
namespace session {
bool begin() { return false; }
bool active() { return false; }
static const std::string kNone;
const std::string& dir() { return kNone; }
FILE* open(const char*) { return nullptr; }
}

extern "C" WGPUSurface wgpuInstanceCreateSurface(WGPUInstance, WGPUSurfaceDescriptor const*) { return nullptr; }

/* Le bras TEMOIN (base 76ae9448) ne connait pas l'accesseur de compteurs du
 * ring mappe : une definition faible garde le meme driver de rejeu pour tous
 * les bras, et affiche des zeros la ou le bras mesure n'a pas de compteurs.
 * Le vrai symbole, compile dans wgpu_backend.cpp sous PS3BASE_WGPU_MOCK,
 * l'emporte (fort contre faible). */
extern "C" __attribute__((weak)) void wgpu_mock_ringmap_counters(uint64_t* out) {
    for (int i = 0; i < 9; i++) out[i] = 0;
}

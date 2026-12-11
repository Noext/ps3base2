#include "runtime/bench_events.h"

#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>

namespace bench_events {

namespace {

std::mutex g_write;
FILE* g_file = nullptr;
std::atomic<bool> g_on{false};
std::atomic<uint64_t> g_every{1};
std::atomic<uint64_t> g_count{0};
std::atomic<uint64_t> g_last_ns{0};

uint64_t now_ns() {
    const auto d = std::chrono::steady_clock::now().time_since_epoch();
    return static_cast<uint64_t>(std::chrono::duration_cast<std::chrono::nanoseconds>(d).count());
}

/* Stage names are generic constants supplied by this tree, but the writer still
 * refuses to emit anything that would break the one-object-per-line contract:
 * a quote or backslash is escaped, a control byte becomes \u00XX. Names longer
 * than the caller's buffer are dropped rather than truncated into invalid JSON. */
size_t json_escape(const char* s, char* out, size_t cap) {
    size_t n = 0;
    for (; *s; ++s) {
        const unsigned char c = static_cast<unsigned char>(*s);
        char tmp[8];
        size_t k = 1;
        tmp[0] = static_cast<char>(c);
        if (c == '"' || c == '\\') {
            tmp[0] = '\\';
            tmp[1] = static_cast<char>(c);
            k = 2;
        } else if (c < 0x20) {
            std::snprintf(tmp, sizeof tmp, "\\u%04x", unsigned(c));
            k = 6;
        }
        if (n + k + 1 > cap) return 0;
        std::memcpy(out + n, tmp, k);
        n += k;
    }
    out[n] = '\0';
    return n;
}

void write_line(const char* line, size_t len) {
    std::lock_guard lk(g_write);
    if (!g_file) return;
    std::fwrite(line, 1, len, g_file);
    std::fflush(g_file);
}

}  // namespace

void init() {
    std::lock_guard lk(g_write);
    if (g_file) return;
    const char* path = std::getenv("PS3BASE_BENCH_EVENTS");
    if (!path || !*path) return;
    FILE* f = std::fopen(path, "ab");
    if (!f) {
        std::fprintf(stderr, "bench_events: cannot append to %s\n", path);
        return;
    }
    const char* every = std::getenv("PS3BASE_BENCH_EVENTS_EVERY");
    const long n = every ? std::atol(every) : 1;
    g_every.store(n <= 1 ? uint64_t(1) : static_cast<uint64_t>(n), std::memory_order_relaxed);
    g_file = f;
    g_on.store(true, std::memory_order_release);
}

void shutdown() {
    std::lock_guard lk(g_write);
    if (!g_file) return;
    std::fflush(g_file);
    std::fclose(g_file);
    g_file = nullptr;
    g_on.store(false, std::memory_order_release);
}

bool enabled() { return g_on.load(std::memory_order_acquire); }

void stage(const char* name) {
    if (!name || !g_on.load(std::memory_order_relaxed)) return;
    char esc[192];
    if (!json_escape(name, esc, sizeof esc)) return;
    char line[320];
    const int len = std::snprintf(line, sizeof line,
                                  "{\"v\":1,\"t\":\"stage\",\"ts_ns\":%llu,\"stage\":\"%s\"}\n",
                                  static_cast<unsigned long long>(now_ns()), esc);
    if (len > 0 && static_cast<size_t>(len) < sizeof line) write_line(line, static_cast<size_t>(len));
}

uint64_t present(uint32_t image_index, uint64_t frame_serial) {
    /* The disabled path is one relaxed increment: no clock, no formatting, no
     * I/O. The ordinal is still maintained because snapshot naming and callers
     * read it even when the event stream is off. */
    const uint64_t n = g_count.fetch_add(1, std::memory_order_relaxed) + 1;
    if (!g_on.load(std::memory_order_relaxed)) return n;
    const uint64_t every = g_every.load(std::memory_order_relaxed);
    if (every > 1 && (n % every) != 0) return n;
    /* The timestamp belongs to the line that is about to be written. A present
     * sampled away leaves the getter at the previous written event instead of
     * claiming a record the file does not contain. */
    const uint64_t ts = now_ns();
    g_last_ns.store(ts, std::memory_order_relaxed);
    char line[192];
    const int len = std::snprintf(line, sizeof line,
                                  "{\"v\":1,\"t\":\"present\",\"ts_ns\":%llu,\"n\":%llu,\"img\":%u,\"frame\":%llu}\n",
                                  static_cast<unsigned long long>(ts),
                                  static_cast<unsigned long long>(n), image_index,
                                  static_cast<unsigned long long>(frame_serial));
    if (len > 0 && static_cast<size_t>(len) < sizeof line) write_line(line, static_cast<size_t>(len));
    return n;
}

uint64_t present_count() { return g_count.load(std::memory_order_relaxed); }

uint64_t last_present_ns() { return g_last_ns.load(std::memory_order_relaxed); }

}  // namespace bench_events

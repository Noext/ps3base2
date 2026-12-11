#include "gpu/rsx_method.h"

#include "runtime/log.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>

/* The audit called by the RSX FIFO walker (runtime/src/lv2/rsx.cpp).
 *
 * THE REFERENCE. RSXFIFO.cpp:979-998 is the dispatch: the register value is
 * latched into the register file (m_ctx->register_state->decode(reg, value),
 * :982) BEFORE the method is chosen, so an invalid method has already latched by
 * the time it is recognised. methods[reg] is nullptr for a declared method with
 * no handler -- latch only -- and invalid_method for a number the console does
 * not have. invalid_method (rsx_methods.cpp:19-31) logs
 *
 *     Invalid RSX method 0x%x (arg=0x%x, start=0x%x, count=0x%x, non-inc=%s)
 *
 * with start = cmd & 0xfffc and count = (cmd >> 18) & 0x7ff, then calls
 * recover_fifo() (RSXThread.cpp:1740) unless RSX FIFO accuracy is "as_ps3".
 *
 * WHAT THIS DOES. The same latch, and the same fields in the line, plus the
 * counter that makes "it happened once" tell from "it is happening 60 times a
 * second". The recovery is opt-in (PS3BASE_RSX_UNKNOWN=drop) because it changes
 * what reaches the register file and this change has no game run behind it.
 *
 * WHY THE RECOVERY IS NOT THE DEFAULT. recover_fifo() rewinds GET to a sync point
 * captured earlier (RSXThread.cpp:888, :1769) and aborts the rest of the packet
 * (:1772, RSXFIFO.cpp:416-419), on the assumption that the producer will refill
 * the FIFO. This runtime has no sync point and no producer rewriting those words,
 * so a rewind would replay the same garbage; the packet discard is the only part
 * that carries over, and it changes what reaches the register file. That change
 * is measurable only in a game run, which this patch does not have.
 */
namespace gpu::rsx {
namespace {

/* One counter per method id. The id space is 16384 entries (16 KiB of addresses
 * >> 2), so the table is the size of the space itself: an undeclared id cannot
 * grow it, which is what a garbage stream would otherwise do to host memory. The
 * index is masked exactly as the reference masks the method number, so two
 * different byte addresses that are the same method share a counter. */
constexpr unsigned kSpace = 0x4000;
/* After the first occurrence, one line per this many occurrences. */
constexpr uint64_t kRepeat = 4096;

uint32_t g_occurrences[kSpace];
uint64_t g_total = 0;
uint32_t g_distinct = 0;

bool drop_mode() {
    static const bool drop = [] {
        const char* v = std::getenv("PS3BASE_RSX_UNKNOWN");
        return v && std::strcmp(v, "drop") == 0;
    }();
    return drop;
}

}  // namespace

const char* method_name(uint32_t reg) {
    const uint32_t addr = reg & 0xFFFCu;
    unsigned lo = 0, hi = k_rsx_method_names_count;
    while (lo < hi) {
        const unsigned mid = (lo + hi) / 2;
        if (k_rsx_method_names[mid].addr < addr) lo = mid + 1;
        else hi = mid;
    }
    return (lo < k_rsx_method_names_count && k_rsx_method_names[lo].addr == addr) ? k_rsx_method_names[lo].name : nullptr;
}

int format_unknown_method(char* out, size_t cap, const UnknownMethod& u) {
    const char* name = method_name(u.reg);
    return std::snprintf(out, cap,
                         "unknown RSX method 0x%04x (%s): arg 0x%08x, start 0x%04x, count %u, occurrence %llu, %llu unknown total, %u distinct%s",
                         u.reg, name ? name : "not a PS3 method", u.arg, u.packet_start, u.packet_count,
                         static_cast<unsigned long long>(u.occurrences), static_cast<unsigned long long>(u.total), u.distinct,
                         u.drop ? ", packet dropped" : "");
}

UnknownMethod note_unknown_method(uint32_t reg, uint32_t arg, uint32_t packet_start, uint32_t packet_count) {
    UnknownMethod u;
    u.reg = reg;
    u.arg = arg;
    u.packet_start = packet_start;
    u.packet_count = packet_count;
    u.drop = drop_mode();
    u.total = ++g_total;

    uint32_t& seen = g_occurrences[(reg & 0xFFFFu) >> 2];
    if (seen == 0) g_distinct++;
    u.occurrences = ++seen;
    u.first = u.occurrences == 1;
    u.distinct = g_distinct;

    if (u.first || (u.occurrences % kRepeat) == 0) {
        char line[256];
        format_unknown_method(line, sizeof line, u);
        LOG_ERROR("rsx", "%s", line);
    }
    return u;
}

uint64_t unknown_method_total() { return g_total; }
uint32_t unknown_method_distinct() { return g_distinct; }

void reset_unknown_methods() {
    std::memset(g_occurrences, 0, sizeof g_occurrences);
    g_total = 0;
    g_distinct = 0;
}

}  // namespace gpu::rsx

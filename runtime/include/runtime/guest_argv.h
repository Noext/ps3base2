/* ps3base -- push argv/envp onto the guest stack.
 *
 * Two copies of this existed: one in main.cpp for the native boot, one as a lambda in
 * wasm_entry.cpp for the wasm boot. Both walked the stack pointer down without any bound, both had
 * the same hole, and they were fixed in two separate rounds because fixing one left the other
 * exactly as it was. That is the defect this header removes: a function written twice is a function
 * that will be wrong twice.
 *
 * The floor is the region every guest write must stay inside. pgw::write enforces the 4 GiB
 * ceiling; this is the matching floor, and the guest stack's own guard page sits far above it.
 */
#ifndef PS3BASE_RUNTIME_GUEST_ARGV_H
#define PS3BASE_RUNTIME_GUEST_ARGV_H

#include <cstdint>
#include <cstring>
#include <vector>

#include "runtime/log.h"
#include "runtime/memory.h"
#include "runtime/pgwrite.h"
#include "runtime/stack_budget.h"

namespace guestargv {

/* Pushes `count` NUL-terminated strings below `sp`, then a NULL-terminated pointer table, and
 * returns the table address. Returns 0 and leaves `sp` untouched if anything does not fit -- a
 * caller that cannot place its arguments must not continue with a half-built stack. */
inline uint32_t push_strings(uint32_t& sp, const char* const* list, int count) {
    uint64_t need = 0;
    for (int i = 0; i < count; i++) {
        if (!list[i]) {
            LOG_ERROR("argv", "push_strings: argument %d is null, not pushing anything", i);
            return 0;
        }
        need += (static_cast<uint64_t>(std::strlen(list[i])) + 1 + 15) & ~15ull;
    }
    need += ((static_cast<uint64_t>(count) + 1) * 8 + 15) & ~15ull;
    if (!stackbudget::fits(sp, need)) {
        LOG_ERROR("argv",
                  "push_strings: %d argument(s) need %llu bytes but the stack has %u above 0x%x; refusing",
                  count, (unsigned long long)need, sp, stackbudget::kFloor);
        return 0;
    }
    /* Nothing is written before the whole budget is known, so a refusal above leaves the stack as
     * it was. */
    std::vector<uint32_t> addrs;
    addrs.reserve(static_cast<size_t>(count));
    for (int i = 0; i < count; i++) {
        const uint32_t len = static_cast<uint32_t>(std::strlen(list[i])) + 1;
        sp -= (len + 15) & ~15u;
        pgw::write(sp, list[i], len);
        addrs.push_back(sp);
    }
    sp -= static_cast<uint32_t>((addrs.size() + 1) * 8 + 15) & ~15u;
    const uint32_t ptrs = sp;
    const uint32_t table = static_cast<uint32_t>((addrs.size() + 1) * 8);
    if (!vm::range_mapped(ptrs, table)) {
        LOG_ERROR("argv", "push_strings: pointer table at 0x%08x (%u bytes) is not mapped", ptrs, table);
        return 0;
    }
    for (size_t i = 0; i < addrs.size(); i++) vm::write64(ptrs + static_cast<uint32_t>(i) * 8, addrs[i]);
    vm::write64(ptrs + static_cast<uint32_t>(addrs.size()) * 8, 0);
    return ptrs;
}

}  // namespace guestargv

#endif
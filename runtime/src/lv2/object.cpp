#include "runtime/lv2_clock.h"
#include "ppu/ops.h"
#include "object.h"

namespace lv2 {

namespace {

std::mutex g_lock;
std::map<uint32_t, std::shared_ptr<Object>> g_objects;
std::map<uint32_t, uint32_t> g_next;

}

uint32_t add_object(uint32_t base, std::shared_ptr<Object> obj) {
    std::lock_guard lk(g_lock);
    uint32_t id;
    if (base == 0x3F000000) {
        uint32_t& next = g_next[base];
        id = base + 1 + next++;
    } else {
        static uint32_t shared_index = 0;
        id = base + (shared_index++ % 8192) * 0x100;
        while (g_objects.count(id)) id = base + (shared_index++ % 8192) * 0x100;
    }
    g_objects[id] = std::move(obj);
    return id;
}

std::shared_ptr<Object> get_object(uint32_t id) {
    std::lock_guard lk(g_lock);
    auto it = g_objects.find(id);
    return it == g_objects.end() ? nullptr : it->second;
}

bool get_object_by_name(const std::string& name, uint32_t& id_out, std::shared_ptr<Object>& obj_out) {
    std::lock_guard lk(g_lock);
    for (auto& kv : g_objects) {
        if (kv.second->name == name) {
            id_out = kv.first;
            obj_out = kv.second;
            return true;
        }
    }
    return false;
}

bool remove_object(uint32_t id) {
    std::lock_guard lk(g_lock);
    return g_objects.erase(id) != 0;
}

uint64_t system_time_us() {
    /* The arithmetic lives in runtime/lv2_clock.h and has a test: the guest clock must be
     * monotone and must never report the epoch. It sat inline here, untestable, while the
     * syscall above it returned a constant. */
    static const uint64_t start = ppu::timebase();
    return lv2clock::from_timebase(ppu::timebase(), start);
}

}
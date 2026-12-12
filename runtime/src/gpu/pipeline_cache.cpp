#include "runtime/pipeline_cache.h"

#include <algorithm>

namespace gpu {
namespace wgpu {

PipelineCache::PipelineCache(size_t capacity)
    : slots_(capacity ? capacity : 1), capacity_(capacity ? capacity : 1) {}

size_t PipelineCache::slot_for(const PipelineKey& key) const {
    /* Linear probing. A pipeline cache is small (hundreds of entries) and the
     * probe sequence stays short at that load factor, so a chained map would add
     * allocation without buying anything measurable.
     *
     * The probe must NOT stop at the first free slot: evict_one() frees a slot
     * anywhere in the ring, so a key inserted after its home slot can sit
     * PAST a hole left by an eviction. Stopping at the hole would report the
     * key absent, dupliquer l'entrée à chaque insert et perdre le handle
     * d'origine -- the original code had exactly this shape, hidden because
     * eviction was rare at capacity 256 with a few hundred live pipelines.
     * Scan the whole sequence, remember the first free slot, and return the
     * matching slot if the key is anywhere in it. */
    const size_t start = static_cast<size_t>(hash_key(key) % capacity_);
    size_t first_free = capacity_;
    for (size_t i = 0; i < capacity_; i++) {
        const size_t s = (start + i) % capacity_;
        if (!slots_[s].live) {
            if (first_free == capacity_) first_free = s;
            continue;
        }
        if (slots_[s].key == key) return s;
    }
    return first_free != capacity_ ? first_free : start;
}

/* A memo entry is only a shortcut to its slot. Every memo hit revalidates
 * that the slot is still live, still folds to the same value, and still holds
 * the same handle -- so an eviction (or a recycled slot) through insert()
 * can never leave a stale handle answering a lookup. If validation fails the
 * memo entry is dropped and the caller takes the normal probe path. */
bool PipelineCache::memo_valid(const Memo& m) const {
    if (!m.valid || !m.folded || !m.handle || m.slot >= capacity_) return false;
    const Entry& e = slots_[m.slot];
    return e.live && e.folded == m.folded && e.handle == m.handle;
}

/* The fold alone is never an identity -- it is a checksum, and the memo is a
 * shortcut TO a slot, not a substitute for comparing keys. A memo hit is
 * only returned when the slot still holds exactly the queried key. This is
 * what keeps two distinct states that fold alike (or that a stale slide left
 * in the memo) from answering each other's handles. */
bool PipelineCache::memo_matches(const Memo& m, const PipelineKey& key) const {
    if (!memo_valid(m)) return false;
    return slots_[m.slot].key == key;
}

void PipelineCache::memo_push(const void* block, uint64_t epoch, uint64_t folded,
                              uint64_t handle, size_t slot) {
    if (!handle || !folded) return; /* 0 folded is the "nothing folded yet" sentinel */
    memo_[1] = memo_[0];
    memo_[0] = Memo{block, epoch, folded, handle, slot, true};
}

void PipelineCache::memo_touch(size_t s) {
    if (slots_[s].live) slots_[s].last_used = ++clock_;
}

uint64_t PipelineCache::find(const PipelineKey& key) {
    stats_.lookups++;
    /* Memo first, key-compared BEFORE any fold: a run of consecutive draws in
     * the same state (the measured majority) must not pay the fold either --
     * the fold is ~18-40 ns on its own, comparable to the whole old lookup.
     * The stored full key decides the memo hit; the fold is only computed for
     * the slot-store on the probe path (and cached in the entry). The hit
     * still counts as a hit, exactly as the probe path counted it. */
    for (int i = 0; i < 2; i++) {
        const Memo& m = memo_[i];
        if (m.valid && memo_matches(m, key)) {
            stats_.hits++;
            memo_touch(m.slot);
            uint64_t handle = m.handle;
            if (i == 1) { Memo hit = memo_[1]; Memo old0 = memo_[0]; memo_[0] = hit; memo_[1] = old0; }
            return handle;
        }
        if (m.valid && !memo_valid(m))
            memo_[i].valid = false; /* stale: slot was evicted under this entry */
    }
    clock_++;
    const size_t s = slot_for(key);
    if (slots_[s].live && slots_[s].key == key) {
        slots_[s].last_used = clock_;
        if (!slots_[s].folded) slots_[s].folded = fold_key(slots_[s].key);
        stats_.hits++;
        memo_push(nullptr, 0, slots_[s].folded, slots_[s].handle, s);
        return slots_[s].handle;
    }
    stats_.misses++;
    frame_misses_++;
    return 0;
}

/* Pointer identity: the caller proves the state block is the same object,
 * at the same generation, as the one it last looked up -- so the folded key
 * it carries is the folded key of THIS state, and the memo compare alone is
 * the whole lookup. No identity (null block, epoch 0) is never trusted, and
 * an identity that does not match is not a miss: it means "state changed",
 * and the caller falls back to find() with the freshly gathered key. Only a
 * validated memo hit counts here. */
uint64_t PipelineCache::find_by_identity(const void* block, uint64_t epoch, uint64_t folded) {
    if (!block || !epoch || !folded) return 0;
    for (int i = 0; i < 2; i++) {
        const Memo& m = memo_[i];
        if (m.valid && m.block == block && m.epoch == epoch && m.folded == folded &&
            memo_valid(m)) {
            stats_.lookups++;
            stats_.hits++;
            memo_touch(m.slot);
            uint64_t handle = m.handle;
            if (i == 1) { Memo hit = memo_[1]; Memo old0 = memo_[0]; memo_[0] = hit; memo_[1] = old0; }
            return handle;
        }
        if (m.valid && m.block == block && m.epoch == epoch && m.folded == folded)
            memo_[i].valid = false; /* stale: slot was evicted under this identity */
    }
    return 0;
}

void PipelineCache::insert(const PipelineKey& key, uint64_t handle) {
    if (!handle) return;  /* a caller that failed to create must not poison the cache */
    size_t s = slot_for(key);
    /* slot_for() returns the matching slot if the key is present, otherwise the
     * first free one -- which may be past the end of a full table. Only an absent
     * key at capacity needs an eviction, and the eviction frees a slot that the
     * second probe can then find. */
    if (!(slots_[s].live && slots_[s].key == key) && entries_used_ >= capacity_) {
        evict_one();
        s = slot_for(key);
    }
    if (!slots_[s].live) entries_used_++;
    slots_[s].key = key;
    slots_[s].handle = handle;
    slots_[s].last_used = ++clock_;
    slots_[s].folded = fold_key(key);
    slots_[s].live = true;
    memo_push(nullptr, 0, slots_[s].folded, handle, s);
}

void PipelineCache::insert_by_identity(const PipelineKey& key, uint64_t handle,
                                       const void* block, uint64_t epoch, uint64_t folded) {
    insert(key, handle);
    if (!handle || !block || !epoch || !folded) return;
    const size_t s = slot_for(key);
    if (slots_[s].live && slots_[s].key == key && slots_[s].handle == handle)
        memo_push(block, epoch, folded, handle, s);
}

void PipelineCache::evict_one() {
    /* Least recently used. Scanning is O(capacity) and only happens on a miss at
     * capacity, which is the pathological case we want to count anyway. */
    size_t oldest = 0;
    for (size_t i = 1; i < capacity_; i++) {
        if (!slots_[i].live) { oldest = i; break; }
        if (slots_[i].last_used < slots_[oldest].last_used) oldest = i;
    }
    if (slots_[oldest].live) {
        slots_[oldest].live = false;
        entries_used_--;
        stats_.evictions++;
        /* Invalidate any memo entry pointing at the evicted slot now; entries
         * pointing at other slots stay valid (memo_valid rechecks anyway). */
        for (Memo& m : memo_)
            if (m.valid && m.slot == oldest) m.valid = false;
    }
}

void PipelineCache::end_frame() {
    if (frame_misses_ > capacity_) stats_.thrash_frames++;
    frame_misses_ = 0;
}

}  // namespace wgpu
}  // namespace gpu

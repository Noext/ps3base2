#pragma once

#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <new>
#if defined(_WIN32)
#include <malloc.h>
#endif

/* MinGW's libstdc++ does not expose std::aligned_alloc; Windows has
 * _aligned_malloc/_aligned_free, which must be paired. Kept here so the
 * arena compiles for the UWP DLL as well as for the POSIX builds. */
namespace gpu {
inline void* arena_aligned_alloc(size_t n) {
#if defined(_WIN32)
    return _aligned_malloc(n, 256);
#else
    return std::aligned_alloc(256, n);
#endif
}
inline void arena_aligned_free(void* p) {
#if defined(_WIN32)
    _aligned_free(p);
#else
    std::free(p);
#endif
}
}  // namespace gpu

/* FrameArena: a bump allocator for ALL the short-lived temporary buffers of
 * ONE draw. Everything handed out lives in pre-reserved blocks and is valid
 * until the matching rewind(); nothing allocated here may outlive the draw
 * that scoped it, and nothing in the pool is ever handed to a cache that
 * keeps it across frames.
 *
 * Why: the hot path creates function-local std::vector/std::string objects
 * per draw (color targets, the byte-swapped inline vertex stream, the wgpu
 * bind-group entries and key). Each one pays a malloc/free pair (and, for an
 * unreserved vector, several growth reallocations) even when the mapping
 * lookup is a cache hit. A bump pointer over reserved memory removes them;
 * the pool only grows to the true peak and then stops allocating.
 *
 * Scope: FrameArenaScope saves a mark on entry and rewinds to it on exit.
 * Marks nest LIFO — draw() scopes the whole draw, the wgpu bind path scopes
 * its own temporaries inside it — so an inner scope never invalidates memory
 * the outer scope handed out below its mark. No pointer outlives its draw:
 * the command buffer is recorded inside the scope and no global keeps a
 * pointer into the pool (g_pass copies the Surface* VALUES, never the list).
 * The pool is per-thread (thread_local) so a background compile thread can
 * never rewind memory the renderer may still read, and so the renderer
 * thread pays no lock. */

namespace gpu {

class FrameArena {
public:
    FrameArena() = default;
    FrameArena(const FrameArena&) = delete;
    FrameArena& operator=(const FrameArena&) = delete;

    ~FrameArena() {
        for (size_t i = 0; i < nblocks_; i++) {
            if (i < kInline) arena_aligned_free(blocks_[i]);
            else if (overflow_) arena_aligned_free(overflow_[i - kInline]);
        }
        std::free(overflow_);
        std::free(overflow_caps_);
    }

    /* Carve `bytes` (rounded up to `align`, so queue-write offsets and every
     * allocation keep their alignment) out of the current block, allocating
     * a fresh block when the remainder is too small. The returned memory is
     * uninitialized and stays valid until the enclosing scope rewinds. A
     * zero-size request returns one alignment unit, never nullptr, so
     * callers passing the pointer along see a valid address. Failure throws
     * std::bad_alloc: silently overlapping buffers would be worse. */
    void* alloc(size_t bytes, size_t align = 256) {
        const size_t need = bytes ? align_up(bytes, align) : align;
        if (head_ + need > cap_) {
            const size_t nb = need > kBlock ? need : kBlock;
            uint8_t* b = static_cast<uint8_t*>(arena_aligned_alloc(align_up(nb, 256)));
            if (!b) throw std::bad_alloc();
            register_block(b, nb);
            cur_ = b;
            cap_ = nb;
            head_ = 0;
            ++idx_;
        }
        void* p = cur_ + head_;
        head_ += need;
        return p;
    }

    template <typename T>
    T* alloc_array(size_t n) {
        return static_cast<T*>(alloc(n * sizeof(T)));
    }

    struct Mark {
        size_t idx;
        size_t head;
    };
    Mark mark() const { return Mark{idx_, head_}; }
    void rewind(const Mark& m) {
        idx_ = m.idx;
        head_ = m.head;
        if (nblocks_) {
            cur_ = block(idx_);
            cap_ = block_cap(idx_);
        }
    }
    void reset() { rewind(Mark{0, 0}); }

    size_t head() const { return head_; }
    size_t blocks() const { return nblocks_; }

private:
    static constexpr size_t kBlock = 1u << 20; /* 1 MiB */
    static constexpr size_t kInline = 8;       /* block pointers kept inline */
    static constexpr size_t kMaxBlocks = 4096;
    static size_t align_up(size_t v, size_t align) {
        return align ? ((v + align - 1) & ~(align - 1)) : v;
    }

    uint8_t* block(size_t i) const {
        return i < kInline ? blocks_[i] : overflow_[i - kInline];
    }
    size_t block_cap(size_t i) const {
        return i < kInline ? static_cast<size_t>(caps_[i]) : static_cast<size_t>(overflow_caps_[i - kInline]);
    }
    void register_block(uint8_t* b, size_t cap) {
        if (nblocks_ >= kMaxBlocks) { arena_aligned_free(b); throw std::bad_alloc(); }
        if (nblocks_ < kInline) {
            blocks_[nblocks_] = b;
            caps_[nblocks_] = uint32_t(cap);
        } else {
            if (!overflow_) {
                overflow_ = static_cast<uint8_t**>(std::calloc(kMaxBlocks - kInline, sizeof(uint8_t*)));
                overflow_caps_ = static_cast<uint32_t*>(std::calloc(kMaxBlocks - kInline, sizeof(uint32_t)));
                if (!overflow_ || !overflow_caps_) throw std::bad_alloc();
            }
            overflow_[nblocks_ - kInline] = b;
            overflow_caps_[nblocks_ - kInline] = uint32_t(cap);
        }
        nblocks_++;
    }

    uint8_t* blocks_[kInline] = {};
    uint32_t caps_[kInline] = {};
    uint8_t** overflow_ = nullptr;
    uint32_t* overflow_caps_ = nullptr;
    size_t nblocks_ = 0;
    size_t idx_ = 0;    /* current block index */
    uint8_t* cur_ = nullptr;
    size_t cap_ = 0;    /* usable bytes in the current block */
    size_t head_ = 0;   /* bump offset in the current block */
};

/* The per-thread arena behind every draw temporary. */
inline FrameArena& frame_arena() {
    thread_local FrameArena arena;
    return arena;
}

/* RAII scope: rewinds to the entry mark on destruction. Construct it at the
 * top of draw() (renderer) and at the top of the wgpu bind block; nested
 * scopes unwind LIFO (see the header comment). */
struct FrameArenaScope {
    explicit FrameArenaScope(FrameArena& a) : arena_(a), mark_(a.mark()) {}
    ~FrameArenaScope() { arena_.rewind(mark_); }
    FrameArenaScope(const FrameArenaScope&) = delete;
    FrameArenaScope& operator=(const FrameArenaScope&) = delete;
private:
    FrameArena& arena_;
    FrameArena::Mark mark_;
};

/* SmallVector: a fixed-capacity inline buffer for tiny, per-draw lists (the
 * four color targets, the texture-copy descriptors, the clear attachments).
 * Never allocates: elements beyond the inline capacity are dropped, and
 * every call site bounds its pushes by construction (4 surface slots, one
 * copy per mip region, <=4 colors + depth). Iteration/indexing/size() match
 * the std::vector surface they replace, so call sites change only the type. */
template <typename T, size_t N>
class SmallVector {
public:
    SmallVector() = default;
    SmallVector(const SmallVector&) = delete;
    SmallVector& operator=(const SmallVector&) = delete;
    /* Movable only (color_targets() returns by value): copies are deleted so
     * a caller cannot accidentally copy a list it meant to fill in place. */
    SmallVector(SmallVector&& o) noexcept : size_(o.size_) {
        for (size_t i = 0; i < size_; i++) data_[i] = o.data_[i];
    }
    SmallVector& operator=(SmallVector&& o) noexcept {
        if (this != &o) {
            size_ = o.size_;
            for (size_t i = 0; i < size_; i++) data_[i] = o.data_[i];
        }
        return *this;
    }

    void push_back(const T& v) {
        if (size_ >= N) return; /* bounded by construction at every call site */
        data_[size_++] = v;
    }
    void clear() { size_ = 0; }
    bool empty() const { return size_ == 0; }
    size_t size() const { return size_; }
    T& operator[](size_t i) { return data_[i]; }
    const T& operator[](size_t i) const { return data_[i]; }
    T* data() { return data_; }
    const T* data() const { return data_; }
    T* begin() { return data_; }
    T* end() { return data_ + size_; }
    const T* begin() const { return data_; }
    const T* end() const { return data_ + size_; }

private:
    T data_[N];
    size_t size_ = 0;
};

/* ArenaArray: a std::vector-shaped append-only view over arena memory, for
 * lists whose size is known at runtime (the wgpu bind-group entries). Same
 * rule as SmallVector: pushes past the arena reservation are dropped, and
 * the call site reserves more than its construction bound (44: 4 uniforms +
 * 4 vertex pairs + 16 fragment pairs + slack), so nothing is ever dropped
 * in practice. */
template <typename T>
class ArenaArray {
public:
    ArenaArray(FrameArena& a, size_t capacity)
        : data_(a.alloc_array<T>(capacity)), cap_(capacity) {}
    ArenaArray(const ArenaArray&) = delete;
    ArenaArray& operator=(const ArenaArray&) = delete;

    void push_back(const T& v) {
        if (size_ >= cap_) return;
        data_[size_++] = v;
    }
    bool empty() const { return size_ == 0; }
    size_t size() const { return size_; }
    T& operator[](size_t i) { return data_[i]; }
    const T& operator[](size_t i) const { return data_[i]; }
    T* data() const { return data_; }
    T* begin() const { return data_; }
    T* end() const { return data_ + size_; }

private:
    T* data_;
    size_t cap_;
    size_t size_ = 0;
};

/* ArenaString: a byte builder over arena memory, for the bind-group cache
 * key (per draw, ~360 bytes). Same std::string-shaped append/reserve/find
 * surface the call site uses; the bytes live in the arena for the draw's
 * scope only and are never stored (the cache map key is a heap std::string
 * built from them on a miss only). Reserve(0) still returns a valid pointer
 * (one alignment unit); find() returns npos when absent. */
class ArenaString {
public:
    static constexpr size_t npos = size_t(-1);
    ArenaString(FrameArena& a, size_t capacity) : data_(a.alloc_array<char>(capacity)), cap_(capacity) {}
    ArenaString(const ArenaString&) = delete;
    ArenaString& operator=(const ArenaString&) = delete;

    void reserve(size_t n) { (void)n; } /* capacity fixed at construction */
    void append(const char* s, size_t n) {
        if (size_ + n > cap_) return;
        std::memcpy(data_ + size_, s, n);
        size_ += n;
    }
    void append(const char* s) { append(s, std::strlen(s)); }
    ArenaString& operator+=(const char* s) { append(s); return *this; }
    size_t find(const char* s, size_t pos = 0) const {
        const size_t n = std::strlen(s);
        for (size_t i = pos; i + n <= size_; i++)
            if (!std::memcmp(data_ + i, s, n)) return i;
        return npos;
    }
    size_t size() const { return size_; }
    bool empty() const { return size_ == 0; }
    const char* data() const { return data_; }
    char* data() { return data_; }

private:
    char* data_;
    size_t cap_;
    size_t size_ = 0;
};

} // namespace gpu

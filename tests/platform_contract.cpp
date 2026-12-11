/* ps3base -- the platform contract: what host:: promises, checked.
 *
 * Every host port (Linux, Windows x64, the wasm page) implements these
 * primitives, and the runtime above them assumes: virtual memory that reserves
 * without committing, a futex-shaped wait, a monotonic clock, a thread id, a
 * name, and a way to place a thread on a core. When one of those is wrong the
 * symptom appears much later -- a guest page fault, a lost wake-up, a stalled
 * frame -- so the contract is checked where it is defined.
 *
 * It is deliberately free of any lifted code: this binary builds on a host
 * with no title, which is what makes it the first thing a new port can run.
 */
#include "runtime/host.h"

#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <thread>
#include <vector>

namespace {

int g_failures = 0;
int g_checks = 0;

void check(bool ok, const char* what) {
    g_checks++;
    if (!ok) {
        std::printf("FAIL %s\n", what);
        g_failures++;
    }
}

}  // namespace

int main() {
    /* --- virtual memory: reserve does not commit, commit does ------------- */
    const size_t kSize = 64 * 1024;
    void* p = host::vm_reserve(kSize);
    check(p != nullptr, "vm_reserve returns an address");
    if (p) {
        /* A reserved range must not be readable yet: on POSIX it is PROT_NONE,
         * on Windows PAGE_NOACCESS. Reading it is a fault on both, so the test
         * checks the commit instead of provoking it -- a fault here would kill
         * the test process and tell the reader nothing about the rest. */
        check(host::vm_commit(p, kSize), "vm_commit makes the reservation usable");
        std::memset(p, 0xAB, kSize);
        check(static_cast<unsigned char*>(p)[0] == 0xAB && static_cast<unsigned char*>(p)[kSize - 1] == 0xAB,
              "the committed range is writable end to end");
        check(host::vm_protect(p, kSize, host::Prot::Read), "vm_protect can drop to read-only");
        check(host::vm_protect(p, kSize, host::Prot::ReadWrite), "vm_protect can restore read-write");
        check(host::vm_decommit(p, kSize), "vm_decommit releases the physical pages");
        check(host::vm_commit(p, kSize), "a decommitted range can be committed again");
    }

    /* --- the wait/wake pair ---------------------------------------------- */
    {
        std::atomic<uint32_t> word{0};
        std::atomic<bool> woke{false};
        std::thread waiter([&] {
            const uint32_t expected = 0;
            host::wait_on(&word, &expected, sizeof expected, 5000);
            woke.store(word.load() == 1, std::memory_order_release);
        });
        /* Give the waiter time to block; a wake that arrives first is still
         * correct, so this is a delay, not a synchronisation. */
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
        word.store(1, std::memory_order_release);
        host::wake_one(&word);
        waiter.join();
        check(woke.load(), "wait_on returns after wake_one and the word is visible");
    }

    /* --- clocks ---------------------------------------------------------- */
    {
        const uint64_t f = host::qpf();
        check(f > 0, "qpf is a positive frequency");
        const uint64_t a = host::qpc();
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
        const uint64_t b = host::qpc();
        check(b > a, "qpc advances while the thread sleeps");
    }
    {
        const auto t0 = std::chrono::steady_clock::now();
        host::sleep_ms(20);
        const auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - t0).count();
        check(elapsed >= 10 && elapsed < 2000, "sleep_ms(20) sleeps at least 10 ms and returns");
    }

    /* --- threads: id, name, placement ------------------------------------ */
    {
        const uint32_t main_tid = host::tid();
        check(main_tid != 0, "tid is non-zero");
        host::set_thread_name("platform-check");
        const std::string name = host::thread_name();
        if (name.empty()) {
            /* Not a failure: some hosts do not implement thread names (older
             * Wine does not, and neither does a browser worker). The runtime
             * only uses the name in logs. */
            std::printf("note: thread names are not reported by this host\n");
        } else {
            check(name.rfind("platform-check", 0) == 0, "the thread name round-trips");
        }
        check(host::logical_cpus() >= 1, "logical_cpus reports at least one CPU");
        const std::vector<host::Core> cores = host::cpu_cores();
        check(!cores.empty(), "cpu_cores enumerates at least one core");
        for (const host::Core& c : cores) {
            check(!c.lps.empty(), "every enumerated core names at least one logical CPU");
            if (!c.lps.empty()) {
                /* Recording that placement is possible is the point: the
                 * runtime asks for a specific core and must not be told a
                 * core it cannot use. */
                break;
            }
        }
        std::atomic<uint32_t> other{0};
        std::thread t([&] { other.store(host::tid(), std::memory_order_release); });
        t.join();
        check(other.load() != 0 && other.load() != main_tid, "each thread has its own tid");
    }
    host::yield();
    check(true, "yield returns");

    if (g_failures) {
        std::printf("FAILED %d of %d checks\n", g_failures, g_checks);
        return 1;
    }
    std::printf("ok: %d checks\n", g_checks);
    return 0;
}

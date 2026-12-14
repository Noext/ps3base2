/* ps3base -- a short sleep is honoured, not rounded up to the scheduler tick.
 *
 * The console returns from sys_timer_usleep after the requested time. The host
 * timer does not: SetWaitableTimerEx and clock_nanosleep are quantised, so a
 * 130 us request came back in ~900 us and every call lost the difference. This
 * test drives the same primitive the HLE uses (host::sleep_us) and asserts the
 * measured `got - req` distribution, so the claim is a number rather than a
 * belief about Windows timers.
 *
 * Criteria:
 *   - 10 000 calls of 130 us: MEDIAN(got - req) < 50 us (was ~900 us);
 *   - 10 ms sleeps: median within +-1 ms, so the long path still paces frames.
 *
 * It also prints the spin share of one core, because exact short sleeps are
 * paid for in CPU and the threshold is 5 %.
 */
#include "runtime/hostsleep.h"

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <vector>

namespace {

int g_failures = 0;

void check(bool ok, const char* what) {
    if (!ok) {
        std::printf("FAIL %s\n", what);
        g_failures++;
    }
}

int64_t median(std::vector<int64_t> v) {
    std::nth_element(v.begin(), v.begin() + v.size() / 2, v.end());
    return v[v.size() / 2];
}

int64_t percentile(std::vector<int64_t> v, double p) {
    const size_t k = size_t(double(v.size() - 1) * p);
    std::nth_element(v.begin(), v.begin() + k, v.end());
    return v[k];
}

/* One timed call: returns got - req in microseconds and the spin it cost. */
int64_t timed(uint64_t req_us, uint64_t& spun_us) {
    const auto t0 = std::chrono::steady_clock::now();
    spun_us = host::sleep_us(req_us);
    const auto t1 = std::chrono::steady_clock::now();
    return std::chrono::duration_cast<std::chrono::microseconds>(t1 - t0).count() - int64_t(req_us);
}

}  // namespace

int main() {
    /* The calibration inside sleep_us is measured on the first call; warm it up
     * so the calibration is not part of the sample. */
    uint64_t spun = 0;
    for (int i = 0; i < 200; i++) timed(130, spun);

    /* --- the poll site: 130 us, 10 000 times ------------------------------- */
    const uint64_t kReq = 130;
    const int kN = 10000;
    std::vector<int64_t> delta;
    delta.reserve(kN);
    uint64_t spin_sum = 0;
    const auto a0 = std::chrono::steady_clock::now();
    for (int i = 0; i < kN; i++) {
        uint64_t s = 0;
        delta.push_back(timed(kReq, s));
        spin_sum += s;
    }
    const auto a1 = std::chrono::steady_clock::now();
    const int64_t wall_us = std::chrono::duration_cast<std::chrono::microseconds>(a1 - a0).count();

    const int64_t med = median(delta);
    const int64_t p99 = percentile(delta, 0.99);
    const int64_t maxd = *std::max_element(delta.begin(), delta.end());
    const double spin_pct = 100.0 * double(spin_sum) / double(wall_us);
    std::printf("130us x%d: med=%+lld us p99=%+lld us max=%+lld us (spin %.1f%% of one core, %.2f ms wall/call)\n",
                kN, (long long)med, (long long)p99, (long long)maxd, spin_pct, double(wall_us) / 1000.0 / kN);
    check(med < 50, "130 us requests return within 50 us of the request (median)");

    /* --- the frame-pacing path: 10 ms must stay within +-1 ms --------------- */
    std::vector<int64_t> long_delta;
    const int kLong = 50;
    long_delta.reserve(kLong);
    for (int i = 0; i < kLong; i++) {
        uint64_t s = 0;
        long_delta.push_back(timed(10000, s));
    }
    const int64_t lmed = median(long_delta);
    const int64_t lp99 = percentile(long_delta, 0.99);
    std::printf("10ms x%d: med=%+lld us p99=%+lld us\n", kLong, (long long)lmed, (long long)lp99);
    check(lmed > -1000 && lmed < 1000, "10 ms sleeps land within +-1 ms (median)");

    if (g_failures) {
        std::printf("FAILED %d check(s)\n", g_failures);
        return 1;
    }
    std::printf("ok\n");
    return 0;
}

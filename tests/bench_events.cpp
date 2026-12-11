/* bench_events: the opt-in JSONL stream has to be absent when disabled,
 * append-only and one valid object per line when enabled, and its present
 * ordinal has to follow the successful presents rather than the calls that
 * were sampled away.
 *
 * This links only runtime/src/bench_events.cpp: the writer deliberately has no
 * GPU, title or logging dependency, so the format can be checked without a
 * device.
 */
#include "runtime/bench_events.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#ifdef _WIN32
#include <process.h>
#else
#include <unistd.h>
#endif

static int fails = 0;
static int checks = 0;
#define CHECK(cond, msg) do { \
    checks++; \
    if (!(cond)) { fails++; std::fprintf(stderr, "[FAIL] %s\n", msg); } \
} while (0)

namespace {

void set_env(const char* name, const char* value) {
#ifdef _WIN32
    _putenv_s(name, value ? value : "");
#else
    if (value) setenv(name, value, 1);
    else unsetenv(name);
#endif
}

std::string temp_path(const char* leaf) {
#ifdef _WIN32
    const long pid = _getpid();
#else
    const long pid = static_cast<long>(getpid());
#endif
    std::filesystem::path p = std::filesystem::temp_directory_path();
    p /= "ps3base-bench-events-" + std::to_string(pid) + "-" + leaf;
    return p.string();
}

std::vector<std::string> read_lines(const std::string& path) {
    std::vector<std::string> out;
    std::ifstream in(path, std::ios::binary);
    std::string line;
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        out.push_back(line);
    }
    return out;
}

bool valid_json_object(const std::string& s) {
    if (s.size() < 2 || s.front() != '{' || s.back() != '}') return false;
    bool in_string = false, escaped = false;
    int depth = 0;
    for (unsigned char c : s) {
        if (c < 0x20) return false;
        if (in_string) {
            if (escaped) escaped = false;
            else if (c == '\\') escaped = true;
            else if (c == '"') in_string = false;
            continue;
        }
        if (c == '"') in_string = true;
        else if (c == '{') depth++;
        else if (c == '}') { depth--; if (depth < 0) return false; }
    }
    return !in_string && depth == 0;
}

long long number_after(const std::string& line, const char* key) {
    const std::string needle = std::string("\"") + key + "\":";
    size_t at = line.find(needle);
    if (at == std::string::npos) return -1;
    at += needle.size();
    char* end = nullptr;
    const long long v = std::strtoll(line.c_str() + at, &end, 10);
    return end == line.c_str() + at ? -1 : v;
}

bool has_string(const std::string& line, const char* key, const char* value) {
    const std::string needle = std::string("\"") + key + "\":\"" + value + "\"";
    return line.find(needle) != std::string::npos;
}

}  // namespace

int main() {
    /* 1. Disabled: no file, no format, but the counter is still the value a
     * caller can read and it follows the same ordinal sequence. */
    {
        const std::string path = temp_path("disabled.jsonl");
        std::remove(path.c_str());
        set_env("PS3BASE_BENCH_EVENTS", nullptr);
        set_env("PS3BASE_BENCH_EVENTS_EVERY", nullptr);
        bench_events::init();
        CHECK(!bench_events::enabled(), "disabled stream reports disabled");
        CHECK(bench_events::present(7, 11) == 1, "first present ordinal is 1");
        CHECK(bench_events::present_count() == 1, "disabled run still counts presents");
        CHECK(bench_events::last_present_ns() == 0, "disabled run does no clock work");
        bench_events::stage("must_not_appear");
        bench_events::shutdown();
        CHECK(!std::filesystem::exists(path), "disabled run creates no file");
    }

    /* 2. Enabled with sampling: every second present is written, but the
     * ordinal is the unsampled one. The stage name is escaped. */
    {
        const std::string path = temp_path("sampled.jsonl");
        std::remove(path.c_str());
        set_env("PS3BASE_BENCH_EVENTS", path.c_str());
        set_env("PS3BASE_BENCH_EVENTS_EVERY", "2");
        bench_events::init();
        CHECK(bench_events::enabled(), "enabled stream reports enabled");
        bench_events::stage("boot\"x");
        CHECK(bench_events::present(0, 100) == 2, "ordinal continues across init");
        const uint64_t before = bench_events::last_present_ns();
        CHECK(bench_events::present(1, 101) == 3, "sampled-away present still increments");
        CHECK(bench_events::last_present_ns() == before,
              "a sampled-away present leaves the timestamp untouched");
        CHECK(bench_events::present(2, 102) == 4, "ordinal 4");
        const uint64_t last = bench_events::last_present_ns();
        CHECK(last > 0, "a written present records a timestamp");
        CHECK(bench_events::present(3, 103) == 5, "ordinal 5");
        CHECK(bench_events::last_present_ns() == last,
              "a second sampled-away present leaves the timestamp untouched");
        bench_events::shutdown();
        CHECK(!bench_events::enabled(), "shutdown disables the stream");

        const std::vector<std::string> lines = read_lines(path);
        CHECK(lines.size() == 3, "two sampled presents plus one stage");
        for (const std::string& line : lines) CHECK(valid_json_object(line), "one object per line");
        if (lines.size() == 3) {
            CHECK(number_after(lines[0], "v") == 1, "schema version is 1");
            CHECK(has_string(lines[0], "t", "stage"), "first event is a stage");
            CHECK(lines[0].find("\"stage\":\"boot\\\"x\"") != std::string::npos, "quote is escaped");
            CHECK(number_after(lines[1], "n") == 2, "first written present is ordinal 2");
            CHECK(number_after(lines[1], "img") == 0, "first written image index");
            CHECK(number_after(lines[1], "frame") == 100, "first written frame serial");
            CHECK(number_after(lines[2], "n") == 4, "second written present is ordinal 4");
            CHECK(number_after(lines[2], "img") == 2, "second written image index");
            CHECK(number_after(lines[2], "frame") == 102, "second written frame serial");
            CHECK(number_after(lines[2], "ts_ns") >= number_after(lines[1], "ts_ns"),
                  "timestamps are non-decreasing");
            CHECK(static_cast<uint64_t>(number_after(lines[2], "ts_ns")) == last,
                  "getter matches the last written present line");
        }
        std::remove(path.c_str());
    }

    /* 3. Default sampling writes every present, and append mode keeps an
     * earlier run's lines instead of truncating them. */
    {
        const std::string path = temp_path("append.jsonl");
        std::remove(path.c_str());
        set_env("PS3BASE_BENCH_EVENTS", path.c_str());
        set_env("PS3BASE_BENCH_EVENTS_EVERY", nullptr);
        bench_events::init();
        bench_events::present(4, 200);
        bench_events::present(5, 201);
        bench_events::shutdown();
        bench_events::init();
        bench_events::present(6, 202);
        bench_events::shutdown();
        const std::vector<std::string> lines = read_lines(path);
        CHECK(lines.size() == 3, "default sampling writes every present");
        if (lines.size() == 3) {
            CHECK(number_after(lines[0], "n") == 6, "append reopens the same ordinal sequence");
            CHECK(number_after(lines[2], "n") == 8, "ordinal keeps increasing after reopen");
        }
        std::remove(path.c_str());
    }

    set_env("PS3BASE_BENCH_EVENTS", nullptr);
    set_env("PS3BASE_BENCH_EVENTS_EVERY", nullptr);
    std::printf("%d checks, %d failures\n", checks, fails);
    return fails ? 1 : 0;
}

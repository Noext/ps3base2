#include "runtime/pad_commands.h"

#include <algorithm>
#include <cerrno>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <system_error>

namespace pad_commands {
namespace {

constexpr std::uint64_t kFnvOffset = 1469598103934665603ull;
constexpr std::uint64_t kFnvPrime = 1099511628211ull;
/* Command files are tiny; the cap only stops a corrupted path from making the
 * frame loop allocate without bound. A line longer than the cap is malformed
 * enough not to deserve a command. */
constexpr std::size_t kMaxQueueBytes = 1u << 20;

std::uint64_t fnv1a(const char* data, std::size_t size) {
    std::uint64_t hash = kFnvOffset;
    for (std::size_t i = 0; i < size; i++) {
        hash ^= static_cast<unsigned char>(data[i]);
        hash *= kFnvPrime;
    }
    return hash;
}

std::uint64_t fnv1a(const std::string& data, std::size_t size) {
    return fnv1a(data.data(), std::min(size, data.size()));
}

bool parse_number(const std::string& token, double& value) {
    if (token.empty()) return false;
    errno = 0;
    char* end = nullptr;
    const double parsed = std::strtod(token.c_str(), &end);
    if (end == token.c_str() || *end != '\0') return false;
    if (!std::isfinite(parsed)) return false;
    value = parsed;
    return true;
}

std::vector<std::string> split(const std::string& line) {
    std::vector<std::string> parts;
    std::size_t pos = 0;
    while (pos < line.size()) {
        while (pos < line.size()
               && (line[pos] == ' ' || line[pos] == '\t'
                   || line[pos] == '\r'))
            pos++;
        if (pos >= line.size()) break;
        std::size_t end = pos;
        while (end < line.size() && line[end] != ' ' && line[end] != '\t'
               && line[end] != '\r')
            end++;
        parts.push_back(line.substr(pos, end - pos));
        pos = end;
    }
    return parts;
}

bool file_stamp(const std::string& path, std::uint64_t& size,
                std::int64_t& mtime_ns) {
    std::error_code error;
    size = std::filesystem::file_size(path, error);
    if (error) return false;
    const auto mtime = std::filesystem::last_write_time(path, error);
    if (error) return false;
    mtime_ns = std::chrono::duration_cast<std::chrono::nanoseconds>(
                   mtime.time_since_epoch())
                   .count();
    return true;
}

/* Read at most `cap` bytes from the beginning. Never opens for writing. */
std::string read_head(const std::string& path, std::size_t cap) {
    std::string data;
    FILE* file = std::fopen(path.c_str(), "rb");
    if (!file) return data;
    data.reserve(4096);
    char buffer[8192];
    while (data.size() < cap) {
        const std::size_t want = std::min(sizeof buffer, cap - data.size());
        const std::size_t got = std::fread(buffer, 1, want, file);
        if (got == 0) break;
        data.append(buffer, got);
    }
    std::fclose(file);
    return data;
}

}  // namespace

bool button_of(const std::string& name, std::uint32_t& offset,
               std::uint16_t& mask, std::uint32_t& pressure) {
    struct Button {
        const char* name;
        std::uint32_t offset;
        std::uint16_t mask;
        std::uint32_t pressure;
    };
    static const Button table[] = {
        {"select", 2, 0x01, 0},   {"l3", 2, 0x02, 0},
        {"r3", 2, 0x04, 0},       {"start", 2, 0x08, 0},
        {"up", 2, 0x10, 10},      {"right", 2, 0x20, 8},
        {"down", 2, 0x40, 11},    {"left", 2, 0x80, 9},
        {"l2", 3, 0x01, 18},      {"r2", 3, 0x02, 19},
        {"l1", 3, 0x04, 16},      {"r1", 3, 0x08, 17},
        {"triangle", 3, 0x10, 12}, {"circle", 3, 0x20, 13},
        {"cross", 3, 0x40, 14},   {"square", 3, 0x80, 15},
    };
    for (const Button& button : table) {
        if (name == button.name) {
            offset = button.offset;
            mask = button.mask;
            pressure = button.pressure;
            return true;
        }
    }
    return false;
}

bool axis_of(const std::string& name, std::uint32_t& offset,
             std::uint16_t& value) {
    if (name.size() != 3 || (name[2] != '+' && name[2] != '-')) return false;
    const std::string axis = name.substr(0, 2);
    if (axis == "rx") offset = 4;
    else if (axis == "ry") offset = 5;
    else if (axis == "lx") offset = 6;
    else if (axis == "ly") offset = 7;
    else return false;
    value = name[2] == '+' ? 0xFF : 0x00;
    return true;
}

std::uint32_t frames_for_ms(double ms, bool at_least_one) {
    if (!(ms > 0.0)) return at_least_one ? 1u : 0u;
    const double frames = ms * static_cast<double>(COMMAND_HZ) / 1000.0;
    if (frames >= static_cast<double>(UINT32_MAX)) return UINT32_MAX;
    std::uint32_t count = static_cast<std::uint32_t>(frames + 0.5);
    if (at_least_one && count == 0) count = 1;
    return count;
}

bool parse_line(const std::string& line, Command& out) {
    const std::vector<std::string> parts = split(line);
    if (parts.empty() || parts[0].empty() || parts[0][0] == '#') return false;

    Command command;
    if (axis_of(parts[0], command.offset, command.axis_value)) {
        command.mask = 0;
        command.pressure = 0;
    } else if (button_of(parts[0], command.offset, command.mask,
                         command.pressure)) {
        command.axis_value = 0;
    } else {
        return false;
    }

    if (parts.size() > 1) {
        double hold_ms = 0.0;
        if (!parse_number(parts[1], hold_ms) || hold_ms < 0.0) return false;
        command.hold = frames_for_ms(hold_ms, true);
    }
    if (parts.size() > 2) {
        double gap_ms = 0.0;
        if (!parse_number(parts[2], gap_ms) || gap_ms < 0.0) return false;
        command.gap = frames_for_ms(gap_ms, false);
    }
    out = command;
    return true;
}

void QueueReader::reset() {
    offset_ = 0;
    prefix_hash_ = kFnvOffset;
}

std::size_t QueueReader::poll(std::vector<Command>& out,
                              std::size_t* rejected) {
    if (rejected) *rejected = 0;
    if (path_.empty()) return 0;

    Stamp now;
    if (!file_stamp(path_, now.size, now.mtime_ns)) return 0;
    if (stamped_ && now == stamp_) return 0;  /* no write since the last poll */
    stamp_ = now;
    stamped_ = true;

    const std::string data = read_head(path_, kMaxQueueBytes);
    if (offset_ > data.size() || fnv1a(data, offset_) != prefix_hash_) {
        /* The file shrank or its consumed prefix changed: in-place rewrite. */
        reset();
    } else if (offset_ > 0 && data.size() == offset_) {
        /* Same number of bytes but the file was written again: a writer that
         * truncates and rewrites the same command (echo > file). Re-read it so
         * the command fires again instead of being ignored because its size did
         * not change. */
        reset();
    }

    const std::size_t last_newline = data.rfind('\n');
    if (last_newline == std::string::npos || last_newline < offset_) return 0;

    std::size_t consumed = offset_;
    std::size_t added = 0;
    std::size_t bad = 0;
    while (consumed <= last_newline) {
        const std::size_t newline = data.find('\n', consumed);
        std::string line = data.substr(consumed, newline - consumed);
        consumed = newline + 1;
        const std::size_t first = line.find_first_not_of(" \t\r");
        if (first == std::string::npos || line[first] == '#') continue;
        Command command;
        if (parse_line(line, command)) {
            out.push_back(command);
            added++;
        } else {
            bad++;
        }
    }

    prefix_hash_ = fnv1a(data, consumed);
    offset_ = consumed;

    /* If everything read was consumed, record the post-read stamp. A writer may
     * have appended between the stamp and the read: the pre-read size would then
     * differ from the bytes actually consumed, and the next poll would mistake
     * the already-consumed file for a same-size rewrite and replay it. Only
     * accept the new stamp when its size matches the snapshot exactly; when the
     * file kept growing, leave the old stamp so the next poll reads again. */
    Stamp after;
    if (offset_ == data.size()
        && file_stamp(path_, after.size, after.mtime_ns)
        && after.size == data.size()) {
        stamp_ = after;
    }

    if (rejected) *rejected = bad;
    return added;
}

}  // namespace pad_commands

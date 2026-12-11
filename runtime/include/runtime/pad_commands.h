#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

/* The bench's pad command queue, read as an append-only file.
 *
 * PS3BASE_INPUT_CMD names a file of one command per line:
 *
 *   cross
 *   down 150 1200
 *   rx+ 100 200
 *
 * A button name takes an optional hold and gap, both in MILLISECONDS; they are
 * converted to pad-poll counts at 60 Hz. Axes are the four DualShock sticks,
 * rx+/rx-/ry+/ry-/lx+/lx-/ly+/ly-. Blank lines and lines starting with '#' are
 * ignored.
 *
 * Why a reader with an offset instead of "read then truncate": the bench driver
 * (tools/bench/scenario.py) APPENDS one line per trigger while the title is
 * running. Reading and then truncating loses any line appended between the read
 * and the truncation, and a partial append can be read as a command. This reader
 * never writes the file, remembers how many bytes it has consumed, and only
 * consumes complete lines (a line is complete once its '\n' is present). The
 * in-process offset is the persistent consumption point.
 *
 * Writers may either append (scenario.py) or rewrite in place (`echo x > file`,
 * tools/drive_rdr.py). A rewrite is detected by comparing the metadata stamp and
 * the hash of the already-consumed prefix, so re-writing an identical line fires
 * it again rather than being ignored because the size did not change.
 *
 * This header/source pair has no dependency on the guest, the GPU or logging, so
 * tests/pad_commands.cpp drives the exact parser and reader the runtime uses.
 */
namespace pad_commands {

/* The pad queue advances on cellPadGetData polls, which is 60 Hz in practice.
 * Durations in the command file are milliseconds; this is the conversion. */
constexpr uint32_t COMMAND_HZ = 60;
constexpr uint32_t DEFAULT_HOLD_FRAMES = 4;
constexpr uint32_t DEFAULT_GAP_FRAMES = 60;

/* One queued press. `hold` and `gap` are pad polls, not milliseconds. */
struct Command {
    uint32_t offset = 0;
    uint16_t mask = 0;
    uint32_t pressure = 0;
    uint16_t axis_value = 0;
    uint32_t hold = DEFAULT_HOLD_FRAMES;
    uint32_t gap = DEFAULT_GAP_FRAMES;
};

/* The button table from the PS3 pad layout: byte offset, bit mask, pressure
 * byte. Kept here so the test and the runtime parse the same names. */
bool button_of(const std::string& name, uint32_t& offset, uint16_t& mask,
               uint32_t& pressure);

/* An axis name (rx+, ry-, ...): byte offset and the byte to write. */
bool axis_of(const std::string& name, uint32_t& offset, uint16_t& value);

/* Milliseconds to pad polls at COMMAND_HZ, rounded to nearest. A positive
 * duration lasts at least one poll; a zero duration lasts zero unless
 * `at_least_one` is set (a hold of 0 must still be sampled by the title). */
uint32_t frames_for_ms(double ms, bool at_least_one);

/* Parse one complete line. Returns false for a blank/comment/malformed line;
 * blank and comment lines are not errors, malformed commands are. */
bool parse_line(const std::string& line, Command& out);

/* Reads new complete lines from one file. Holds no file descriptor between
 * polls, so a writer may truncate, append or replace the path freely. */
class QueueReader {
public:
    QueueReader() = default;
    explicit QueueReader(std::string path) : path_(std::move(path)) {}

    bool enabled() const { return !path_.empty(); }
    const std::string& path() const { return path_; }

    /* Append every complete line written since the previous call to `out`.
     * Returns the number of valid commands appended; `rejected` (when non-null)
     * receives the number of malformed complete lines that were consumed so they
     * cannot block later commands. A trailing partial line is left unconsumed. */
    std::size_t poll(std::vector<Command>& out, std::size_t* rejected = nullptr);

    /* Bytes consumed so far (the complete lines already returned). */
    std::uint64_t offset() const { return offset_; }

    /* Forget the consumed offset; the next poll starts from byte 0. */
    void reset();

private:
    struct Stamp {
        std::uint64_t size = 0;
        std::int64_t mtime_ns = 0;
        bool operator==(const Stamp& other) const {
            return size == other.size && mtime_ns == other.mtime_ns;
        }
    };

    std::string path_;
    std::uint64_t offset_ = 0;
    std::uint64_t prefix_hash_ = 1469598103934665603ull;
    Stamp stamp_{};
    bool stamped_ = false;
};

}  // namespace pad_commands

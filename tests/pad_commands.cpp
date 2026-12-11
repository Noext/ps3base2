/* pad_commands: the bench input queue has to deliver every press a scenario
 * appends, in order, without losing one to a read/truncate race.
 *
 * The properties checked here are the ones the old reader broke:
 *   1. several complete lines in one write are all queued, not just the first;
 *   2. a line appended while the title is running is seen on the next poll;
 *   3. a trailing partial line is never consumed -- the rest of the line is
 *      joined when it arrives, so a half-written append cannot become a press;
 *   4. a poll never truncates, shortens or rewrites the file (the driver keeps
 *      appending to it);
 *   5. hold_ms and gap_ms are milliseconds converted to 60 Hz pad polls (the old
 *      take_command_file treated numbers below 5 as seconds and above as frame
 *      counts);
 *   6. axis commands are preserved instead of being dropped as unknown buttons;
 *   7. a writer that rewrites the file in place (echo > file, drive_rdr.py) still
 *      fires even when the new text has the same size, and a longer rewrite is
 *      not skipped by a stale offset.
 */
#include "runtime/pad_commands.h"

#include <chrono>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>
#include <system_error>
#include <vector>

namespace fs = std::filesystem;
namespace pc = pad_commands;

static int fails = 0;
static int checks = 0;
#define CHECK(cond, msg) do { \
    checks++; \
    if (!(cond)) { fails++; std::fprintf(stderr, "[FAIL] %s\n", msg); } \
} while (0)

namespace {

fs::path temp_path(const char* leaf) {
    const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
    return fs::temp_directory_path()
           / ("ps3base-" + std::string(leaf) + "-" + std::to_string(stamp));
}

bool write_all(const fs::path& path, const std::string& text) {
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    out << text;
    return out.good();
}

bool append_all(const fs::path& path, const std::string& text) {
    std::ofstream out(path, std::ios::binary | std::ios::app);
    out << text;
    return out.good();
}

std::string read_all(const fs::path& path) {
    std::ifstream in(path, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(in),
                       std::istreambuf_iterator<char>());
}

/* Force a metadata-stamp change without changing the bytes, so the same-size
 * rewrite test does not depend on the filesystem's timestamp granularity. */
void bump_mtime(const fs::path& path) {
    std::error_code error;
    const auto t = fs::last_write_time(path, error);
    if (error) return;
    fs::last_write_time(path, t + std::chrono::seconds(1), error);
}

std::vector<pc::Command> poll(pc::QueueReader& reader, std::size_t* rejected = nullptr) {
    std::vector<pc::Command> out;
    reader.poll(out, rejected);
    return out;
}

}  // namespace

int main() {
    /* --- 1. the name tables the file and GOWA_AUTOPAD share --------------- */
    {
        uint32_t offset = 0;
        uint16_t mask = 0;
        uint32_t pressure = 0;
        CHECK(pc::button_of("cross", offset, mask, pressure)
              && offset == 3 && mask == 0x40 && pressure == 14,
              "cross is byte 3 bit 0x40 pressure 14");
        CHECK(pc::button_of("down", offset, mask, pressure)
              && offset == 2 && mask == 0x40 && pressure == 11,
              "down is byte 2 bit 0x40 pressure 11");
        CHECK(!pc::button_of("nonsense", offset, mask, pressure),
              "an unknown button is rejected");

        uint16_t value = 0xAA;
        CHECK(pc::axis_of("rx+", offset, value) && offset == 4 && value == 0xFF,
              "rx+ is byte 4 at 0xFF");
        CHECK(pc::axis_of("ly-", offset, value) && offset == 7 && value == 0x00,
              "ly- is byte 7 at 0x00");
        CHECK(!pc::axis_of("rx", offset, value), "an axis needs a sign");
    }

    /* --- 2. milliseconds to 60 Hz pad polls ------------------------------- */
    CHECK(pc::frames_for_ms(150.0, true) == 9, "150 ms is 9 polls at 60 Hz");
    CHECK(pc::frames_for_ms(1200.0, false) == 72, "1200 ms is 72 polls");
    CHECK(pc::frames_for_ms(16.0, true) == 1, "16 ms rounds to one poll");
    CHECK(pc::frames_for_ms(25.0, true) == 2, "25 ms rounds to two polls");
    CHECK(pc::frames_for_ms(0.0, true) == 1, "a zero hold still lasts one poll");
    CHECK(pc::frames_for_ms(0.0, false) == 0, "a zero gap is no gap");

    /* --- 3. several lines in one write ------------------------------------ */
    {
        const fs::path path = temp_path("multi");
        CHECK(write_all(path, "cross 150 1200\nrx+ 100 200\nly-\n"),
              "write three command lines");
        pc::QueueReader reader(path.string());
        std::vector<pc::Command> out = poll(reader);
        CHECK(out.size() == 3, "all three complete lines are queued at once");
        CHECK(out.size() == 3 && out[0].offset == 3 && out[0].mask == 0x40
              && out[0].hold == 9 && out[0].gap == 72,
              "cross carries hold 9 and gap 72 polls");
        CHECK(out.size() == 3 && out[1].offset == 4 && out[1].mask == 0
              && out[1].axis_value == 0xFF && out[1].hold == 6
              && out[1].gap == 12,
              "rx+ is an axis at byte 4, hold 6, gap 12");
        CHECK(out.size() == 3 && out[2].offset == 7 && out[2].mask == 0
              && out[2].axis_value == 0x00,
              "ly- keeps the full-negative axis value");
        CHECK(out.size() == 3 && out[2].hold == pc::DEFAULT_HOLD_FRAMES
              && out[2].gap == pc::DEFAULT_GAP_FRAMES,
              "an omitted hold/gap keeps the defaults");

        CHECK(read_all(path) == "cross 150 1200\nrx+ 100 200\nly-\n",
              "the queue file was not truncated or rewritten");
        CHECK(poll(reader).empty(), "a second poll with no write queues nothing");
        fs::remove(path);
    }

    /* --- 4. append while the title is running ----------------------------- */
    {
        const fs::path path = temp_path("append");
        CHECK(write_all(path, "cross 100\n"), "write the first command");
        pc::QueueReader reader(path.string());
        CHECK(poll(reader).size() == 1, "the first command is queued");
        CHECK(append_all(path, "down 100\n"), "append a second command");
        std::vector<pc::Command> out = poll(reader);
        CHECK(out.size() == 1 && out[0].offset == 2 && out[0].mask == 0x40,
              "the appended command is queued exactly once");
        CHECK(append_all(path, "up 100\nleft 100\n"), "append two more");
        out = poll(reader);
        CHECK(out.size() == 2 && out[0].offset == 2 && out[1].offset == 2,
              "both appended commands are queued in order");
        CHECK(poll(reader).empty(), "nothing is replayed once consumed");
        fs::remove(path);
    }

    /* --- 5. a partial append is never consumed ---------------------------- */
    {
        const fs::path path = temp_path("partial");
        CHECK(write_all(path, "cross 150"), "write half a line");
        pc::QueueReader reader(path.string());
        CHECK(poll(reader).empty(), "a line without a newline is not a command");
        CHECK(reader.offset() == 0, "the partial line is left unconsumed");
        CHECK(append_all(path, " 1200\n"), "complete the line");
        std::vector<pc::Command> out = poll(reader);
        CHECK(out.size() == 1 && out[0].mask == 0x40 && out[0].hold == 9
              && out[0].gap == 72,
              "the completed line is parsed with the right hold and gap");
        fs::remove(path);
    }

    /* --- 6. rewrite in place, same size and same text --------------------- */
    {
        const fs::path path = temp_path("rewrite-same");
        const std::string line = "cross 200 120\n";
        CHECK(write_all(path, line), "write one line");
        pc::QueueReader reader(path.string());
        CHECK(poll(reader).size() == 1, "the first rewrite fires");
        CHECK(write_all(path, line), "rewrite the identical line (echo > file)");
        bump_mtime(path);
        CHECK(poll(reader).size() == 1,
              "an identical rewrite of the same size fires again");
        CHECK(poll(reader).empty(), "and only once");
        fs::remove(path);
    }

    /* --- 7. rewrite in place, longer text with a different prefix --------- */
    {
        const fs::path path = temp_path("rewrite-longer");
        CHECK(write_all(path, "cross 150 1200\n"), "write a short line");
        pc::QueueReader reader(path.string());
        CHECK(poll(reader).size() == 1, "the short line fires");
        CHECK(write_all(path, "triangle 150 1200\n"), "rewrite with a longer line");
        bump_mtime(path);
        std::vector<pc::Command> out = poll(reader);
        CHECK(out.size() == 1 && out[0].offset == 3 && out[0].mask == 0x10,
              "a longer rewrite is read from byte 0, not from the old offset");
        CHECK(write_all(path, "up\n"), "rewrite with a shorter line");
        bump_mtime(path);
        out = poll(reader);
        CHECK(out.size() == 1 && out[0].offset == 2 && out[0].mask == 0x10,
              "a shorter rewrite resets the offset too");
        fs::remove(path);
    }

    /* --- 8. comments, blanks, CRLF and a malformed line ------------------- */
    {
        const fs::path path = temp_path("mixed");
        CHECK(write_all(path, "# a comment\r\n\r\ncross 100\r\nbogus 1\r\ndown\r\n"),
              "write comments, blanks, CRLF and one bad name");
        pc::QueueReader reader(path.string());
        std::size_t rejected = 0;
        std::vector<pc::Command> out = poll(reader, &rejected);
        CHECK(out.size() == 2, "the two valid commands survive the noise");
        CHECK(rejected == 1, "the malformed complete line is counted");
        CHECK(out.size() == 2 && out[0].mask == 0x40 && out[1].mask == 0x40,
              "both valid commands are cross then down");
        CHECK(poll(reader).empty(),
              "the consumed queue does not replay, malformed bytes included");
        fs::remove(path);
    }

    /* --- 9. a missing file appears later ---------------------------------- */
    {
        const fs::path path = temp_path("missing");
        pc::QueueReader reader(path.string());
        CHECK(poll(reader).empty(), "a missing file is not an error");
        CHECK(write_all(path, "start\n"), "create the file after the first poll");
        std::vector<pc::Command> out = poll(reader);
        CHECK(out.size() == 1 && out[0].offset == 2 && out[0].mask == 0x08,
              "the first line of a newly created file is queued");
        fs::remove(path);
    }

    /* --- 10. parse_line is the single parser ------------------------------ */
    {
        pc::Command command;
        CHECK(pc::parse_line("  cross\t150\t1200  ", command)
              && command.hold == 9 && command.gap == 72,
              "parse_line accepts spaces and tabs");
        CHECK(pc::parse_line("cross 0 0", command)
              && command.hold == 1 && command.gap == 0,
              "a zero hold becomes one poll, a zero gap stays zero");
        CHECK(!pc::parse_line("cross -1", command),
              "a negative duration is rejected");
        CHECK(!pc::parse_line("cross abc", command),
              "a non-numeric duration is rejected");
        CHECK(!pc::parse_line("", command), "an empty line is not a command");
        CHECK(!pc::parse_line("# comment", command), "a comment is not a command");
    }

    std::fprintf(stderr, "%d/%d checks passed\n", checks - fails, checks);
    return fails == 0 ? 0 : 1;
}

/* ps3base -- cellMic: the nine exports ssx imports.
 *
 * Fiche /tmp/opencode/fiches/mic-impl.md, derived from
 * refs/rpcs3/rpcs3/Emu/Cell/Modules/cellMic.{h,cpp}. The NIDs are the title's
 * own import table (docs/conformite/data/console-map.json, games.ssx.rows):
 * 8325E02D Init, C6328CAA End, DD1B59F0 Open, 8D229F8E Close, 1B42101B
 * IsAttached, DD724314 Start, 07E1B12C Read, B30780EB GetSignalState,
 * 323DEB41 SetSignalAttr -- module "cellMic", which is the name registered here.
 * Before this file all nine fell through to the unresolved branch, which answers
 * r3 = 0 once and says nothing.
 *
 * A console with no microphone plugged in still has the library: the 8 slots,
 * the shared memory and the state machine are software. So Init answers
 * CELL_OK, End answers CELL_OK, and every call that names a device answers
 * CELL_MICIN_ERROR_DEVICE_NOT_FOUND (0x8014010e) -- the code the enumeration
 * exists for. That is also what RPCS3 answers with its default configuration
 * (Microphone Type = Null, system_config.h:280-281 -> register_device hits
 * "case null: break", cellMic.cpp:227-229, so all 8 slots stay unregistered).
 *
 * This port registers no device ever, and not only by configuration: there is
 * no capture path. rg -n "AudioIn" runtime/src/ returns nothing, so
 * cellAudioInRegisterDevice -- the second way the reference fills a slot,
 * cellAvconfExt.cpp:515-542 -- has no counterpart here, and open_microphone
 * (:319-506) has no backend to open. A device slot can therefore never leave
 * mic_registered = false, which is why every device call below stops at
 * DEVICE_NOT_FOUND. The branches past it are written out anyway, so the next
 * lot does not find a handler that silently answers CELL_OK after the check it
 * was supposed to make.
 *
 * Deliberate deviation, and the only one:
 *
 *   cellMicIsAttached. refs/.../cellMic.cpp:929-935 takes no lock, consults
 *   neither init nor dev_num, and returns the constant 1 with a "// TODO" --
 *   its own author marks it as unmodelled. A console cannot answer "attached"
 *   for an unregistered slot: the function exists so the title knows whether to
 *   open. Here it answers check_device(dev) ? 1 : 0, i.e. 0 without a
 *   microphone, and logs the divergence once. Fiche section 8.1: with the
 *   constant 1, IsAttached(0) == 1 followed by Open(0) -> DEVICE_NOT_FOUND makes
 *   a title that trusts IsAttached read a buffer nobody fills, and the symptom
 *   appears as a hang, not as a microphone error. Returning CELL_OK from Open
 *   instead would be the fake success; this is the other side of the same
 *   trade, and the console's answer is the measurable one.
 *
 * No output structure is written by these nine: GetStatus and GetFormat* (the
 * 36-byte CellMicStatus and the 8-byte CellMicInputFormatI) are not imported by
 * ssx, so the "36 not 40" size trap (fiche 8.2) is not on this path at all.
 */
#include "common.h"

#include <atomic>
#include <cstring>
#include <mutex>

namespace hle {

namespace {

/* CellMicInError, refs/.../cellMic.h:10-31. Only the codes these nine handlers
 * can return are named; DEVICE, PORT_FULL, NOT_RUN, TRANS_EVENT, OPEN,
 * SHAREDMEMORY and MUTEX are never returned by any handler in the reference. */
constexpr int32_t MIC_ALREADY_INIT = static_cast<int32_t>(0x80140101);
constexpr int32_t MIC_NOT_INIT = static_cast<int32_t>(0x80140103);
constexpr int32_t MIC_PARAM = static_cast<int32_t>(0x80140104);
constexpr int32_t MIC_ALREADY_OPEN = static_cast<int32_t>(0x80140106);
constexpr int32_t MIC_NOT_OPEN = static_cast<int32_t>(0x80140107);
constexpr int32_t MIC_DEVICE_NOT_FOUND = static_cast<int32_t>(0x8014010e);
constexpr int32_t MIC_FATAL = static_cast<int32_t>(0x8014010f);
constexpr int32_t MIC_DEVICE_NOT_SUPPORT = static_cast<int32_t>(0x80140110);

/* 0x80010003, the tree's named refusal for a value that genuinely cannot be
 * produced. Used in exactly one place, cellMicGetSignalState's MICENG case. */
constexpr int32_t CELL_ENOSYS = static_cast<int32_t>(0x80010003);

constexpr uint32_t MAX_MICS = 8;            /* CELL_MAX_MICS, cellMic.h:126 */
constexpr uint8_t SIGTYPE_DSP = 1;          /* CELLMIC_SIGTYPE_DSP, cellMic.h:105-111 */

/* CellMicSignalState, cellMic.h:53-61. 2 and 7+ are not defined: 2 falls into
 * the reference's default and returns PARAM. */
constexpr uint32_t SIGSTATE_LOCTALK = 0;
constexpr uint32_t SIGSTATE_FARTALK = 1;
constexpr uint32_t SIGSTATE_NSR = 3;
constexpr uint32_t SIGSTATE_AGC = 4;
constexpr uint32_t SIGSTATE_MICENG = 5;
constexpr uint32_t SIGSTATE_SPKENG = 6;

/* One slot, the fields the nine handlers touch. The defaults are a null device
 * (microphone_device's own defaults, cellMic.h:274-386). */
struct DeviceState {
    bool registered = false;
    bool opened = false;
    bool started = false;
    uint8_t signal_types = 0;
};

struct MicState {
    bool init = false;
    DeviceState dev[MAX_MICS];
};

std::mutex g_lock;
MicState g_mic;

/* mic_context::check_device, cellMic.cpp:254-262: dev_num >= 8 is false, and a
 * negative dev_num arrives there as a huge u32, also false. No handler tests
 * dev_num against anything else. */
bool check_device(int32_t dev_num) {
    return dev_num >= 0 && static_cast<uint32_t>(dev_num) < MAX_MICS &&
           g_mic.dev[dev_num].registered;
}

DeviceState& device(int32_t dev_num) { return g_mic.dev[static_cast<uint32_t>(dev_num)]; }

/* be_f32: the guest reads these four bytes as a big-endian float, which is the
 * big-endian bit pattern of the value. */
void write_be_f32(uint32_t addr, float v) {
    uint32_t bits;
    std::memcpy(&bits, &v, sizeof bits);
    vm::write32(addr, bits);
}

}  // namespace

/* cellMicInit(), refs/.../cellMic.cpp:842-855. ALREADY_INIT, else CELL_OK.
 * load_config_and_init (:152-181) resets mic_list = {} and re-registers from
 * config; with the null handler nothing is registered, and this port has no
 * registering path at all (see the header comment). */
HLE_FUNC(cellMic, cellMicInit) {
    std::lock_guard lk(g_lock);
    if (g_mic.init) {
        LOG_INFO("cellMic", "cellMicInit: already initialised -> 0x80140101");
        return ret(ctx, MIC_ALREADY_INIT);
    }
    for (DeviceState& d : g_mic.dev) d = DeviceState{};   /* load_config_and_init: mic_list = {} */
    g_mic.init = true;
    LOG_INFO("cellMic", "cellMicInit: %u slots, none registered (no audio-in path) -> CELL_OK",
             MAX_MICS);
    ret(ctx, 0);
}

/* cellMicEnd(), :857-872. NOT_INIT, else CELL_OK. Devices are NOT closed: the
 * reference only clears init and the event queue fields, so mic_opened would
 * survive an End/Init pair. Here nothing can be open. */
HLE_FUNC(cellMic, cellMicEnd) {
    std::lock_guard lk(g_lock);
    if (!g_mic.init) {
        LOG_INFO("cellMic", "cellMicEnd: not initialised -> 0x80140103");
        return ret(ctx, MIC_NOT_INIT);
    }
    g_mic.init = false;
    /* :867-869 clears event_queue_key and event_queue_source. The three queue
     * functions that set them are not among ssx's imports, so no such state
     * exists in this port. */
    LOG_INFO("cellMic", "cellMicEnd -> CELL_OK (devices are not closed, as in the reference)");
    ret(ctx, 0);
}

/* cellMicOpen(dev, rate), :899-904 -> cellMicOpenEx(dev, rate, rawChannel 1,
 * DSPSampleRate rate, bufferSizeMS 0x80, CELLMIC_SIGTYPE_DSP), :876-897.
 * NOT_INIT -> DEVICE_NOT_FOUND -> ALREADY_OPEN -> open_microphone. */
HLE_FUNC(cellMic, cellMicOpen) {
    const int32_t dev_num = s32(ctx, 0);
    const int32_t sample_rate = s32(ctx, 1);
    std::lock_guard lk(g_lock);
    if (!g_mic.init) {
        LOG_INFO("cellMic", "cellMicOpen(dev=%d, rate=%d): not initialised -> 0x80140103", dev_num,
                 sample_rate);
        return ret(ctx, MIC_NOT_INIT);
    }
    if (!check_device(dev_num)) {
        LOG_INFO("cellMic", "cellMicOpen(dev=%d, rate=%d): slot not registered -> 0x8014010e",
                 dev_num, sample_rate);
        return ret(ctx, MIC_DEVICE_NOT_FOUND);
    }
    DeviceState& d = device(dev_num);
    if (d.opened) {
        LOG_INFO("cellMic", "cellMicOpen(dev=%d): already open -> 0x80140106", dev_num);
        return ret(ctx, MIC_ALREADY_OPEN);
    }
    /* A registered slot would reach open_microphone, which asks OpenAL/ALSA for
     * a capture device and, when no rate and no channel opens, returns
     * DEVICE_NOT_SUPPORT (:504). This port has no capture backend, so that is
     * this exit -- not CELL_OK, and not DEVICE_NOT_FOUND, which means "no slot".
     * Unreachable today: nothing can set registered. */
    LOG_WARN("cellMic", "cellMicOpen(dev=%d, rate=%d): no capture backend -> 0x80140110", dev_num,
             sample_rate);
    ret(ctx, MIC_DEVICE_NOT_SUPPORT);
}

/* cellMicClose(dev), :937-955. NOT_INIT -> DEVICE_NOT_FOUND -> NOT_OPEN ->
 * close_microphone. mic_registered stays true in the reference, so a closed
 * device can be opened again without re-registering. */
HLE_FUNC(cellMic, cellMicClose) {
    const int32_t dev_num = s32(ctx, 0);
    std::lock_guard lk(g_lock);
    if (!g_mic.init) {
        LOG_INFO("cellMic", "cellMicClose(dev=%d): not initialised -> 0x80140103", dev_num);
        return ret(ctx, MIC_NOT_INIT);
    }
    if (!check_device(dev_num)) {
        LOG_INFO("cellMic", "cellMicClose(dev=%d): slot not registered -> 0x8014010e", dev_num);
        return ret(ctx, MIC_DEVICE_NOT_FOUND);
    }
    DeviceState& d = device(dev_num);
    if (!d.opened) {
        LOG_INFO("cellMic", "cellMicClose(dev=%d): never opened -> 0x80140107", dev_num);
        return ret(ctx, MIC_NOT_OPEN);
    }
    d.started = false;   /* close_microphone stops a started device first, :508-532 */
    d.opened = false;
    LOG_INFO("cellMic", "cellMicClose(dev=%d) -> CELL_OK", dev_num);
    ret(ctx, 0);
}

/* cellMicIsAttached(dev): the deliberate deviation, see the header comment.
 * RPCS3 returns the constant 1 here (:929-935, "// TODO"). This answers the
 * device table, so a console with no microphone answers 0. The reference
 * consults neither init nor dev_num, and neither does this: only check_device,
 * which is false for every slot and for dev_num outside [0,8). */
HLE_FUNC(cellMic, cellMicIsAttached) {
    const int32_t dev_num = s32(ctx, 0);
    std::lock_guard lk(g_lock);
    const bool attached = check_device(dev_num);
    static std::atomic<bool> deviation_logged{false};
    if (!deviation_logged.exchange(true)) {
        LOG_WARN("cellMic",
                 "cellMicIsAttached: answering the device table (0 without a slot) where "
                 "RPCS3 returns the constant 1 (cellMic.cpp:929-935); a console cannot report "
                 "an unregistered slot as attached -- fiche 8.1");
    }
    LOG_INFO("cellMic", "cellMicIsAttached(dev=%d) -> %d", dev_num, attached ? 1 : 0);
    ret(ctx, attached ? 1 : 0);
}

/* cellMicStart(dev) = cellMicStartEx(dev, 0), :986-990 -> :959-984. The iflags
 * check of the Ex form (:963-964) is before init, but Start passes 0 so it can
 * never fire from this export. Order: init -> device -> NOT_OPEN -> start. */
HLE_FUNC(cellMic, cellMicStart) {
    const int32_t dev_num = s32(ctx, 0);
    std::lock_guard lk(g_lock);
    if (!g_mic.init) {
        LOG_INFO("cellMic", "cellMicStart(dev=%d): not initialised -> 0x80140103", dev_num);
        return ret(ctx, MIC_NOT_INIT);
    }
    if (!check_device(dev_num)) {
        LOG_INFO("cellMic", "cellMicStart(dev=%d): slot not registered -> 0x8014010e", dev_num);
        return ret(ctx, MIC_DEVICE_NOT_FOUND);
    }
    DeviceState& d = device(dev_num);
    if (!d.opened) {
        LOG_INFO("cellMic", "cellMicStart(dev=%d): not open -> 0x80140107", dev_num);
        return ret(ctx, MIC_NOT_OPEN);
    }
    /* start_microphone (:537-557) returns FATAL when the capture device refuses
     * to start (:544). With no capture backend the analogous answer is FATAL,
     * not CELL_OK with mic_started invented. Unreachable today. */
    LOG_WARN("cellMic", "cellMicStart(dev=%d): no capture backend -> 0x8014010f", dev_num);
    ret(ctx, MIC_FATAL);
}

/* cellMicRead(dev, data, max_bytes), :1376-1380 -> cell_mic_read(dev, data,
 * max_bytes, CELLMIC_SIGTYPE_DSP), :1340-1368. The success value is a byte
 * count in r3, not CELL_OK, and it is sign-extended like every s32 return.
 * Order: init -> device -> (opened AND the DSP bit) -> data null -> bytes. So
 * Read(0, NULL, n) without a device is DEVICE_NOT_FOUND, not 0 (:8.4 trap 1). */
HLE_FUNC(cellMic, cellMicRead) {
    const int32_t dev_num = s32(ctx, 0);
    const uint32_t data = a32(ctx, 1);
    const uint32_t max_bytes = a32(ctx, 2);
    std::lock_guard lk(g_lock);
    if (!g_mic.init) {
        LOG_INFO("cellMic", "cellMicRead(dev=%d, max_bytes=%u): not initialised -> 0x80140103",
                 dev_num, max_bytes);
        return ret(ctx, MIC_NOT_INIT);
    }
    if (!check_device(dev_num)) {
        LOG_INFO("cellMic", "cellMicRead(dev=%d, data=0x%x, max_bytes=%u): slot not registered "
                            "-> 0x8014010e", dev_num, data, max_bytes);
        return ret(ctx, MIC_DEVICE_NOT_FOUND);
    }
    DeviceState& d = device(dev_num);
    if (!d.opened || !(d.signal_types & SIGTYPE_DSP)) {
        LOG_INFO("cellMic", "cellMicRead(dev=%d): not open for DSP -> 0x80140107", dev_num);
        return ret(ctx, MIC_NOT_OPEN);
    }
    if (!data) {
        LOG_INFO("cellMic", "cellMicRead(dev=%d): null buffer -> 0 bytes", dev_num);
        return ret(ctx, 0);
    }
    /* The DSP ring is filled only by the OpenAL pump (:780-840); there is no
     * such pump here, so the ring stays empty and the truthful count is 0 --
     * the answer the reference gives for an empty ring as well. Unreachable
     * today, because a device cannot become opened. */
    LOG_WARN("cellMic", "cellMicRead(dev=%d, max_bytes=%u): no capture buffer -> 0 bytes", dev_num,
             max_bytes);
    ret(ctx, 0);
}

/* cellMicGetSignalState(dev, sig_state, value), :1157-1206. The pointer is
 * checked BEFORE init (:1161-1162), so GetSignalState(0, X, NULL) before Init
 * is PARAM, not NOT_INIT. An unmapped pointer is also PARAM here: the reference
 * would fault dereferencing it (the deviation cellVoice documents as its first). */
HLE_FUNC(cellMic, cellMicGetSignalState) {
    const int32_t dev_num = s32(ctx, 0);
    const uint32_t sig_state = a32(ctx, 1);
    const uint32_t value = a32(ctx, 2);
    if (!value || !vm::range_mapped(value, 4)) {
        LOG_INFO("cellMic", "cellMicGetSignalState(dev=%d, state=%u, value=0x%x): pointer is not "
                            "4 writable bytes -> 0x80140104", dev_num, sig_state, value);
        return ret(ctx, MIC_PARAM);
    }
    std::lock_guard lk(g_lock);
    if (!g_mic.init) {
        LOG_INFO("cellMic", "cellMicGetSignalState(dev=%d): not initialised -> 0x80140103", dev_num);
        return ret(ctx, MIC_NOT_INIT);
    }
    if (!check_device(dev_num)) {
        LOG_INFO("cellMic", "cellMicGetSignalState(dev=%d): slot not registered -> 0x8014010e",
                 dev_num);
        return ret(ctx, MIC_DEVICE_NOT_FOUND);
    }
    if (!device(dev_num).opened) {
        LOG_INFO("cellMic", "cellMicGetSignalState(dev=%d): not open -> 0x80140107", dev_num);
        return ret(ctx, MIC_NOT_OPEN);
    }
    switch (sig_state) {
    case SIGSTATE_LOCTALK: vm::write32(value, 9); break;   /* :1184, someone is talking */
    case SIGSTATE_FARTALK: vm::write32(value, 1); break;   /* :1188, speakers probably off */
    case SIGSTATE_NSR: write_be_f32(value, 0.0f); break;   /* :1192, no noise reduction */
    case SIGSTATE_AGC: write_be_f32(value, 1.0f); break;   /* :1196, no gain applied */
    case SIGSTATE_MICENG:
        /* :1200 writes device.calculate_energy_level(), the RMS of the DSP ring
         * (:604-624). There is no ring in this port, so there is no energy to
         * measure, and a constant would be an invented measurement. Named
         * refusal, not PARAM: 5 is a defined state, it is this port that cannot
         * answer it. Unreachable today (it needs an opened device). */
        LOG_WARN("cellMic", "cellMicGetSignalState(dev=%d, MICENG): energy needs the DSP ring, "
                            "which this port has no path to fill -> CELL_ENOSYS", dev_num);
        return ret(ctx, CELL_ENOSYS);
    case SIGSTATE_SPKENG: write_be_f32(value, 10.0f); break; /* :1204, 10 decibels */
    default:
        LOG_INFO("cellMic", "cellMicGetSignalState(dev=%d): sig_state %u is not defined "
                            "-> 0x80140104", dev_num, sig_state);
        return ret(ctx, MIC_PARAM);
    }
    LOG_INFO("cellMic", "cellMicGetSignalState(dev=%d, state=%u) -> CELL_OK", dev_num, sig_state);
    ret(ctx, 0);
}

/* cellMicSetSignalAttr(dev, sig_attrib, value), :1133-1155. Pointer before init,
 * then init -> device -> NOT_OPEN -> CELL_OK. The body writes NOTHING: the
 * reference reads no value and never compares sig_attrib to CELLMIC_SIGATTR_*,
 * it is four checks and a "// TODO" (:1149-1154). So CELL_OK with no write is
 * the reference's own behaviour, not a fabricated success -- which is why the
 * bytes behind an unmapped pointer are not read either. */
HLE_FUNC(cellMic, cellMicSetSignalAttr) {
    const int32_t dev_num = s32(ctx, 0);
    const uint32_t sig_attrib = a32(ctx, 1);
    const uint32_t value = a32(ctx, 2);
    if (!value) {
        LOG_INFO("cellMic", "cellMicSetSignalAttr(dev=%d, attrib=%u): null pointer -> 0x80140104",
                 dev_num, sig_attrib);
        return ret(ctx, MIC_PARAM);
    }
    std::lock_guard lk(g_lock);
    if (!g_mic.init) {
        LOG_INFO("cellMic", "cellMicSetSignalAttr(dev=%d): not initialised -> 0x80140103", dev_num);
        return ret(ctx, MIC_NOT_INIT);
    }
    if (!check_device(dev_num)) {
        LOG_INFO("cellMic", "cellMicSetSignalAttr(dev=%d): slot not registered -> 0x8014010e",
                 dev_num);
        return ret(ctx, MIC_DEVICE_NOT_FOUND);
    }
    if (!device(dev_num).opened) {
        LOG_INFO("cellMic", "cellMicSetSignalAttr(dev=%d): not open -> 0x80140107", dev_num);
        return ret(ctx, MIC_NOT_OPEN);
    }
    LOG_INFO("cellMic", "cellMicSetSignalAttr(dev=%d, attrib=%u) -> CELL_OK (nothing stored)",
             dev_num, sig_attrib);
    ret(ctx, 0);
}

}  // namespace hle

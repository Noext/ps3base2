#pragma once

#include "ppu/context.h"

#include <cstdint>
#include <string>

namespace lv2 {

enum : int64_t {
    CELL_OK = 0,
    CELL_EAGAIN = static_cast<int32_t>(0x80010001),
    CELL_EINVAL = static_cast<int32_t>(0x80010002),
    CELL_ENOSYS = static_cast<int32_t>(0x80010003),
    CELL_ENOMEM = static_cast<int32_t>(0x80010004),
    CELL_ESRCH = static_cast<int32_t>(0x80010005),
    CELL_ENOENT = static_cast<int32_t>(0x80010006),
    CELL_ENOEXEC = static_cast<int32_t>(0x80010007),
    CELL_EDEADLK = static_cast<int32_t>(0x80010008),
    CELL_EPERM = static_cast<int32_t>(0x80010009),
    CELL_EBUSY = static_cast<int32_t>(0x8001000A),
    CELL_ETIMEDOUT = static_cast<int32_t>(0x8001000B),
    CELL_EABORT = static_cast<int32_t>(0x8001000C),
    CELL_EFAULT = static_cast<int32_t>(0x8001000D),
    /* CELL_ENOCHILD in refs/rpcs3/rpcs3/Emu/Cell/ErrorCodes.h:118 -- the console's
     * name has the O. Value was already right. */
    CELL_ENOCHILD = static_cast<int32_t>(0x8001000E),
    CELL_ESTAT = static_cast<int32_t>(0x8001000F),
    CELL_EALIGN = static_cast<int32_t>(0x80010010),
    CELL_EKRESOURCE = static_cast<int32_t>(0x80010011),
    CELL_EISDIR = static_cast<int32_t>(0x80010012),
    CELL_ECANCELED = static_cast<int32_t>(0x80010013),
    CELL_EEXIST = static_cast<int32_t>(0x80010014),
    CELL_EISCONN = static_cast<int32_t>(0x80010015),
    CELL_ENOTCONN = static_cast<int32_t>(0x80010016),
    CELL_EBADF = static_cast<int32_t>(0x8001002A),
    CELL_EIO = static_cast<int32_t>(0x8001002B),
    /* refs/rpcs3/rpcs3/Emu/Cell/ErrorCodes.h:144. Used by sys_fs_read when a
     * save file is console-encrypted and this port cannot decrypt it.
     * sys_fs_chmod does NOT use it: the console never chmods and answers
     * CELL_OK (refs/.../lv2/sys_fs.cpp:3420-3478). */
    CELL_EACCES = static_cast<int32_t>(0x80010029),
    CELL_EMFILE = static_cast<int32_t>(0x8001002C),
    /* refs/rpcs3/rpcs3/Emu/Cell/ErrorCodes.h:149. Was 0x8001002F, which is
     * CELL_ENXIO (:150, "No such device or IO"): sys_fs_opendir answered a
     * file-is-not-a-directory failure with an I/O-device error. */
    CELL_ENOTDIR = static_cast<int32_t>(0x8001002E),
    /* refs/rpcs3/rpcs3/Emu/Cell/ErrorCodes.h:157. Was 0x8001003C, which is
     * CELL_ESDKVER (:163, "Incorrect version in sys_load_param"): sys_fs_rmdir
     * on a populated directory answered a sys_load_param error. */
    CELL_ENOTEMPTY = static_cast<int32_t>(0x80010036),
    /* refs/rpcs3/rpcs3/Emu/Cell/ErrorCodes.h:158. NOT 0x8001003D, which is
     * CELL_ENOLICDISC (:164) -- a different error entirely. The wrong value made
     * a "not supported" answer indistinguishable from a licence-disc problem, and
     * it disagreed with runtime/src/lv2/fs.cpp which already had 0x80010037.
     * tests/error_codes.cpp pins every code in this enum against RPCS3. */
    CELL_ENOTSUP = static_cast<int32_t>(0x80010037),
    /* refs/.../ErrorCodes.h:164. Only here so the test can prove it is NOT what
     * CELL_ENOTSUP means; nothing returns it yet. */
    CELL_ENOLICDISC = static_cast<int32_t>(0x8001003D),
};

using SyscallFn = int64_t (*)(ppu::Context& ctx, uint8_t* base);

struct SyscallReg {
    SyscallReg(uint32_t number, const char* name, SyscallFn fn);
};

/* Is there lifted code at this guest address? Used to tell an OPD from a bare
 * code pointer: a title supplies both, in different places.
 *
 * NOTE: this is keyed by function ENTRY. A return address inside a lifted
 * function answers false; use describe_address() or span_entry_at() when the
 * question is "is this PC inside code the lift produced". */
bool has_code_at(uint32_t addr);

/* The entry of the lifted function whose [first, last] instruction range
 * contains this address, or 0. The interval is what a PC in the middle of a
 * function needs. */
uint32_t span_entry_at(uint32_t addr);

/* A guest address rendered for a report: which image, which landmark label,
 * and which lifted function with the offset into it. Defined by the dispatch
 * table, because that is what knows the layout. */
std::string describe_address(uint32_t addr);

struct ThreadExit {
    uint64_t status;
};

struct ProcessExit {
    int32_t status;
};

const char* syscall_name(uint32_t number);

/* What the LV2 specification calls this number, whether or not it is
 * implemented. Null when the number is not in the table at all. */
const char* spec_name(uint32_t number);

/* Fed by the syscall dispatcher: one increment per syscall answer that is
 * CELL_ESRCH or CELL_EPERM, keyed by number and code. Defined in
 * runtime/src/lv2/lwmutex.cpp with the report that prints it. */
void syscall_error_note(uint32_t number, int32_t code);
void syscall_error_report(const char* where);

}

#define LV2_SYSCALL(num, name) \
    static int64_t name(ppu::Context& ctx, uint8_t* base); \
    static lv2::SyscallReg reg_##name(num, #name, name); \
    static int64_t name(ppu::Context& ctx, uint8_t* base)

#pragma once

#include "ppu/context.h"

#include <atomic>
#include <cstdint>
#include <string>

namespace hle {

using Fn = void (*)(ppu::Context& ctx, uint8_t* base);

struct Reg {
    Reg(const char* module, const char* name, Fn fn);
};

Fn find(const char* module, const char* name);

using Tap = void (*)(const uint64_t* args, uint64_t result);

struct TapReg {
    TapReg(const char* module, const char* name, Tap tap);
};

Tap find_tap(const char* module, const char* name);

struct ModuleOverride {
    ModuleOverride(const char* file, bool (*active)());
};

bool module_overridden(const std::string& file);

/* The last branch of the import dispatcher: no lifted export and no handler,
 * so nothing here can answer what the console answers. It answers CELL_ENOSYS,
 * names the import once per slot, and counts. The citations for both halves
 * are in runtime/src/hle_unresolved.cpp; this header only says the shape. */
int32_t unresolved_import(std::atomic<bool>& warned, const char* module, const char* name,
                          uint32_t nid, uint32_t lr, uint64_t arg3, uint64_t arg4);

/* Distinct imports that reached that branch -- the same number as the log's
 * "#n" ordinals, so a run and its log cannot disagree. */
uint32_t unresolved_import_count();

/* Why a module is absent, from the static table in runtime/src/hle_unresolved.cpp:
 * "libhttp.prx not loaded (LLE); 181 exports, the transport is in the PRX" for
 * cellHttp, and nullptr for a module the table does not know. This is a
 * diagnostic string, not a decision: the caller logs it and never branches on
 * it, and an unknown module is reported as unknown instead of guessed. */
const char* unresolved_reason(const char* module);

/* Called at process exit and in the status dump, like lv2::syscall_error_report
 * next to it: "0" is a measurement, silence is not. */
void unresolved_import_report(const char* where);

}

#define HLE_FUNC(module, name) \
    static void hle_##module##_##name(ppu::Context& ctx, uint8_t* base); \
    static hle::Reg hreg_##module##_##name(#module, #name, hle_##module##_##name); \
    static void hle_##module##_##name(ppu::Context& ctx, uint8_t* base)

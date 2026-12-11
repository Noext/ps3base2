#pragma once

/* Identity of the runtime binary, compiled in by the build that ships it.
 *
 * The string is "<runtime>[-dirty][+<port>[-dirty]]-<build date>", never empty:
 * a build made by hand gets "unversioned". It is the first line of gowa.log and
 * the OSD shows its compact form, so a binary can be named from a screenshot as
 * well as from its log.
 *
 * tools/gen_build_id.py produces the value from the runtime and port checkouts.
 * A caller passes it as -DPS3BASE_BUILD_ID="..." (or the CMake cache variable of
 * the same name); no game data is involved. */
#ifndef PS3BASE_BUILD_ID
#define PS3BASE_BUILD_ID "unversioned"
#endif

/* The export attribute is a Windows DLL concept. Under gcc/Clang on Linux the
 * symbol has to be visible in the executable, and a bare __declspec does not
 * even parse -- that was the first Linux build failure of this branch. */
#ifdef _WIN32
#define PS3BASE_BUILD_ID_EXPORT __declspec(dllexport)
#else
#define PS3BASE_BUILD_ID_EXPORT __attribute__((visibility("default")))
#endif

extern "C" PS3BASE_BUILD_ID_EXPORT const char* ps3base_build_id(void);

/* Compact form for the OSD: "ID " followed by the commit tokens in uppercase,
 * '+' before the port's, and '*' when either tree was dirty. The date stays in
 * the log; on screen the commit is what lets a screenshot name the binary. */
extern "C" PS3BASE_BUILD_ID_EXPORT const char* ps3base_build_id_osd(void);

/* The same compaction for an arbitrary identity, so the four dirty combinations
 * can be tested without rebuilding the runtime once per case. The port token is
 * kept when the runtime is dirty ("<runtime>-dirty+<port>-<date>"). Returns a
 * pointer to a thread-local buffer valid until the next call. */
extern "C" PS3BASE_BUILD_ID_EXPORT const char* ps3base_build_id_compact(const char* id);

/* Log the identity once, as early as possible. Called from main() before
 * anything else opens a log, so it is the first line of gowa.log. */
extern "C" void ps3base_log_build_id(void);

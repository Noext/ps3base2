#pragma once

/* Naming a host address, portably.
 *
 * Four call sites -- the crash reporter, codewatch's host-stack dump, the
 * dispatch probe and the usleep probe -- need to turn a return address into
 * something a human can follow. On POSIX that is dladdr(); on Windows there is
 * no dladdr, and the diagnostic must not silently degrade to an address nobody
 * can look up.
 *
 * The two forms:
 *   of(addr)             "name+0xoff" when a symbol is known, otherwise
 *                        module_offset(addr); "?" when nothing is known.
 *   module_offset(addr)  "module+0xoff", the form addr2line/llvm-symbolizer
 *                        wants. Always available on both platforms.
 *
 * Windows resolves only the module (GetModuleHandleExW + the file name), never
 * a symbol: dbghelp is a desktop component, it is not shipped inside an
 * application package, and a console build must not depend on it. The offset
 * plus the PDB is what a symboliser needs anyway.
 */
#include <string>

namespace symbols {

std::string of(const void* addr);
std::string module_offset(const void* addr);

}  // namespace symbols
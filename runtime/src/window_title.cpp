/* ps3base -- the window title.

 * The window used to carry the name of the fork's origin. Once a disc is
 * mounted the honest title is the disc's own: its TITLE from PARAM.SFO, which
 * is what the console would show. With no disc, the runtime's own name.
 */
#include "runtime/vfs.h"

#include <string>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

namespace ps3base {

std::string window_title()
{
    const std::string title = vfs::disc_sfo().str("TITLE");
    if (!title.empty()) return title;
    return "ps3base";
}

std::wstring window_title_w()
{
    const std::string t = window_title();
#ifdef _WIN32
    /* The SFO title is UTF-8. Widening byte by byte -- what this used to do --
     * turns every non-ASCII character into a different one, and the title is the
     * only place a player sees the disc's own name. */
    if (!t.empty()) {
        const int n = MultiByteToWideChar(CP_UTF8, 0, t.c_str(), static_cast<int>(t.size()), nullptr, 0);
        if (n > 0) {
            std::wstring w(static_cast<size_t>(n), L'\0');
            MultiByteToWideChar(CP_UTF8, 0, t.c_str(), static_cast<int>(t.size()), w.data(), n);
            return w;
        }
    }
    return std::wstring(t.begin(), t.end());
#else
    return std::wstring(t.begin(), t.end());
#endif
}

}  // namespace ps3base

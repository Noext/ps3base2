/* ps3base -- the God of War: Ascension identity.

 * Identity only: the image name and the title id. This file used to carry the
 * title's guest-address watchpoints and its SPU job natives; both were removed
 * because they are behaviour selected by the name of the game being booted,
 * which is exactly what the runtime must never do. A watchpoint is an operator
 * diagnostic (PS3BASE_GAME_HOOKS / the blackbox spec in hooks.cpp), and the
 * SPU job rewrites are lift artefacts switched on by PS3BASE_SPU_NATIVES.
 *
 * Compiled into every build that includes the game/ directory; nothing here is
 * gated on a macro, so a build cannot silently lose a title's identity.
 */
#include "runtime/game_profile.h"

namespace {

class GowaProfile final : public game::Profile {
public:
    const char* name() const override { return "gowa"; }
};

GowaProfile g_profile;
game::Registrar g_registrar(&g_profile);

}  // namespace

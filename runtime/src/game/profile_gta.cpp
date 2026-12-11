/* ps3base -- GTA identity (image name only).
 *
 * L entree UWP force PS3BASE_PROFILE=gta ; ce fichier enregistre le nom pour
 * que le journal prouve le profil choisi et pour que main.cpp trouve l'image
 * "gta" du manifeste. Identite pure : aucun hook, aucune native SPU, aucun
 * self_path, aucun comportement.
 *
 * Compiled unconditionally: the guard it used to carry (PS3BASE_PROFILE_GTA)
 * existed to keep the registry at exactly one entry, because main.cpp used to
 * treat "one profile" as "this build's game". That heuristic is gone --
 * the boot names its image -- so a build may carry every identity at once, and
 * nothing about a boot depends on which files were compiled in.
 */
#include "runtime/game_profile.h"

namespace {

class GtaProfile final : public game::Profile {
public:
    const char* name() const override { return "gta"; }
};

GtaProfile g_profile;
game::Registrar g_registrar(&g_profile);

}  // namespace

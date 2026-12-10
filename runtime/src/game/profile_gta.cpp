/* ps3base -- profil GTA (empty profile named gta).
 *
 * L entry UWP force PS3BASE_PROFILE=gta, mais aucun Registrar ne portait ce
 * nom jusqu ici : find(gta) retombait sur le profil vide (console '(none)').
 * Ce profil enregistre le nom pour que le journal prouve le profil choisi.
 * Il ne change aucun comportement : ni hook, ni natives SPU, ni self_path.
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

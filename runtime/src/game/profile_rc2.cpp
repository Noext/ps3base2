/* ps3base -- Ratchet & Clank 2 identity (image name only).
 *
 * L entree UWP force PS3BASE_PROFILE=rc2 ; ce fichier enregistre le nom pour
 * que main.cpp trouve l'image "rc2" du manifeste. Identite pure : aucun hook,
 * aucune native SPU, aucun self_path, aucun comportement. Le port est servi
 * par le runtime generique, exactement comme n'importe quel titre.
 */
#include "runtime/game_profile.h"

namespace {

class Rc2Profile final : public game::Profile {
public:
    const char* name() const override { return "rc2"; }
};

Rc2Profile g_profile;
game::Registrar g_registrar(&g_profile);

}  // namespace

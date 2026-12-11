/* ps3base -- SSX identity (image name only).
 *
 * L entree UWP force PS3BASE_PROFILE=ssx ; ce fichier enregistre le nom pour
 * que main.cpp trouve l'image "ssx" du manifeste. Identite pure : aucun hook,
 * aucune native SPU, aucun self_path, aucun comportement. Le port est servi
 * par le runtime generique, exactement comme n'importe quel titre.
 */
#include "runtime/game_profile.h"

namespace {

class SsxProfile final : public game::Profile {
public:
    const char* name() const override { return "ssx"; }
};

SsxProfile g_profile;
game::Registrar g_registrar(&g_profile);

}  // namespace

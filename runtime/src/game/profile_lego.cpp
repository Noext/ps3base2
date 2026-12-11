/* ps3base -- LEGO Marvel's Avengers identity (image name only).
 *
 * Meme role que profile_gta.cpp : enregistrer le nom du profil pour que
 * main.cpp trouve l'image "lego" du manifeste. Identite pure : aucun hook,
 * aucune native SPU, aucun self_path, aucune variable de reglage -- LEGO est
 * servi par le runtime generique, exactement comme n'importe quel titre.
 */
#include "runtime/game_profile.h"

namespace {

class LegoProfile final : public game::Profile {
public:
    const char* name() const override { return "lego"; }
};

LegoProfile g_profile;
game::Registrar g_registrar(&g_profile);

}  // namespace

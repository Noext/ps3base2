/* ps3base -- profil LEGO (profil vide nomme lego).
 *
 * Meme role que profile_gta.cpp : enregistrer le nom du profil pour que
 * main.cpp choisisse l'image "lego" du manifeste au lieu de retourner 1 avant
 * liblv2. Aucun hook, aucune native SPU, aucun self_path : LEGO est servi par
 * le runtime generique.
 */
#include "runtime/game_profile.h"

#ifdef PS3BASE_PROFILE_LEGO

namespace {

class LegoProfile final : public game::Profile {
public:
    const char* name() const override { return "lego"; }
};

LegoProfile g_profile;
game::Registrar g_registrar(&g_profile);

}  // namespace

#endif  // PS3BASE_PROFILE_LEGO

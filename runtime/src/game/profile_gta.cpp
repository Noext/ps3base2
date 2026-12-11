/* ps3base -- profil GTA (empty profile named gta).
 *
 * L entry UWP force PS3BASE_PROFILE=gta, mais aucun Registrar ne portait ce
 * nom jusqu ici : find(gta) retombait sur le profil vide (console '(none)').
 * Ce profil enregistre le nom pour que le journal prouve le profil choisi.
 * Il ne change aucun comportement : ni hook, ni natives SPU, ni self_path.
 *
 * Compile seulement quand PS3BASE_PROFILE_GTA est defini, comme profile_gowa.cpp.
 * Sans cette garde le registre contient exactement un profil sur *tous* les
 * builds ; main.cpp prend alors « un seul profil => c'est le sien », choisit
 * gta, et `loader::find_image("gta")` echoue sur toute autre image : le titre
 * sort en return 1 avant de charger liblv2. Mesure du 2026-12-11, cf.
 * docs/unification/02-doublons.md section 4.
 *
 * La macro est posee par le seul build qui est GTA : la cible UWP
 * (CMakeLists.txt, PS3BASE_BUILD_UWP_DLL).
 */
#include "runtime/game_profile.h"

#ifdef PS3BASE_PROFILE_GTA

namespace {

class GtaProfile final : public game::Profile {
public:
    const char* name() const override { return "gta"; }
};

GtaProfile g_profile;
game::Registrar g_registrar(&g_profile);

}  // namespace

#endif  // PS3BASE_PROFILE_GTA

# FPS30-SCOPE — portée du défaut `30` (13/12)

**Le changement n'existe pas dans l'arbre.** `runtime/src/settings.cpp:71` vaut
`Kind::Choice, "1"` sur `discovery-split-interior` comme dans le worktree
`unifie` (`lego/unifie-port-1212`) : `git log -S` ne trouve aucun commit portant
le défaut à `"30"`, et le seul diff local du fichier est `const std::string&` →
`const std::string` dans `apply_env`, sans effet. Le build `fps30-1740` ne tient
donc pas son 30 de là.

**Portée s'il existait.** `apply_env()` (`settings.cpp:168-185`, appelé
`main.cpp:242`) boucle sur `options()` sans regarder le profil : la variable est
écrite pour gta, lego, rc2, ssx. `settings.ini` est **global**
(`user/settings.ini`, l.98, clés `section.key`), pas par titre ; le profil est
choisi après (`main.cpp:306`), donc une condition sur `game::current()` y lirait
le profil vide.

**LEGO/unifie.** Hériterait de 30 : en UWP l'ini est absent (installation en
lecture seule) et le défaut seul décide ; LEGO à 60 tomberait à 30, timestep
coupé (`fps_unlock.cpp:205`).

**Propre.** Rien dans `settings.cpp` : `check_no_game_conditions.py` (worktree
unifie) refuse un nom de jeu dans `runtime/src`. Test : `GOWA_FPS_UNLOCK=30` à
l'exécution (`apply_env` le préserve, l.172). Livraison : ini semé par
`package.sh` si `PACK_PROFILE=gta`. `30` est dans la liste, `atof` → 30.

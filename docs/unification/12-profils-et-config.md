# Profils et configuration — identité, pas comportement

Aujourd'hui `game::Profile` porte hooks, natives SPU et `self_path()`
(`runtime/include/runtime/game_profile.h`) : identité et comportement mêlés.

## 1. La règle

Un profil ne dit **que** quel titre on charge : ni hook, ni native, ni sonde `getenv`, ni réglage de confort. Le code commun — `runtime/src/` hors `runtime/src/game/` — ne nomme aucun jeu et n'écrit jamais `if (game == ...)` ni `if (title_id == ...)`. Un comportement va dans les données générées indexées par empreinte (§4) ; un réglage va dans `settings` (§3).

## 2. L'identité

Quatre champs, rien d'autre :

- **image** : entrée du manifeste portant `Profile::name()` — `recomp/images.json`, `recomp/images-<titre>.json`, choisie en `runtime/src/main.cpp:332-334` ;
- **title id** : `TITLE_ID` du `PARAM.SFO` disc ou patch — `runtime/src/vfs.cpp:108-112`, `main.cpp:357-360` ;
- **eboot** : chemin invité passé en `argv[0]` — `main.cpp:361-367` ;
- **data root** : `game.data_root`/`disc_dir`/`patch_dir` — `runtime/src/settings.cpp:62-64`, montés par `vfs.cpp:74-105`.

Après migration : `name()`, `title_id()`, `eboot()`, `roots()`. `address_hooks()`, `install_spu_natives()`, `install_ppu_shims()` disparaissent.

## 3. La configuration commune

Globale, jamais par jeu : table `settings::options()` (`runtime/src/settings.cpp:61-89`), persistée en `user/settings.ini`.

- compteur FPS : `graphics.show_fps` (`GOWA_FPS_OSD`, ligne 73) ;
- niveau de log : `advanced.log_level` (`GOWA_LOG`, ligne 87) ;
- plein écran : `graphics.fullscreen` (`GOWA_FULLSCREEN`, ligne 70).

Mêmes états par hotkey : F11 / Alt+Entrée (`runtime/src/gpu/presenter.cpp:838`), bascule FPS `gpu::overlay::fps_toggle()` (`runtime/src/gpu/overlay.h`). Sous UWP, `LocalState` n'est qu'un autre moyen d'écrire ces options (`runtime/src/platform/uwp_entry.cpp:395-410`).

## 4. Le comportement

Donnée indexée par empreinte, produite par le lift, jamais typée par titre :

- patches PPU : `recomp/patches.json`, clé `PPU-<sha1>` de `tools/ppu_hash.py` ; le runtime vérifie l'empreinte avant d'écrire (`runtime/src/hooks.cpp:653-680`) ;
- natives SPU : `sig_hash`/`sig_words` (`runtime/src/spu/hle.cpp:53`), enregistrés en `runtime/src/spu/hle_builtin.cpp:114` depuis `tools/spu_scan.py` ;
- hooks de site : drapeau émis par `recomp/ppu/codegen.py`, testé à l'entrée de fonction (`docs/dev/inline-hooks.md`) ; un site se nomme par adresse + hash.

Cible : le lift écrit `out/<titre>/hooks.json` et `out/<titre>/spu.json`, le profil ne fait que les localiser ; une empreinte fausse refuse et le log dit pourquoi (jamais de faux succès).

## 5. Ordre de migration

1. Geler l'interface : ajouter `title_id()`/`eboot()`/`roots()`, garder les virtuelles en no-op déprécié.
2. Sortir les adresses et natives de `runtime/src/game/profile_gowa.cpp` vers les fichiers générés, vérifiés par hash.
3. Supprimer les virtuelles de `game_profile.h` ; `profile_gowa/gta/lego.cpp` deviennent des littéraux d'identité.
4. Absorber les réglages restants dans `settings::options()` et retirer les constantes de jeu du code commun (ex. `runtime/src/vfs.cpp:103`, `bces01741` codé en dur).
5. Ajouter le test (§6), puis réintégrer les branches une par une, rebasées.

## 6. Le test qui l'applique

`tests/no_game_names.py`, déclaré `add_test(NAME no_game_names ...)` dans `CMakeLists.txt`, sur le modèle de `tests/check_hle_guard_budget.py` : occurrences épinglées dans `tests/no_game_names.allow`, le compte ne peut que baisser. Il vérifie :

- `runtime/src/game/profile_*.cpp` : ni `getenv(`, ni littéral `0x`, ni hook ;
- `runtime/include/runtime/game_profile.h` : aucune méthode de comportement ;
- aucun nom de titre hors `runtime/src/game/` hors liste autorisée.

Vérifié en ajoutant `if (std::string(game) == "gta")` dans `main.cpp` : le test échoue avec le fichier et la ligne.

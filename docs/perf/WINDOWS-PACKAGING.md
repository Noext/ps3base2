# Packaging Windows — GTA San Andreas (BLES02219)

Mesures du 2026-12-13 (lecture seule, aucun run). Cible CMake `ps3base`,
`OUTPUT_NAME ps3base` → **`ps3base.exe`**.

Lancement : `cd <racine>` puis `ps3base.exe --no-launcher`. Le dossier courant
est la racine de données : le loader résout les images en `./bin/…` et
`./out-gta/gen/reloc/…` (`g_root = "."`, `GOWA_ROOT` la déplace). Sans
`--no-launcher`, poser `[launcher] show_at_start = 0` : la fenêtre ImGui
s'ouvre sinon et n'accepte une racine que si `bin/` **et** `fw/` existent.

Config : `user/settings.ini` **à côté de l'exe** (`<exe_dir>/user/`), pas dans
le cwd ; les variables d'env priment. Clés utiles : `[game] disc_dir`,
`flash_dir`. Piège vérifié : `data_root`/`PS3BASE_ROOT` n'est jamais appliqué
au loader — seul `GOWA_ROOT` ou le cwd compte. `images.json` n'est **pas** lu
au démarrage (entrée de lift uniquement, comme `fw/` et `seeds/`).

Écritures attendues dans le cwd (dossier inscriptible obligatoire) :
`gowa.log`, `shader_cache/`. `vfs/` est créé s'il manque. `vulkan-1.dll`
(fourni par le pilote GPU) est requis.

| Élément | Chemin (rel. racine) | Octets | Requis |
|---|---|---|---|
| exe | `ps3base.exe` | 353 597 008 (réf. Linux) | oui |
| ELF du jeu | `bin/gta/EBOOT.elf` | 8 111 224 | oui |
| 8 LLE | `out-gta/gen/reloc/*.elf` | 1 151 021 | oui |
| disque | `disc/PS3_GAME` | 2 220 185 107 | oui |
| vfs | `vfs/` | 0 (auto-créé) | dossier |
| dev_flash | `rpcs3/dev_flash` | 195 070 119 | non |
| fw | `fw/` | 11 627 364 | non (launcher) |
| saves | `vfs/…/savedata` | 25 533 030 | non |
| MAJ disque | `disc/PS3_UPDATE` | 268 435 456 | non |
| EBOOT.BIN | `bin/gta/EBOOT.BIN` | 8 113 656 | non |
| LLE en trop | `out-gta/reloc/*.elf` | 324 936 | non |

Total minimal : **2 583 044 360 o ≈ 2,58 Go** (2,41 Gio). Avec dev_flash, fw et
saves : 2 815 274 873 o ≈ 2,82 Go.

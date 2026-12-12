# Variante V1 — pré-création des pipelines au chargement (`perf/precreate`)

Base `76ae9448` (= c36ba73b) + commits `b5ec04d4`, `bd0c6b3d`, `762dea7c`
(dernier = correctifs PRECREATE-REVIEW).

## Paquet de test

- **Artefact** : `precreate-1711c.dll` — profil `gta`/BLES02219, wgpu,
  cible `ps3base_uwp` (mingw64, Harbor), strippée.
- **Taille** : 64 490 496 octets.
- **md5** : `fad0237de1817e22859bb71993954c36`
- **Id runtime** : `precreate-1711c` (requis « tout sauf unversioned » ;
  lu par `strings` et par `dll-preflight.py`).
- **PE Time/Date** : `Sat Dec 12 18:13:58 2026`, CheckSum `03d8c180`.
- **Copie flux** : `/root/Dev/ps3/artifacts/xbox/precreate-1711c.dll`
  (md5 relu identique après transfert).
- **Lien repo_serve** : `http://192.168.101.249:3010/api/v1/transfer?sandbox=sbx_ralivgr47k&path=%2Fworkspace%2Fprecreate-1711c.dll&expires=1797101043325&token=SBRCqsl7fRf0dMCdQz1X5Gt-HesaUYer6CU2a3B-HPg`
  (lien signé, expire ; la copie flux fait foi).
- **Rebuild propre** : bac NEUF `precreate-uwp-c`, dossier `build-fresh` neuf
  (aucun CMakeCache réutilisé), defines vérifiés (`-DPS3BASE_BUILD_ID=
  "precreate-1711c"`, `PS3BASE_HAVE_WGPU=1`; sanitizers seulement sur la
  cible test `commit_if_merge`, pas sur `ps3base_uwp`).
- `precreate-1711` (id `unversioned`) refusée ; `precreate-1711b` crashée au
  démarrage en session (log 48 o, id seul) — suspect cache CMake périmé,
  d’où ce rebuild propre.

## Préflight (requis avant session)

`python3 /root/Dev/ps3/dll-preflight.py precreate-1711c.dll` →
**VERDICT: OK** (sortie complète : `precreate-1711c-preflight.txt` à côté
de la DLL). Contrôles : delta PE = 0, `ps3base_uwp_main` exporté,
`wgpu_native.dll` 51 fonctions (≥40 requis), id `precreate-1711c` lu dans
le binaire, `bin/gta/EBOOT.elf` + `BLES02219` présents.

## Diff imports/exports vs référence c36ba73b

Exports **identiques** (6/6 : `ps3base_build_id*`, `ps3base_uwp_main`,
`ps3base_uwp_gpu_preinit`, `ps3base_uwp_read_frame`).
Imports : même jeu de DLL sauf `libwinpthread-1.dll` (11 fonc., présent
dans la réf, absent ici — notre build lie `-static` pour winpthread,
voir `cmake/toolchain-mingw64.cmake`). Écarts internes expliqués :
KERNEL32 +10 (sommeil/condition/TLS ajoutés par `poll_wait.h` et les
chemins fichiers), libstdc++ +1 (`this_thread::sleep_for`), msvcrt −1
(`rename` remplacé par `filesystem::rename`). Aucune DLL MinGW ajoutée ;
`wgpu_native.dll` 51 fonctions des deux côtés.

## Ce qui change

1. **Écriture du plan réparée** : `std::filesystem::rename` (+ repli
   remove/retry) remplace le `std::rename` CRT qui refusait d’écraser
   `wgpu-pipeplan.bin` sur Windows → plan gelé ; `create_directories`
   (`shader_cache/`) + journalisation des échecs.
2. **Pré-création au chargement** : `precreate_at_load()` en fin d’`init()`
   rejoue `pipeline_for` pour chaque clé complète du plan (mots persistés
   par hash programme dans `wgpu-words.bin`), bornée à
   `PS3BASE_PRECREATE_BUDGET_MS` (déf. 2000 ms) — reste on-demand journalisé.
   Kill-switch `PS3BASE_PRECREATE=0`. Snapshot du plan avant la boucle
   (invalidation `pipeplan_add` évitée, PRECREATE-REVIEW #1).
3. `poll_wait.h` repris de `1013d032`/base76 (provenance notée dans
   l’en-tête) : requis par les fichiers gpu de `76ae9448`, absent de la base.

Aucun changement de rendu : mêmes pipelines, créés plus tôt.

## Ce qu’on doit voir (2ᵉ lancement, mots + plan persistés)

- Boot : `precreate: N pipelines created at load, … deferred by budget (2000 ms; on demand)`
- `created` plat dès le menu ; `SLOWCREATE pipeline` absent en marche.
- 0 dump corrélé aux draws longs ; histogramme frames dégradé uniquement
  par les clés non encore vues (on-demand).
- Premier lancement : rien à pré-créer, le plan et les mots se remplissent.

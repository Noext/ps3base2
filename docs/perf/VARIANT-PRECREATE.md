# Variante V1 — pré-création des pipelines au chargement (`perf/precreate`)

Base `76ae9448` (= c36ba73b) + commits `b5ec04d4`, `bd0c6b3d`, `762dea7c`
(dernier = correctifs PRECREATE-REVIEW).

## Paquet de test

- **Artefact** : `precreate-1711b.dll` — profil `gta`/BLES02219, wgpu,
  cible `ps3base_uwp` (mingw64, Harbor), strippée.
- **Taille** : 64 490 496 octets.
- **md5** : `860faed60a17e2ea7d790dfadcbdf243`
- **Id runtime** : `precreate-1711b` (requis « tout sauf unversioned » ;
  `-DPS3BASE_BUILD_ID=precreate-1711b` au configure, vérifié par `strings`).
- **Build-id** (PE Time/Date) : `Sat Dec 12 17:27:51 2026`, CheckSum `03d8eb81`.
- **Copie flux** : `/root/Dev/ps3/artifacts/xbox/precreate-1711b.dll`
  (md5 relu identique après transfert).
- **Lien repo_serve** : `http://192.168.101.249:3010/api/v1/transfer?sandbox=sbx_g4mlz7btey&path=%2Fworkspace%2Fprecreate-1711b.dll&expires=1797098276496&token=eSNRYPMdBX9MNSpeh3-oY_saxpLG3FsQ0k2GIkVte-A`
  (lien signé, expire ; la copie flux fait foi).
- `precreate-1711` (md5 `d0d6743e…`) refusée par la session : id `unversioned`.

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

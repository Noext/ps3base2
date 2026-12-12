# Variante V1 — pré-création des pipelines au chargement (`perf/precreate`)

Base `76ae9448` (= c36ba73b) + commits `b5ec04d4`, `bd0c6b3d`, `762dea7c`
(dernier = correctifs PRECREATE-REVIEW).

## Paquet de test

- **Artefact** : `precreate-1711.dll` — profil `gta`/BLES02219, wgpu,
  cible `ps3base_uwp` (mingw64, Harbor), strippée.
- **Taille** : 64 490 496 octets.
- **md5** : `d0d6743e1b542c893aa8d796130e7efe`
- **Build-id** (PE Time/Date) : `Sat Dec 12 17:11:50 2026`, CheckSum `03d8c532`.
- **Copie flux** : `/root/Dev/ps3/artifacts/xbox/precreate-1711.dll`
  (md5 relu identique après transfert).
- **Lien repo_serve** : `http://192.168.101.249:3010/api/v1/transfer?sandbox=sbx_g4mlz7btey&path=%2Fworkspace%2Fprecreate-1711.dll&expires=1797097316123&token=UEWmsTY-TGzsfU-qWYlTOIKReqvlSKvwDUx5gpIMoes`
  (lien signé, expire ; la copie flux fait foi).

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

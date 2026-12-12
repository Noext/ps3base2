# Variante V1 — pré-création des pipelines au chargement (`perf/precreate`)

Base `76ae9448` (= c36ba73b) + commits `b5ec04d4`, `bd0c6b3d`, `762dea7c`
(dernier = correctifs PRECREATE-REVIEW).

## Paquet de test

- **Artefact** : `precreate-1711d.dll` — profil `gta`/BLES02219, wgpu,
  cible `ps3base_uwp` (mingw64 **posix**, Harbor `unif-uwp-xl`), strippée.
- **Taille** : 63 588 864 octets (flipdecouple-1656 : 63 582 720, +6 144).
- **md5** : `e1e2d7680966483fb318ad24f877b9f1`
- **Id runtime** : `precreate-1711d` (lu par `strings` et `dll-preflight.py`).
- **PE Time/Date** : `Sat Dec 12 19:28:41 2026`, CheckSum `03cb0afd`.
- **Sections** : `.text 0x39e1180` (flipdecouple-1656 : `0x39dfa80`,
  +0x1700 = coût du seul levier) ; `.data 0x57c0`, `.rdata 0x16e800`.
- **Dépôt NAS** : `//192.168.100.100/xbox-dev/_candidates/gta/precreate-1711d.dll(.json)` ;
  copie locale `/root/Dev/ps3/artifacts/xbox/precreate-1711d.dll` (md5 identique).
- **Recette** (celle de flipdecouple-1656) : arbre **vierge** `76ae9448`
  (`git archive`, aucun dépôt) + **seul patch** `wgpu_backend.cpp`
  (`git apply` vérifié) ; `poll_wait.h` build-local depuis
  `/workspace/probe-src/` (md5 `d213cbd5ed18a964b744462d52d482e3`, non
  committé) ; `out-gta` + wgpu-native copiés comme la recette ; bac
  `unif-uwp-xl`, `rm -rf build`, cmake 3.31.6, ninja 1.12.1,
  **mingw 14-posix**, `RelWithDebInfo`, `-DPS3BASE_EXPORT_GATE=OFF`,
  `-j8`, `strip --strip-all`. Aucun run, console non touchée.
- `precreate-1711` (id `unversioned`) refusée ; `precreate-1711b`/`1711c`
  crashées au boot (builds **win32** / cache contaminé) — remplacées par
  ce rebuild posix sur arbre vierge.

## Préflight (requis avant session)

`python3 /root/Dev/ps3/dll-preflight.py precreate-1711d.dll` →
**VERDICT: OK** (sortie : `precreate-1711d-preflight.txt` à côté de la
DLL). Modèle MinGW **posix** détecté, ensemble DLL 12/12 OK,
`ps3base_uwp_main` exporté, `wgpu_native.dll` 51 fonc., id présent,
`bin/gta/EBOOT.elf` + `BLES02219` présents, delta PE = 0.

## Diff imports/exports vs référence c36ba73b

Exports **identiques** à la référence (6/6). Imports : **12 DLL des deux
côtés**, 10 identiques fonction par fonction vs `c36ba73b`. Deux écarts :
- `libstdc++-6.dll` (161 = 161) : `_M_replace`/`_M_append` (char) à la
  place de `resize` (char/wchar), internes `std::string` — **identiques à
  `flipdecouple-1656`**, donc artefact de la recette posix, pas du levier ;
- `msvcrt.dll` 89 → 88 : `rename` retiré (`std::rename` →
  `std::filesystem::rename`) — **le seul delta imputable au levier**.
Vs `flipdecouple-1656` (qui démarre) : mêmes comptes partout sauf ce
`rename`. `IMPORTS_IDENTICAL` vs `c36ba73b` au sens strict = **False**
(les deux écarts ci-dessus, expliqués).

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

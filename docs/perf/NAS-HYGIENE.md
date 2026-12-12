# NAS-HYGIENE — `_candidates/gta/` (partage `xbox-dev`, 12/12, flux `smbclient`)

37 DLL, 36 JSON, 5 tgz, 2 préflight `.txt`. Aucun run, aucune suppression.
md5 NAS relu en flux (`smbclient -Tc - | tar -xOf - | md5sum`) pour les
réparées ; les autres md5 viennent des JSON lus octet pour octet (tous
valides, aucun vide). Verdicts éditoriaux : `NAS-AUDIT.md` (ne pas dupliquer).

## Réparées depuis le NAS-AUDIT (déjà redéposées par leurs bacs, vérifiées)

| fichier | avant | bac source | md5 bac = md5 NAS flux = md5 JSON |
|---|---|---|---|
| `async-20261212.dll` (63 584 768 o) + `.json` | 0 o, sans JSON | `asyncpipe-posix-2xxx` `/workspace/async-20261212.dll` | `b188c1f6…652` ✔ |
| `ringsize-2144.dll` (63 578 624 o) + `.json` | 16 777 216 o tronquée | `gta-ringsize-2144` `/workspace/ringsize/ps3base_uwp-ringsize-2144.dll` | `106ab596…00d5` ✔ |
| `ppuprio-20261212.dll` (63 579 136 o) + `.json` | absent (nouveau dépôt) | `ppuprio-posix-2xxx` `/workspace/ppuprio-20261212.dll` | `d27e9798…ea` ✔ |

Commit/levier identiques aux anciens suspects (`698af0d8` asyncpipe,
`e458dfb0` ppuprio) ; seul le build-id court (≤16 car.) corrige le faux
« unversioned » de `dll-preflight.py`. Aucune redeposition n'a été refaite :
le NAS était déjà conforme aux bacs. ⚠ second `asyncpipe-20261212.dll`
dans le bac `asyncpipe-posix-2xxx` (md5 `931bd753…`) ≠ NAS — ne pas déposer.

Nouveaux depuis le NAS-AUDIT (non jugés) : `frames-timeline-2050.dll`
(63 591 936 o, `a30f2e6c`, probe sessionframes, pas un levier).

## Valides (conformes, tailles 63,5–68,6 Mo, 0 o absent)

witness-1950, statememo-2023, pollless-2120, clearless-2011, chunkbudget-2056,
texbatch-2050, pollonce-2110, earlypresent-2040, sublock-2140, texbudget-2145,
ringbatch-2137, submitbatch2-2126, texmemo2-2134, vslots2-2156, fifoaffinity-1918,
putspin-2015, texthreads-1919, procprio-2117 (+9 ci-dessus) = 27 candidates
complètes. Seul `vtxcache2-1839.dll` (64 439 808 o) n'a toujours pas de JSON :
md5 connu par PREFLIGHT-ABI (`57268e84…`), pas par le NAS.

## À supprimer (proposition — rien supprimé, décision opérateur)

| fichier | raison |
|---|---|
| `asyncpipe-1931.dll` + `.json`, `asyncpipe-posix-2043.dll` + `.json` | doublons du levier asyncpipe, remplacés par `async-20261212` (build-id lu) ; 2043 lu « unversioned » |
| `ppuprio-posix-2041.dll` + `.json` + `-preflight.txt` | doublon ppuprio remplacé par `ppuprio-20261212` ; lu « unversioned » |
| `e458dfb0-2026-12-12.dll` + `.json` | modèle win32, crash boot prouvé (même commit que ppuprio) |
| `texthreads-1811.dll` + `.json` | win32, crash boot prouvé ; doublon posix `texthreads-1919` conservé |
| `pollless-1927.dll` + `.json`, `pollless-probe-2009.dll` + `.json` | remplacés par `pollless-2120` ; probe lue « unversioned », à confirmer avant tout test |
| `precreate-probe-2021.dll` + `.json`, `precreate-1711d.dll` + `.json` | paire remplacée, aucun préflight complet déposé |
| `chunk800-1807`, `chunk1600-1812`, `chunk0-2050` (dll+json) | famille chunk déjà jugée/rejetée, prédite pire |
| `vtxoffload-1916` + `interleave-1720`, `vtxcache2-1839.dll` | paire vertex doublon rejetée ; vtxcache2 sans JSON, déjà jugée |
| `out-gta-unifone.tgz` (10 351 300 o) | octet pour octet identique à `guestprio-out-gta.tgz` (md5 flux `9de3229f…`, vérifié) |

Hors périmètre (conserver) : tgz `wgpu-native-unifone`, `guestprio-wgpu`,
`guestprio-out-gta`, `clearless-tree` ; `procprio-2117-preflight.txt`.
Règle : un seul fichier par levier, jamais de doublon `.tgz`.

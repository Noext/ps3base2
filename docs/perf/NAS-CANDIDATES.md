# NAS — candidates GTA (12/12, lecture seule, aucun run)

`_candidates/gta/` : 20 DLL, 19 JSON lus en flux, base `76ae9448`.
Verdicts : `chunk800`/`interleave` rejetés (BA −4 %, warm-up non
exclu), `pollless` indécis, `vtxcache2` neutre, `witness` OK.
Anomalies : `vtxcache2-1839` sans JSON ; `precreate-1711d` sans
commit ; `precreate-probe` préflight « strings » seul ; `pollless`
non strippée. \* build-id « unversioned » ; **win32** = crash prouvé.

| build-id | md5 | taille | commit | levier | préflight | verdict |
|---|---|---|---|---|---|---|
| witness-1950 | 078a9bb5 | 63,58 Mo | 76ae9448 | témoin | OK posix | OK, contrôle A/A |
| asyncpipe-1931 | 32e5ba46 | 63,58 Mo | 698af0d8 | pipelines async | OK posix | doublon de 2043 |
| asyncpipe-posix-2043 | 1b8589ed | 63,58 Mo | 698af0d8 | pipelines async | OK posix* | non testé, conditionnel |
| chunk0-2050 | a7711871 | 63,58 Mo | 1db0c3f7 | chunk 400→0 | OK posix | prédit négatif |
| chunk1600-1812 | d806128d | 63,58 Mo | b4d4af04 | chunk 400→1600 | OK posix | prédit pire que 800 |
| chunk800-1807 | 1ca387d1 | 63,58 Mo | 668ebdee | chunk 400→800 | OK posix | **rejeté** |
| chunkbudget-2056 | ed7c509e | 63,58 Mo | 3e0abdce | flush budget temps | OK posix | non testé |
| e458dfb0-2026-12-12 | 64877ba5 | 64,48 Mo | e458dfb0 | ppuprio | OK* **win32** | crash boot |
| fifoaffinity-1918 | e1b2c015 | 63,58 Mo | a5544817 | affinité FIFO | OK posix | non testé |
| interleave-1720 | 5edcf7f7 | 63,59 Mo | ee4fc5e1 | cache vertices | OK posix | rejeté provisoire |
| pollless-1927 | 3646bdb0 | 68,60 Mo | 9487ca86 | polls wgpu | OK posix | indécis |
| ppuprio-posix-2041 | 80b0b453 | 63,58 Mo | e458dfb0 | ppuprio | OK posix* | non testé, reporté |
| precreate-1711d | e1e2d768 | 63,59 Mo | — | pré-création | OK posix | remplacée par probe |
| precreate-probe-2021 | 3395c736 | 63,60 Mo | cbca494d | pré-création + sonde | strings seul | S1 |
| putspin-2015 | 53f762bc | 63,58 Mo | cf110be0 | spin put FIFO | OK posix | non testé (S4) |
| statememo-2023 | bec0359f | 63,58 Mo | c193a295 | mémo état/draw | OK posix | non testé (S2) |
| texthreads-1811 | fdb55195 | 63,62 Mo | 9295fdd7 | threads texture | OK* **win32** | crash boot |
| texthreads-1919 | c4aa47fc | 63,58 Mo | 72c8ab69 | threads texture | OK posix | réfuté |
| vtxcache2-1839 | inconnu | 64,44 Mo | — | cache vertex | — | neutre |
| vtxoffload-1916 | 17e72927 | 63,58 Mo | f3692a4c | vertex // pool | OK posix | doublon `interleave` |

## Doublons / win32

`asyncpipe-1931`=2043 (`698af0d8`) → garder 2043.
`e458dfb0-2026-12-12` (**win32**) = `ppuprio-posix-2041` (`e458dfb0`)
→ garder posix-2041. `texthreads-1811` (**win32**) → 1919, les deux
à retirer (réfuté). `precreate-1711d` remplacée par la probe.
Vertices : `interleave`/`vtxoffload`, un seul. Chunk : seul
`chunkbudget-2056` reste viable.

## Garder / supprimer (rien supprimé)

Garder (1/levier) : `witness-1950`, `precreate-probe-2021`,
`statememo-2023`, `pollless-1927`, `putspin-2015`, `interleave-1720`
(jusqu'au A/A), `fifoaffinity-1918`, `asyncpipe-posix-2043`
(conditionnel), `chunkbudget-2056`, `ppuprio-posix-2041` (reporté).
Supprimer : `asyncpipe-1931`, `chunk0-2050`, `chunk1600-1812`,
`chunk800-1807`, `e458dfb0-2026-12-12`, `texthreads-1811/1919`,
`precreate-1711d`, `vtxcache2-1839`, `vtxoffload-1916`.

## Ordre de sessions

0. **A/A d'abord** : `witness-1950` vs `c36ba73b` (ABBA,
draws/flip ≤ 10 %) — les BA −4 % sont contaminés.
1. `precreate-probe-2021` (préflight complet d'abord) ;
2. `statememo-2023` ; 3. `pollless-1927` ;
4. `putspin-2015` ; 5. `interleave-1720` (retest si A/A invalide le BA) ;
6. `fifoaffinity-1918` ; 7. `chunkbudget-2056` ;
puis conditionnels `asyncpipe-posix-2043`, `ppuprio-posix-2041`.

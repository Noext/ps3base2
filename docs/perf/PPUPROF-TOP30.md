# PPUPROF-TOP30 — où va le temps du `MainThread`

**Source.** `ppuprof-1903`, `run-1797197770149036542-384897`,
`/tmp/opencode/logs/pp-273.log` : 6 relevés `samples=` (60 k → 360 k). Dernier =
`samples=360045`, `inv_pure=95,3 %`, `syscall=4,7 %` ; le relevé 120 k donnait
86,1 / 13,9. « max » = max des 6 fenêtres. 1 % = 0,40 ms.

**Cumuls (dernier relevé).** top 1 = 7,0 % (2,8 ms) ; top 3 = 17,0 %
(6,8 ms) ; top 10 = 28,5 % (11,4 ms) ; top 30 = 46,1 % (18,4 ms). Syscall
4,7 % : 95,3 % du temps est du PPU pur, nommés 46,1 ; traîne 49,2
(< 0,7 %/fonction).

**Familles.** Attente : `0x1b000` = `syscall 141` (usleep 1100 µs) + `43`
(yield) autour de `cellSync2SemaphoreAcquire` ; lock/unlock ~1,1 % → verrouillage ~9 %. Mémoire : `0x643824` memmove (6×`ld64` par 48 o, 623
sites), `0x64e4f8` memcmp. Anneau de commandes : `0x504e8`/`0x65f674`
écrivent le code 17/25 à `struct+668` puis un dword, flush `0x57a70` ; `0x243c8`
consomme sous mutex (6×).

**Cible n°1 hors attente.** `0x00643824` memmove : 6,7 % = 2,7 ms/frame, 623
sites — à remplacer par un memmove hôte.

**Limites.** PC ≠ entrée de fonction ; fenêtres 1–4 en chauffe.

## Tableau (dernier relevé, max 6 fenêtres)

| # | adresse | % | max % | ms/f | fonction | nature (preuve) |
|---|---|---|---|---|---|---|
| 1 | `0x0001b000` | 7,0 | 29,5 | 2,8 | gta/f_0001b000 | **attente** — `gpr[11]=141` + `gpr[3]=1100` (usleep), `141/43`, sem Acquire |
| 2 | `0x00643824` | 6,7 | 6,7 | 2,7 | gta/f_00643824 | **memmove** — 6 ld64/st64 par 48 o + boucle inverse `+ -48` |
| 3 | `0x000504e8` | 3,3 | 3,4 | 1,3 | gta/f_000504e8 | **anneau** — `gpr[3]=17` → `st32 [..+668]`, flush si `+1024>fin` |
| 4 | `0x0065f674` | 2,2 | 2,2 | 0,9 | gta/f_0065f674 | **anneau** — même corps, code `0 + 25` |
| 5 | `0x001a4710` | 1,9 | 1,9 | 0,8 | gta/f_001a4710 | **géométrie** — 19 `ldf32`, 52 `fma`, appelle 0x3c4208 (produit vectoriel) |
| 6 | `0x003c4310` | 1,8 | 1,8 | 0,7 | gta/f_003c4310 | **flottant** — `frsqrte` + 2 Newton, écrit 1.0 si `norme<eps` |
| 7 | `0x0062dde4` | 1,6 | 1,6 | 0,6 | gta/f_0062dde4 | **texte** — `ld16`, `&0x7f80` vs `0x7f80` (surrogate), rend 0/1/2 |
| 8 | `0x0064e4f8` | 1,4 | 1,4 | 0,6 | gta/f_0064e4f8 | **memcmp** — `ld8/ld64` + `cmp`, rend 0 si égal |
| 9 | `0x000243c8` | 1,3 | 1,3 | 0,5 | gta/f_000243c8 | **jeu/anneau** — dispatch d'opcodes 1..30, 6× lock/unlock + flush |
| 10 | `0x0062dcd0` | 1,3 | 1,3 | 0,5 | gta/f_0062dcd0 | **texte** — table `r2−31984`, `ld16/st16` sur la chaîne |
| 11 | `0x0001b288` | 1,2 | 1,2 | 0,5 | gta/f_0001b288 | **horloge** — import 109 `sys_time_get_system_time`, `fcfid` ×2 |
| 12 | `0x00416d78` | 1,2 | 6,1 | 0,5 | gta/f_00416d78 | **save/load** — import 17 `cellSysutilCheckCallback`, 103 thread_create |
| 13 | `0x000762ac` | 1,2 | 1,2 | 0,5 | gta/f_000762ac | flottant — 75 `ldf32`, 24 `fma` |
| 14 | `0x3000562c` | 1,1 | 1,1 | 0,4 | liblv2/f_3000562c | stub liblv2 → 0x3000545c |
| 15 | `0x3000512c` | 1,0 | 1,0 | 0,4 | liblv2/f_3000512c | stub liblv2 → 0x30004fc8 |
| 16 | `0x0064eb34` | 1,0 | 1,1 | 0,4 | gta/f_0064eb34 | threads — imports 106/101/102 (get_id, lwmutex) |
| 17 | `0x0068e8c0` | 0,9 | 1,0 | 0,4 | gta/f_0068e8c0 | jeu — 36 `ld32`, 3 appels |
| 18 | `0x0002e490` | 0,8 | 0,8 | 0,3 | gta/f_0002e490 | anneau — appelle 0x57a70 (flush) et 0x643824 (memmove) |
| 19 | `0x002a95d8` | 0,8 | 0,8 | 0,3 | gta/f_002a95d8 | jeu — 23 `ld32`/23 `st32` |
| 20 | `0x00033d1c` | 0,8 | 0,8 | 0,3 | gta/f_00033d1c | jeu — 38 `ld32`, 2× lock/unlock/flush |
| 21 | `0x0036c828` | 0,8 | 0,9 | 0,3 | gta/f_0036c828 | jeu — 51 `ld32`, 26 `ldf32`, 6 appels |
| 22 | `0x003c4208` | 0,8 | 0,8 | 0,3 | gta/f_003c4208 | **flottant** — produit vectoriel (3 mul + 3 `fma` négatifs) |
| 23 | `0x0005006c` | 0,8 | 0,8 | 0,3 | gta/f_0005006c | flottant — 26 `ldf32`, 10 `stf32` |
| 24 | `0x00030c64` | 0,8 | 0,8 | 0,3 | gta/f_00030c64 | anneau — 0x53b18/0x53aec + memmove |
| 25 | `0x0003299c` | 0,8 | 0,8 | 0,3 | gta/f_0003299c | flottant — 34 `ldf32`, récursif |
| 26 | `0x00215f68` | 0,8 | 0,8 | 0,3 | gta/f_00215f68 | jeu — 15 `st32`, appelle 0x2155c0 |
| 27 | `0x000ce048` | 0,7 | 0,7 | 0,3 | gta/f_000ce048 | jeu — 22 `stf32`, 3 appels |
| 28 | `0x001adfd0` | 0,7 | 0,7 | 0,3 | gta/f_001adfd0 | vecteur — 3 `ldf32` → 3 `stf32` |
| 29 | `0x0008205c` | 0,7 | 0,7 | 0,3 | gta/f_0008205c | jeu — 7 `ld32`, 59 lignes |
| 30 | `0x000cd9f0` | 0,7 | 0,7 | 0,3 | gta/f_000cd9f0 | jeu — 13 `ld32`, 5 appels |

## Annexe — vues en fenêtres antérieures

| adresse | max % | fonction | nature |
|---|---|---|---|
| `0x00645f3c` | 1,2 | gta/f_00645f3c | accès `ld32`/`st32` court (19 lignes) |
| `0x0001af10` | 1,1 | gta/f_0001af10 | **`cellSync2MutexUnlock`** (import 71) |
| `0x0001aee4` | 1,1 | gta/f_0001aee4 | **`cellSync2MutexLock`** (import 79) |
| `0x006579a0` | 1,0 | gta/f_006579a0 | proche de 0x65f674 (famille anneau, module 0x65) |
| `0x00643de8` | 1,0 | gta/f_00643de8 | copie 48 o (voisin de memmove) |
| `0x00342e34` | 0,9 | gta/f_00342e34 | — |
| `0x0001a6f4` | 0,9 | gta/f_0001a6f4 | petit helper `ld64/st64` |
| `0x0001b23c` | 0,7 | gta/f_0001b23c | voisin de `0x1b000` (module sync) |
| `0x001a6430` | 0,7 | gta/f_001a6430 | géométrie flottante |
| `0x006436d8` | 0,6 | gta/f_006436d8 | `ld8` ×3, module 0x643 (chaînes) |
| `0x006009d0`, `0x002a1acc`, `0x0064fa0c`, `0x00022660`, `0x002183c0`, `0x00645dac`, `0x0064fa50` | 0,5–0,4 | gta (divers) | fenêtre 60 k seulement (chauffe) |

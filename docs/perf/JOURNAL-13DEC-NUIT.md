# JOURNAL 13DEC NUIT — état à 23 h 30, pour relecture à 00 h 30

**Critère** : `gta_walk` 3 min, 180 dernières s — p50 ≤ 39 ms, < 5 images
≥ 50 ms/min, 0 ≥ 60 ms, `device_lost=0`.

## Prouvé

`ppuprof-1903`, 120 000 échantillons `MainThread` : `0x1b000` attente 7,0 %
(max 29,5) ; `0x643824` memmove 6,7 % ; anneau RAGE `0x504e8`/`0x65f674`
5,5+5,6 % (100 % mémoire, 97 cycles/store, 5 stores par mot, miroir `+668`
mort) ; géométrie `0x1a4710`/`0x3c4310` 3,7 % ; texte/memcmp
`0x62dde4`/`0x64e4f8` 3,0 %. Cumuls top 1/3/10/30 = 7,0/17,0/28,5/46,1 % ;
syscall 4,7 % (13,9 % à 120 k). Coût par draw : `before` 7 µs + `mirror`
16 µs = 23 µs ; `chunkpost` (EndPass+Finish+Submit+fence tous les 400
draws) 6,66 µs/draw ≈ 7 ms/image ; les copies ne pèsent que 3,8 µs (memcpy
2,1 + WriteBuffer 1,7), le reste est le coût par appel FFI (4,14 appels/draw
× ≈2,9 µs).

Bruit : p50 ±3,6 ms et ≥ 50/min 34–226 sur le même build ⇒ 9–16 runs/bras
pour 3 ms, ≥ 3 ABAB pour un ordre de grandeur ; répliques par commit vide
(`.text` identiques). Budget : −9,3 ms (×0,77) à
−14,9 ms pour < 5/min ; 79,5 % de la queue est la classe 50–60 (corps),
20,5 % les ≥ 60 (stalls).

## Rejeté

`audiofast2` 42,1/152,7/89,7 — `Pacer` saute des blocs ; `hostprio` 47,1 —
négatif ; #270 non interprétable ; `audiooff` 40,6/29,3/6,0 — non fidèle ;
`audiofast` 43,0/49/14,7 ; `audioprio` 43,3/84/12.

## En file ou en build

`drawfast` (1 submit/image, audité, sha256 identiques) ; `ffifast` (−1
appel FFI/draw, sha256 identiques) ; `memmove` HLE (623 sites, 6,7 %) ;
`ringfast` (anneau, −1,4 ms attendu) ; `waitfast` — diagnostic (acquire `cellSync2`, `usleep 141` ≤ 1,8 ms) ;
`stackop` + 3 répliques `.text` identiques.

| run | build | p50 | ≥50/min | ≥60/min | note |
|---|---|---:|---:|---:|---|
| `stackop` | `stackop-2600` | **38,3** | 19 | 10 | seul p50 ≤ 39 |
| base vanilla | `gta-76ae94483762` | 41,4 | 78,0 | 29,3 | référence |
| `audiooff` | `gta-ea91273a5e32` | 40,6 | 29,3 | 6,0 | non fidèle |
| `audiofast` | `047ee618` | 43,0 | 49 | 14,7 | 64 ms de latence |
| `audiofast2` | `f8838a4ea608` | 42,1 | 152,7 | 89,7 | rejeté |
| `audioprio` | `047ee618`+prio | 43,3 | 84 | 12 | ne passe pas |
| `hostprio` | `gta-523aa5cf79d6` | 47,1 | 312,7 | 17,3 | négatif |
| #270 | local | 37,5 | 13,7 | 5,3 | non interprétable |

**Synthèse.** « aucun run n'atteint le critère ; le meilleur fidèle est
`stackop` (p50 38,3, ≥50 19, ≥60 10) ; quatre leviers image identique visant
3 à 7 ms chacun sont en file ou en build ».

# STACKPPU-ARM — le levier monolatéral est absorbé (14/12)

> **Corrigé le 14/12 — voir `CANON.md`.** `37,5 ± 3,6` = moyenne des **trois `stackppu` seuls** ; distincte du `37,5 ± 1,2` (n=5, avec 2 `stackop`) de `CULL25-RESULT`. Base A = `d2bac1f3`, base B = `f882bc03`.

`stackppu` = `-O3` + GPR + `memmove` HLE + `ringfast`, trois runs au `.text`
identique. Base = répliques vanilla A/B (`.text` `90ae4461`) ;
`gta-76ae94483762` exclu : lift régénéré (`.text` `e2cc63e7`). Bande 950–1150
draws/image, 180 s, `xbox-abab.py --content`.

| run | build | p50 brut | p50 bande | % gardé | ≥50/min | ≥60/min | µs/draw |
|---|---|---:|---:|---:|---:|---:|---:|
| base A | `gta-d2bac1f32b5f` | 43,7 | 39,5 | 34,3 | 221,1 | 55,6 | 18,0 |
| base B | `gta-f882bc03603b` | 48,9 | 42,2 | 11,4 | 17,2 | 3,4 | 17,5 |
| 76c5 | `gta-76c510789414` | 40,8 | 39,1 | 45,2 | 13,1 | 6,2 | 18,8 |
| b7f2 | `gta-b7f244d62dc2` | 38,0 | 36,3 | 44,2 | 2,4 | 0,0 | 18,0 |
| a45f | `gta-a45f11f7b7fb` | 41,1 | 37,1 | 17,9 | 6,2 | 0,0 | 17,2 |
| **base** | moyenne ± IC | 46,3 ±33,0 | 40,9 ±17,2 | 22,8 | 119,1 | 29,5 | 17,8 ±3,2 |
| **stackppu** | moyenne ± IC | 40,0 ±4,2 | 37,5 ±3,6 | 35,8 | 7,2 | 2,1 | 18,0 ±2,0 |
| **écart** | apparié [IC 95 %] | −6,9 [−57,7 ; 43,9] | −3,2 [−38,1 ; 31,8] | — | — | — | +0,7 [−1,3 ; 2,6] |

Le run manquant `gta-b7f244d62dc2` est mesuré : 38,0 / 36,3 ms, 18,0 µs/draw.

L'écart est négatif mais non démontré (Welch : −3,35 [−11,1 ; +4,4] ms,
+0,25 [−1,5 ; +2,0] µs/draw) : deux runs sous le plancher de 20 % (B 11,4 %,
a45f 17,9 %) et une base chevauchée par `lego` gonflent les IC.

**Verdict : non.** Contre son socle `stackop` (36,6 ms, 18,8 µs/draw),
`stackppu` rend **+0,9 ms** en retirant 2,7 ms au PPU et 1,9 ms au FIFO.
`MODELE-TRAME.md` est absent ; `LIMITER` et `DECISION` prédisent cette
absorption, et les chiffres la confirment : ce qu'un étage gagne, l'autre le
reprend. Seul un levier **bilatéral** (moins de draws) raccourcit la trame.

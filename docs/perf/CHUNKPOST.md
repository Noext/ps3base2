# `chunkpost` — définition, réglages, politique

> **Non vérifié — voir `CHUNK-VERIFY.md` (commit `03984f89`).** La table RADV
> ci-dessous est jugée incohérente en interne et non vérifiable (aucun log
> RADV commité ni retrouvé sur disque ; `draw+present` : 44,9/44,3/40,6/43,0 —
> 150 devrait être pire que 400/800, il est médian ; coûts/chunk annoncés faux
> d'un facteur ~10). Ne pas citer ses valeurs ni sa conclusion « 400–800 »
> comme mesurées. Valeurs vérifiées : D3D12 chunk 150 = **−7 à −8 %**
> `stage_draw` (pas −9 %) ; repro RADV `draw+present` médian unset 44,6 /
> 150 → 37,9 / 400 → 47,4 µs/draw (`CHUNK-VERIFY.md` l.3-15). Xbox : poser 150,
> remesurer apparié.

Temps du bloc « chunked submit » par draw (`wgpu_backend.cpp:6310`),
hors `in draw`, dans `outside draw`. Tous les
`PS3BASE_WGPU_CHUNK_DRAWS` draws (défaut code **0** ; prod 400/800) :
`stageu_flush` + `flush_all_live` (`End`+`Finish`+`QueueSubmit`
par passe), comme `submit(frame)`. `Poll` hors bloc. `lg_ck_*`
jamais alimentés → `chunk detail` = 0,00 (poste indivisible).

Rejeu `capture-cutscene.gta` (3 470 draws), Harbor RADV, cache+ledger
ON, médianes 8 reps chaudes, 2 passages entrelacés (load ≈ 50) :

| réglage | chunkpost | p50 | p95 | draw | present | sub/tr | poll/tr | chunks |
|---|---:|---:|---:|---:|---:|---:|---:|---:|
| 150 | 18,4 | 15,4 | 40,7 | 41,2 | 3,7 | 43 | 16 | 112 |
| 400 | 12,9 | 14,4 | 29,7 | 39,1 | 5,2 | 22 | 36 | 40 |
| 800 | 11,3 | 14,4 | 31,4 | 32,1 | 8,5 | 16 | 27 | 20 |
| 0/unset | 0,0 | 15,1 | 31,2 | 19,2 | 23,8 | 10 | 10–34 | 0 |

µs/draw sauf charges. Par chunk ≈ 2,7/5,2/9,0 ms : coût
sous-linéaire. À 0, tout migre dans `present` (flush unique).

PPM identique (5 réglages × 2 passages), 0 erreur wgpu.

**Meilleure politique ici : 400–800.** 150 paie 43 submits/trame
sans gain p50 — contrairement au banc synthétique `perf/chunks`
(2 224 draws/trame) : la capture réelle paie déjà `Finish` aux
changements de cible. **Xbox/D3D12** (non mesuré) : passer 400→800
retirerait au plus ~3 µs/draw (−17 % du mirror 17,4) si D3D12 suit
la loi RADV ; à confirmer sur console. **Risque de 0** : liste
unique, ring en vol, enregistrement qui explose (0.8.20.0).

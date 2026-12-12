# Leviers mirror Xbox

Budget : mirror 16–18 µs/draw ; 30 fps stable à 1 207 draws ≤14,3 ; 60 fps ≤2,6–3,9.

| Levier | Poste | Mesuré | Borne | Preuve | Risque | État |
|---|---|---|---|---|---|---|
| Chunkpost 400–800 | 6,66 | RADV 18,4→11,3 ; VM 150 −9 % | ~3 | Linux+VM | Élevé à 0 | Prototype |
| Cache bind-group | bind_for 6,1 | rejeu 33,0→12,2 | 2,0–5,0 | Linux+VM | Moyen | Prototype |
| Units sans maps | 1,18 | — | 0,8–2,2 | Aucune | Moyen-élevé | Idée |
| Uniforms exacts/réuse | 2,30 | RADV 2,73→0,19 si hits | 0,3–1,2 | Linux | Moyen | Prototype OFF |
| Bindlayout 44→14,8 | création | RADV 2,7→1,6/cache | — | Linux | Moyen | Prototype |
| Base76 combinée | mirror | Linux 1,71×, VM 2,18× | — | Xbox nul | — | Mesuré Xbox |
| vtxcache (`before` +3) | 9 vs 6 | Linux non concluant | ~3 | Xbox probable | Faible | À mesurer |
| Vslots/memo | bind+vert 1,40 | RADV 8,42→4,13 | 0,2–1,0 | Linux | Faible | Prototype |
| Tail/blend memo | 6,04* | — | 0–0,8 | Aucune | Faible | Idée |
| PipeKey/index/alloc | 0,11 | 4 148→68/10 k | ~0 | Linux+VM | Faible | Fait |

*Inclut bind_for, non additionnable aux lignes 2–5.

Seul `chunkpost` peut franchir le seuil 30 fps stable, mais sa loi D3D12 n'est prouvée qu'en VM : mesure console d'abord.
Aucun levier n'est prouvé gagnant sur Xbox (base76 neutre : draws +12 %, `present` déjà 0,00 ms).
Ordre : chunkpost console, `vtxcache=0`, puis cache-bind/units/uniforms en A/B Xbox ; 60 fps hors portée sans refonte.

# FRUSTUM-FEASIBILITY — cull exact sur `76ae9448` (analyse, aucun run)

## Disponible par draw

`vcount/index_count/vmin` (`rsx:3502`), indices `idx_out` en ring (`rsx:3967`), vertices `vdata[16]` float4 déjà en ring (`rsx:3797-3837`), VP 264 (`rsx:4040`), `vs.scale/offset` (`rsx:3662`), scissor testé si vide (`rsx:3504`), cible `w×h` (`rsx:3404`). `DrawInputs` porte tout (`wgpu_backend.h:71-249`), mais `wgpu::draw` n'applique ni viewport ni scissor (`wgpu_backend.cpp:4567`) : cull dans `rsx::draw()` avant `win`.

## Pourquoi `d_unk=100 %`

La sonde exige `vdata[0] && vstrides[0]==16`. Slot 0 est constant ici (`rsx:3916`) : `vstrides[0]==0`, inconnue systématique. Position ≠ slot 0 (`vp->inputs` `rsx:3750` ; textes en `v3`).

## Test exact ?

Oui, conservateur : bbox clip `[-w,w]³`, rejet si tous hors d'un même plan ⇒ aucun faux négatif, image identique (points/lignes inclus). Après décodage (`rsx:3845`), avant bind textures (`rsx:3522`). ≈12-20 flops/sommet, 0,1-0,3 µs/draw (86 sommets moy.), 0,05-0,3 ms/img, vs ~24 µs/draw.

| Hors-champ supposé | Gain borné* | `draw` |
|---:|---:|---:|
| 30 % | ≈3,7 ms/img | 14,6→10,9 ms |
| 50 % | ≈6,2 ms/img | 14,6→8,4 ms |

\* au coût `v1+v2` (59,6 %, 7,345 ms/img, `DRAWGROUPS-VERDICT.md`) ; hypothèse. `≥3 vb` (50 ms) : la queue 44-50 ms passe sous le seuil ; effet exact en session.

## Conclusion

`frustumcull` faisable image identique, ≈0,1-0,3 ms/img. Prérequis : vrai slot position. `PS3BASE_FRUSTUMCULL=0` = historique ; jamais filtrer blend/cible principale/prepass. Sonde slot-position d'abord.

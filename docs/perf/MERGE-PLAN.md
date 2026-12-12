# Fusion perf/* → unifie (sans fusion)

`unifie` local = `67f12e07` (+1 sur `d3b2dcc5`) ; aucun `origin/unifie`. Base commune : `5afa2221`.

|#|Branche (tip)|Conflit*|Val.|
|---|---|---|---|
|1|perf/pipekeyfix (1d9befb6)|fort|B+T|
|2|perf/loadfix (57268ca7)|fort|B+T|
|3|perf/frame (a6490a32)†|moyen|B+T|
|4|perf/winreplay (e0cce5d2)|fort|B+T+D|
|5|perf/mirror (e732ac37)|moyen|B+T|
|6|perf/passes (62d95df3)|fort|B+T|
|7|perf/bind (9d60a79b)|moyen|B+T|
|8|perf/index (2b5aed4e)|moyen|B+T|
|9|perf/vtxcache (b1bbb1ea)|moyen|B+T|
|10|perf/memset (b6428fa5)|moyen|B+T|
|11|perf/alloc (6877273e)|faible|B+T|
|12|perf/ubuild (318a0988)|faible|B+T|
|13|perf/pipe (10c907f1)|fort|B+T|
|14|perf/vslots (70365553)|moyen|B+T|
|15|perf/texupload (7c4d5e50)|moyen|B+T|
|16|perf/bindlayout-clean (6613a56c, ex-perf/bindlayout adcdfdcb)|fort : cherry-pick sur `unifie` 67f12e07 résolu en scratch `82efa71a` (fusion dims+masque, jetable) — à refaire proprement|B+T+D|
|17|perf/base76 (0db9c388)|moyen|B+T|
|18|perf/combine-v4 (37ce7b79)|résiduel|B+T+A+D|

\* `wgpu_backend.cpp`, `rsx_renderer.cpp`, `CMakeLists.txt`. † Absent d'`origin` : pousser d'abord.

B = build RelWithDebInfo, T = ctest complet (dont `check_no_game_conditions`), A = A/B Linux RADV, D = rejeu D3D12.

Procédure : branche d'intégration depuis `67f12e07` ; fusions une par une dans cet ordre, B+T après chacune ; A+D en fin ; décision avant tout push de `unifie`. Combine-v4 contient déjà la plupart des branches : l'étape 18 ne gardera que le résiduel.

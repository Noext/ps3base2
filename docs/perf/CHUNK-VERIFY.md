# Chunk — vérification indépendante (12/12/2026)

**Verdict.** CHUNK-D3D12 confirmé sur ses logs (`/tmp/opencode/chunk-d3d12/`,
analyseur rejoué) : tableau exact, ABBA conforme (def–150–150–def…), mais
−9 % surestimé (recalcul ≈ −7 à −8 % `stage_draw` ; ratios 0,909/0,930 non
retrouvés). CHUNKPOST non vérifiable : aucun log RADV commité ni retrouvé sur
disque, seuls ses chiffres recopiés existent. Sa table est incohérente en
interne (`draw+present` : 44,9/44,3/40,6/43,0 — 150 doit être pire, il est
médian ; coûts/chunk annoncés faux d'un facteur ~10).

**Reproduction RADV** (`perf-alloc`, `ps3base-base`, reps entrelacées ×3,
load ~33, `capture-cutscene.gta`) : total `draw+present` médian unset 44,6,
150 → 37,9, 400 → 47,4 µs/draw (n=6–8) ; `chunkpost` ≈16 µs/draw (150/400),
`present` 21→1,5/3,2. p50 (draw seul) : 150 meilleur (9,9 vs 15,1). Donc
RADV ≠ D3D12 en tendance p50, mais 400 n'est pas > 150 au total.

**Divergence.** Même code (`flush_all_live` L1608, `End+Finish+Submit`
L1583-1595) : RADV paie le flush dans `present` (21 µs) et `Finish` croît
avec la liste ; D3D12-VM paie `prof` (validation/rejeu du submit) qui chute
quand la liste raccourcit. `poll/trame` D3D12 figé à 1,00 (virtio-GPU) :
tendance seule.

**Xbox : poser 150** (défaut actuel 400/800 UWP), remesurer apparié ; ne pas
garder 0 (risque 0.8.20.0).

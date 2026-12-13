# PLAN-POST-MIRROR — suite après `mirror-lite`

`mirror-lite` est prouvé (−4,6±1,0 µs/draw, ≈−4,5 ms/image). Avec
`pipecache` (−1,83 ms), acquis : **−6,33 ms**. Restent `stageu-lite`,
`frustumcull`, `ringmap-fix`, `drawbatch-fix`. Cumul potentiel des deux
premiers à mesurer : **8,3–10,3 ms**, contre **9–16 ms** nécessaires
(`VB-SAVING-SIM`). Jalon **à portée, non garanti**.

Règles : console libre ≥**300 s** après `free` ; sessions >10 min en
**lancement détaché** (`xbox-session-detached.sh`) ; fenêtre 20 s, `avg`
incrémental seul, `xbox-window-check` avant verdict. Échec d'un levier =
clos, jamais bloquant.

Jalon déclaré si, sur **deux sessions** : `% ≥3 vb ≤5 %` à charge ajustée,
pixel identique, restauration prouvée.

| # | Levier | Apport au cumul | Si échec |
|---|---|---|---|
| 1 | `stageu-lite` | 1–2 µs/draw (≈1–2 ms) s'il n'est pas déjà dans `mirror-lite` | déjà inclus → clos sans run ; Δ>−1 µs/draw → clos |
| 2 | `frustumcull`, manche unique ON | 1–2 ms si `skipped/tested ≥10 %` | <10 % → inactif, abandon ; pixel ≠ → rejet |
| 3 | `spikestack3` (pile `pipecache`+`mirror-lite`) | valide le cumul acquis −6,33 ms en vb ajusté | non confirmé → acquis séparés conservés, diagnostic charge |
| 4 | `ringmap-fix` | 1,5–2,5 ms historiques, à re-mesurer | échec → hors jeu ; jamais `ringmap-0455` |
| 5 | `drawbatch-fix` | à valider, non chiffré | échec → clos |

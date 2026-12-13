# Livrable joueur — trois paliers, du sûr au conditionnel

## Prouvé (seul acquis compté au budget)

- `mirror-lite` : draw −4,29 ms, gap −1,95 ms/image ; `% ≥3 vb` apparié 26,0→12,7 %. **Cumul prouvé = `mirror-lite` seul** (l'ancien −6,3 ms additionnait `pipecache`).
- `pipecache-disk` : **à refaire** (`PIPECACHE-REVISED`, poolé ABBA) : Δgap apparié −0,25 ms [−1,27 ; +0,79] nul ; ajusté @1000 +3,2 pts (dégradation) à ≥20 s, neutre à mi-fenêtre. Fonctionne mécaniquement (préchargement, ~0 création de pipeline en jeu) mais aucun effet mesurable à charge égale : **0 ms compté**. L'ancien « −1,83 ms/image » et le « max 581→180 ms » (A poolé vs B1 seul ; B poolé 198 ms, pic A1 isolé) sont **non acquis**.

## Prêt, non prouvé

`frustumcull` (image identique sous conditions, à mesurer) ; `ringmap-fix` et `drawbatch-fix` (à valider) ; `winlite` (0,3–0,9 ms, risque pixel) ; `residprobes` (mesure seule) ; `smallcull` (change l'image : accord Maxime requis).

## Garde-fou

Aucun palier n'a été validé sur deux sessions à ce stade. Toute livraison exige `xbox-jalon-check.sh` vert deux fois de suite.

| Palier | Gain joueur | Risque | Critère de sortie |
|---|---|---|---|
| (a) `pipecache` seul | **0 ms compté au budget** (à refaire) : précharge les pipelines sans gain mesuré à charge égale ; livrable sans risque, image inchangée | Nul : image inchangée ; bénéfice joueur non démontré (le « 581→180 ms » publié = A poolé vs B1 seul, B poolé 198 ms) | Livrable sans risque ; double vert exigé ; **hors budget** tant que non prouvé |
| (b) `spikestack3` (`pipecache`+`mirror-lite`) | Budget prouvé : `mirror-lite` seul (gap −1,95 ms ; ≥3 vb apparié 26,0→12,7 %) ; ancien cumul −6,3 ms **non acquis** (additionnait `pipecache`) | Cumul jamais mesuré ensemble ; `pipecache` n'apporte rien de prouvé | Cumul apparié mesuré + vert ×2 sessions pour tout gain au-delà de `mirror-lite` seul |
| (c) `spikestack4` (+`frustumcull`) | Gain selon `skipped` (~0,12 ms/pt) | Image différente si preuve pixel KO | Manche ON : `skipped ≥10 %` + pixel identique + double vert |

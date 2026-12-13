# Livrable joueur — trois paliers, du sûr au conditionnel

## Prouvé (mesuré séparément, pas encore ensemble)

- `pipecache-disk` : −1,83 ms/image ; frame max 581→180 ms, p99.9 172→139 ms.
- `mirror-lite` : −4,5 ms/image ; `% ≥3 vb` apparié 26,0→12,7 %.
- Cumul attendu : **−6,3 ms**, non mesuré ensemble (`spikestack3` en build).

## Prêt, non prouvé

`frustumcull` (image identique sous conditions, à mesurer) ; `ringmap-fix` et `drawbatch-fix` (à valider) ; `winlite` (0,3–0,9 ms, risque pixel) ; `residprobes` (mesure seule) ; `smallcull` (change l'image : accord Maxime requis).

## Garde-fou

Aucun palier n'a été validé sur deux sessions à ce stade. Toute livraison exige `xbox-jalon-check.sh` vert deux fois de suite.

| Palier | Gain joueur | Risque | Critère de sortie |
|---|---|---|---|
| (a) `pipecache` seul | Pics extrêmes supprimés (581→180 ms) ; gain modeste, livrable immédiatement | Nul : image inchangée | Prêt à livrer ; double vert exigé |
| (b) `spikestack3` (`pipecache`+`mirror-lite`) | −6,3 ms visés ; ~13 pts de frames ≥30 fps en plus (26,0→12,7 % ≥3 vb) | Cumul jamais mesuré ensemble | Cumul apparié mesuré + vert ×2 sessions |
| (c) `spikestack4` (+`frustumcull`) | Gain selon `skipped` (~0,12 ms/pt) | Image différente si preuve pixel KO | Manche ON : `skipped ≥10 %` + pixel identique + double vert |

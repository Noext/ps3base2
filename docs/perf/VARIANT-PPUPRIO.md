# V8 ppuprio — priorité hôte du producteur guest

## Changement (un seul)

`guest::body()` (`runtime/src/thread.cpp`) pose
`THREAD_PRIORITY_ABOVE_NORMAL` sur chaque thread PPU guest.
Le FIFO RSX est déjà en `HIGHEST` (`rsx.cpp:510`) ; le producteur
(`MainThread`, `RenderQueue`) restait en `NORMAL` : son `put` tardif
attendait la CPU derrière le fond. Aucune affinité (placement `off`
sur Xbox). Kill-switch `PS3BASE_PPU_PRIO=0` (sentinelle
`LocalState\ppuprio_off` ; `env.txt` n'est pas lu).

## À voir

Production plus régulière : `gap_prod_to_draw` ↓, spikes de
sérialisation ↓, fps stable. Réf. c36ba73b : draw 22,0 ms, frame
39,8 ms, 2,8 % ≥50 ms.

## Risque

Famine fond/audio si le guest sature un cœur ; surveiller
`audiops3`.

# PUT-WAIT — famine producteur, ni record lent ni attente GPU (analyse, aucun run)

Sources : `frametimeline.csv`+`frames.bin` jointés (`0016-pipecache-abba`, `0117-framebudget`, `0214-fifospin/B` ; méd|Δgap|=0,002 ms) + 203 fenêtres `fifo 5s` (`ps3base.log`). Stable : frame >60, gap <200 ms, ≥500 draws ; n=17 944 / 17 828 appariés.

Définition : `put_wait` borne les étirements `get==put` (`rsx.cpp:622`) jusqu'au paquet suivant : idle FIFO, disjoint du busy (`record`/`draw`).

Ni record lent ni GPU : `put`~`record` r=-0,17 (Spearman -0,33, R²=0,03), `put`~`draws` r=-0,08 ; trames `put==0` : record le plus lent (21,9 vs 17,7 ms). Record lent=tampon, moins de famine ; rapide, le FIFO rattrape le producteur puis attend. `put`~span (+0,46) tautologique (span≡put+busy). Avance médiane 0,07 ms : file sans profondeur. GPU exclu : `sema_wait`=0/17 944 et 0,0 %/203 fenêtres, `fence` 0,025 ms, `submit` 0,53 ms ; hors étirements le FIFO travaille (~83 % methods), dedans il attend le guest. Levier : émission guest (moins de draws/paquets) ; accélérer `record` seul transfère busy→`put_wait` sans toucher au gap — gain seulement sur les 35,6 % de trames `put==0`.

| Signal | Mesure | Lecture |
|---|---|---|
| `put_wait` médiane / lente prod | 3,8 ms / 14,8 ms | 69 % des lentes ; flip 31 % : put 0,0, `flip_wait` 31,1 ms |
| corr `put`~`record` (bin joint) | -0,17 / -0,33 Spearman, R² 0,03 | négative : record lent supprime la famine |
| `record` quintiles → `put` médian | 6,9 / 3,9 / 4,9 / 6,3 / 0,0 ms | Q5 (record 24,6 ms) sans famine |
| corr `put`~`draws`, quintiles | -0,08 ; 7,6/3,0/1,5/1,8/7,7 ms | nul, en U : pas de dose-réponse |
| corr `put`~span/production | +0,46/+0,51, R² 0,21 | identité span≡put+busy, non causale |
| `record` si put==0 vs >0 | 21,9 vs 17,7 ms | signature producteur-bound |
| `sema_wait` / `sync_wait` | 0/17 944 ; 35/17 944 (max 5 µs) | aucun blocage sémaphore guest→FIFO |
| `fence` méd/max, `gpu`, `submit` | 0,025/0,128 ms, 0,0, 0,53 ms | pas d'attente GPU mesurée |
| `fifo 5s` médian (180 fen. busy>50 %) | busy 87,7 %, idle 12,3 %, sema 0,0 %, horspaquets 3,9 %, ~109 sleeps/s | FIFO occupé ; idle corrélé sleeps (0,96), anti-draw (-0,28) |
| avance FIFO (draw_first-prod_first) | 0,07 ms médiane | file sans avance durable |

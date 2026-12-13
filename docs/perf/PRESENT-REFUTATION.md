# PRESENT-REFUTATION — `presentq3` réfuté par les logs

Analyse seule, aucun run. 31 `frametimeline.csv` Xbox (n=83 421),
`ps3base.log`, `counters:`, `critpath.bin` relus. **Aucun
`present_wait_us` mesuré** (0 hit) : la réfutation p50≈0 de
`PRESENT-STALL` n'est pas lisible, elle se déduit. `flip_wait` =
`flip_req→flip_done` (`frametimeline.cpp:169`), décomposé en
B = `flip_req→present_done` (submit+fence+acquire+`Present1` : zone
d'action d'une file 3 images) et C = `present_done→flip_done`
(spin jusqu'au tick).

Poolé : p50=4,16 ms, p95=10,76 ms ; 2,1 % >16,7 ms, **0,6 % >25,05 ms
(1,5 tick)**. C p50=0,01 ms partout : le tick n'empile rien,
`flip_wait`≈B≈4 ms. Le 39,1 ms de `VARIANCE-TARGET` vient d'une seule
manche (`framebudget-hist/B` : 12,0 % >25 ms contre ≤0,2 % dans les
30 autres bras), filtrée attente-dominante (n=192, B p50=38,2 ms,
IQR [3,2;40,3]) : variable, bimodale (22 % <3 ms, 60 % 33,4–50 ms,
0 % 16,7–25 ms), sans palier à un tick.

**Verdict : pas de créneau pour `presentq3`.** File pleine dans
0,2–0,6 % des images ; B p50 ≈4 ms en mode 2, loin d'un blocage.
Reste : variance des pics `record` (84 % isolés) et réduction des
draws (`frustumcull`/`smallcull`).

**Distribution `flip_wait` poolée (ms)** : <3 : 17,8 % ; 3–8,35 : ~71 % ;
8,35–16,7 : 8,9 % ; 16,7–25,05 : 1,5 % ; 25,05–33,4 : 0,3 % ;
33,4–50 : 0,2 % ; >50 : ~0,1 %. Pas de bimodalité tick-vs-file en population.

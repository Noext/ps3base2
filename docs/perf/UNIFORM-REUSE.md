# Uniformes par contenu (`PS3BASE_UNIFORM_REUSE`) — quantification

**Protocole.** `perf/base76` `0db9c388` (+ sonde rejeu hits/FNV, non
mergée), bac `perf-prof` RADV, 5 cycles OFF/ON entrelacés même minute,
`capture-cutscene.gta` (`4340cf76…`, 4 frames, 3 470 draws),
`REPS=3` (rep 0 froide écartée),
`WGPU=1 BG_CACHE=1 LEDGER_PROBE=1 UNIFORM_PROBE=1` ; seule
`UNIFORM_REUSE` bascule. Charge hôte ~30.

**Chiffres (appariés cycle×rep, chauds).** Uniform ledger :
**−0,82 µs/draw** (10/10 négatifs ; médianes OFF 1,92 → ON 1,45).
Décomposition ns : réserve −0,11, stage −0,27, memcmp **+0,32** →
net **−0,07 µs/draw**. p50 apparié −0,81 (6/10), mais médianes
d'invocation OFF 7,26 / ON 7,90 µs et p95 17,83 / 18,66 : **aucun
gain p50/p95 démontrable**. `bind cost` inchangé (~2/0 µs/draw).
Hits **41 608 / miss 13 912 (74,9 %)** ; stagés ON 55 110 656 o
(3 971 o/draw), évités ≈165 Mio/invocation (borne haute).
Readback FNV `6a618b738d233dca` identique 10/10, **0 erreur**,
skipped/undef 0.

**Verdict : ne pas activer.** Gain net draw ≤0,3 µs/draw : le memcmp
annule l'essentiel. Xbox prudent : 0,2–0,5 µs/draw sur uniform 2,30
(≈1–3 % du mirror 17,4), hit rate monde < menus.

**Risque.** Moyen : cache désactivé en 0.8.142 après écran noir non
reproduit ; preuve Xbox (readback + monde chargé) exigée avant défaut.

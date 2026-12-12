# XBOX-BEFORE-ANOMALY — before +3 : base76 (vtxcache), pas bindlayout

Session BA (`bindlayout-session`), verdict `rejete`. A = c36ba73b
(= `76ae9448`, sans vtxcache) ; B = `bindlayout-clean-1435`
(`6613a56c` sur base76 `0db9c388`). Le diff bindlayout ne touche que
`wgpu_backend.cpp`/`draw_capture` (intérieur du mirror) : hors `before`
(`_rd_t0→_rd_t1`, décodage RSX).

**Fenêtres** (taux Δ(cumulé·N)/ΔN, marche `ly-` A 88,11 s, B 86,64 s → fin) :
before A 6,00 [5,26;7,74] vs B 9,00 [8,31;10,69] µs/draw (bornes disjointes) ;
mirror 13,04 vs 9,57 ; total 19,04 vs 18,57 (recouvrement). Écart +3 constant
dès N≈600k, médiane +3 sur 1464 lignes >1M (min=max=3) : stable.
Régression `â=r+C/N` : mirror régime 14,0→10,8 (−3,2). IC du verdict
[3,3]/[−3,−3] dégénérés (cumulés tronqués, ±1,2 µs).

**Phases** (ticks indépendants, marche) : Σ p0–p5 6,30→8,35 µs/draw ; seul
`vertices` bouge (1,75→3,53, +1,78), reste plat — signature vtxcache base76
(+1,65 sur Linux, `BEFORE-BREAKDOWN.md`). Compteurs marche : pipelines +19/+22,
bg miss +558/+690, `appels/trame`=0 partout, uploads texture ≈0, `bind_for
detail` gaté à 0 des deux côtés. draws/flip +3,5 % (1048 vs 1013) explique
draw/trame, pas le coût/draw.

**Hypothèses.** (a) Ordre/warm-up : rejeté (plateau constant, `vertices`
sélectif). (b) Coût déplacé : vrai mais hors bindlayout (vtxcache hérité).
(c) Quantification : explique le ±3 exact, pas le signe (bornes disjointes,
phases concordantes). (d) Contenu : par trame seulement.

**Conclusion.** +3 réel mais confondu (bases différentes) ; bindlayout garde
−3,2 µs/draw mirror au régime, total ≈ neutre ; rejet et fps −1,39 % dans le
bruit (IC draw [−1,05;+1,60]). Retest : A = parent `0db9c388` de B, ordre ABBA,
`drawprof2` en ns ou totaux bruts, verdict sur taux de fenêtre, timers
`bind_for` activés des deux côtés.

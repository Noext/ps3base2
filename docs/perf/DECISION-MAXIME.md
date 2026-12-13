# DECISION-MAXIME — arbitrage chiffré

Cible : 11,6 ms de gap. Coût-seul clos (`GAP-VS-DRAW`) : `mirror-lite` −4,29 ms draw → −1,95 ms gap (17 %). Lentes exactes (`VARIANCE-TARGET`) : 61 % attente (`flip_wait` méd. 39,1 ms), 39 % travail ; 84 % pics isolés. Acquis livrables : `mirror-lite`, `pipecache` (max 581→180 ms).

| Option | Joueur voit | Gain estimé | Coût | Prouvé / estimé / risque |
|---|---|---|---|---|
| (a) Présentation : `presentq3`, `slowdraw2`, cache pics | Rien | Fort si `flip_wait` −1 tick (16,7 ms) ; sinon nul | 2–4 créneaux | Prouvé : 61 % attente. Estimé : −1 tick. Risque : nul possible. |
| (b) `smallcull` 16 vertices | −19–21 % draws, écran plus pauvre | ≈2,5 ms/img ; ≥3 vb −25 à −31 pts (modèle) | 1 créneau + accord | Estimé, non mesuré. Risque : écart visuel livré. |
| (c) Multi-thread | Rien / lag possible | 1–3 ms, lag 0–7 ms | Gros chantier | Estimé. Risque : < 11,6 ms, insuffisant seul. |
| (d) Réviser la cible | Rien | 0 réel | 0 | « 0 image ≥50 ms » ou « ≥3 vb ≤20 % » atteignable. Risque : jalon abandonné. |

**Recommandation.** Livrer `mirror-lite` + `pipecache` ; tenter (a) 2 créneaux (critère : Δgap apparié). Si nul, basculer sur (b) avec accord ; sinon (d).

**Question pour Maxime :** autorises-tu (b) si (a) échoue après 2 créneaux, ou préfères-tu (d) réviser la cible ?

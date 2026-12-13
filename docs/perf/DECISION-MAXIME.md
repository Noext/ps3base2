# DECISION-MAXIME — arbitrage chiffré

Cible : 11,6 ms de gap. Coût-seul clos (`GAP-VS-DRAW`) : `mirror-lite` −4,29 ms draw → −1,95 ms gap (17 %, ≥3 vb apparié 26,0→12,7 %). Lentes exactes (`VARIANCE-TARGET`) : 61 % attente (`flip_wait` méd. 39,1 ms), 39 % travail ; 84 % pics isolés. Seul acquis prouvé : `mirror-lite`. `pipecache` livrable sans risque mais 0 ms compté (`PIPECACHE-REVISED` : poolé Δgap apparié −0,25 ms nul, ajusté @1000 +3,2 pts ≥20 s — à refaire ; « 581→180 » = A poolé vs B1 seul, B poolé 198).

| Option | Joueur voit | Gain estimé | Coût | Prouvé / estimé / risque |
|---|---|---|---|---|
| (a) Présentation : `presentq3`, `slowdraw2`, cache pics | Rien | Fort si `flip_wait` −1 tick (16,7 ms) ; sinon nul | 2–4 créneaux | Prouvé : 61 % attente. Estimé : −1 tick. Risque : nul possible. |
| (b) `smallcull` 16 vertices | −19–21 % draws, écran plus pauvre | ≈2,5 ms/img ; ≥3 vb −25 à −31 pts (modèle) | 1 créneau + accord | **Exclu** (décision 13/12, matin) : retrait de draws interdit, image inchangée exigée. |
| (c) Multi-thread | Rien / lag possible | 1–3 ms, lag 0–7 ms | Gros chantier | Hors périmètre de la cible révisée ; `< 11,6 ms`, insuffisant seul pour l'ancien ≤5 %. |
| (d) Réviser la cible | Rien | 0 réel | 0 | **Décidé le 13/12 (matin)** : `% ≥3 vb ≤20 %` apparié, 2 sessions valides, image identique. |

**Décision prise (Maxime, 13/12 matin) :** la cible officielle devient `% ≥3 vb ≤ 20 %` à charge appariée, sur **2 sessions valides**, **sans aucun changement d'image**. Le jalon « ≤5 % » est abandonné (hors périmètre). `smallcull` et tout retrait de draws sont **exclus**. `frustumcull` est **reporté** (inutile pour cette cible). Reste à verrouiller par la session propre `mirror-lite` sur 2 sessions (critères : `JALON-CRITERIA.md`).

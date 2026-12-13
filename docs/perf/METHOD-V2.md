# METHOD-V2 — méthode consolidée (le bruit vient de la scène)

## 1. Constat

À DLL égale, `draws/image` tardif (≥20 s) vaut ≈999 ou ≈1154 selon la session
(`REGIME-CHECK`) ; `% ≥3 vb` suit : σ=18,1 pts, CV 0,47, bimodal
(24–27 % vs 57–59 %, écart 33 pts). Apparié ±10 %, l'écart tombe à
13–20 pts (`MATCHED-VB`), mais couverture <50 % sur un bras :
**non concluant**. Le bruit `≥3 vb` est compositionnel en grande partie :
sans appariement, on mesure la scène, pas le levier.

## 2. Règles

- Fenêtre `[t_inj+5,20 ; t_inj+25,20]` (20 s, `DETERMINISTIC-WINDOW`) ;
  divergence des régimes dès 15 s.
- Comparaison à charge appariée ±10 % (`--match-draws 10`) **ou** ms/draw ;
  jamais de `% ≥3 vb` brut comparé entre sessions.
- Contrôle de charge en début de manche (`--pre`) : hors bande BAS/HAUT
  ±5 % ⇒ manche rejetée.
- ABBA intra-session, garde-fou `|A1−A2| ≤ 5 pts` (sinon invalide).
- Chaque verdict : `% ≥3 vb` **et** `% ≥4 vb` (Δ Newcombe). Le jalon
  `0 ≥4 vb` n'est pas l'objectif ; cible `≥3 vb ≈ 0`.

## 3. Seuils

Simple ≈6,1 pts, ABBA poolé ≈4,3 pts (Newcombe) ; MDE80 ≈8,7 / 6,2 pts.
Un levier prétendant <6 pts se mesure en ms/draw.

## 4. À refaire

`VERDICTS-STRATIFIED` (à venir) reprend `VERDICTS-TO-REDO` sous
`WORKLOAD-MATCH` : `nopace` (ampleur), `finishgate` (tardif), `unifone`
(ABBA P1), `pollless` (couverture <50 %), `pipecache` poolé (B2).
Δ charge >10 % ⇒ suspect jusqu'à refonte appariée.

## 5. Inchangé

Fidélité (aucun retrait de draw sans accord), règle de tour
(`TURN-RULES`), priorité `record`/`mirror` inchangées.

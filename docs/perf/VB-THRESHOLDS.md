# VB-THRESHOLDS — seuil A/B ≥3 vb / ≥4 vb (analyse, aucun run)

Référence marche (`79d8ef09`, tick exact), n=1 187/bras : ≥3 vb 665=56,0 % [53,2 ; 58,8], ≥4 vb 318=26,8 % [24,4 ; 29,4]. `amélioration` si IC95 Newcombe (B−A)<0.

|Critère A|Seuil IC<0|Images|Puissance 80 %|
|---|---|---|---|
|≥3 vb 56,0 %|≤52,0 % (−4,0 pt)|≥48/665|−5,8 pt, 69 img|
|≥4 vb 26,8 %|≤23,3 % (−3,5 pt)|≥42/318|−5,0 pt, 59 img|

47 img : IC [−7,95 ; +0,05] neutre ; 48 : [−8,03 ; −0,03]. Au seuil exact, détection ~50 %.

**Stabilité.** CV binomial 2,6 % (≥3) / 4,8 % (≥4), SE 1,4/1,3 pt, vs `spikes/min` 35–69 % (`LIVE-POWER`). Aucune manche ≥3 indépendante archivée : CV inter-manche inestimable ; `REFERENCE-BAND` (gap, n=4) muet sur les vb. Même φ=10 : CV 8,1 %, seuil paire ~12,6 pts, encore ≪ ×1,75 spikes.

**Cible.** ≥3 agrège draw 3 vb (29,2 %) + attente ≥4 (26,8 %). Un levier d'une famille vise la MDE80 : ≥5,8 pts ≈70 img en session simple ; `pipecache` (−1,8 ms) y est neutre prévisible, ABBA poolé requis (n≈2 374/bras, seuil ≈2,9 pts). ≥4 vb : garde-fou attente, non pilote.

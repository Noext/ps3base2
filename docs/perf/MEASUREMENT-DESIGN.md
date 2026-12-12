# MEASUREMENT-DESIGN — hiérarchie des critères (analyse, aucun run)

Sources : `LIVE-POWER` (`5852d26f`), `SPIKE-NOISE`, `SPIKE-MARGIN`,
`FIRST-PERFRAME-EVIDENCE` (`B2-ANOMALY` absent livré).

## 1. Hiérarchie

- **Primaire — Δ moyen `draw`/`gap` ms/image + IC** (moitiés ±2–12 %) :
  prouve le mécanisme (`finishgate` : −8,6 ms/img prédit) ;
  ne prouve ni queue ni spikes.
- **Secondaire — `spikes/min`** (CV 35–55 % à 60 s) : effet utilisateur
  seulement si répété ; 1 session ne tranche pas −22 %
  (seuil `SPIKE-NOISE` non reproduit dans `LIVE-POWER`).
- **Tertiaire — `p99`** : exige `frames.bin` ; le p99-bloc
  (~45–50 ms) masque le vrai p99 (77 ms mesuré).

## 2. Conceptions

- **(a) ABBA 16 min, 1 session** : prouve un mécanisme ≥1 ms/image ;
  pas un gain de spikes.
- **(b) 4 sessions répétées** : prouve −20 % de spikes si réel.
- **(c) Kill-switch ABAB 60 s** : annule l'effet boot, insuffisant seul :
  16–40 paires de 60 s pour −29 % (`finishgate`).

## 3. Nuit — recommandation

Mécanisme d'abord : ABBA 16 min, Δ `draw`/`gap` + IC, `frames.bin` armé,
`draws/flip` vérifié avant verdict. Spikes en confirmation seulement.
Objectif atteint : ≥4 sessions, primaire significatif **et** −20 %
reproductible ; sinon « non tranché », jamais « léger gain ».

## 4. Pièges

- Caméra fixe non représentative : 0–15/min vs marche ×19
  (menu stable proxy ; streaming supprimé, cycles préservés).
- Scène divergée : `draws/flip` différent (B2 : 960 vs 1113)
  invalide la manche (`FIRST-PERFRAME-EVIDENCE`).
- Burstiness φ≈10 : CV 79 % à 10 s ; ne jamais trancher court.
- Vérifier `draws/flip` avant tout verdict.

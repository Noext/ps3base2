⚠ SNAPSHOT DATÉ — ne pas utiliser comme état courant ; voir STATE-0800.md / DELIVERABLE-V2.md
# STATUS-0530 — point du matin pour Maxime (13 déc., 05:30)

## 1. Où on en est

`≥3 vb` = **33 % à 1000 draws/image**, 53 % à 1150 (référence). Objectif :
`≥3 vb ≈ 0`. Jalon : `0 ≥4 vb` — garde-fou, jamais l'objectif.

## 2. Le vrai résultat de la nuit

Le « bruit » de 24 % à 58 % était **de la charge**, pas l'état de la console :
`≥3 vb ≈ −103 + 0,136 × draws/image` (r=0,89). À charge fixée, σ ≈ **6,8 pts**.
Conséquence : on sait enfin comparer — tout verdict se lit en vb ajustés @1000,
jamais en bruts.

## 3. Prouvé / fermé

- `pipecache` : seul levier confirmé (max 581→180 ms, p99.9 172→139, Δgap −1,83 ms) — chiffre rétracté le 13/12 — voir PIPECACHE-REVISED.md.
- `finishgate` rejeté en plein-fenêtre (+4,06 ms, spikes +81 %) ; `nopace`
  nuisible (+37,1 pts) ; `unifone` nul (exercé, Δ −0,027 ms) ; `counterbatch`
  neutre.
- Bundles et command buffers rejouables : fermés. `statememo` : inopérant par
  construction (`saved=0`).

## 4. La voie

- `mirror-lite` (7,7–8,5 ms, 82 % du `record`, banc seulement) : l'essentiel.
- `frustumcull` (nouveau, image identique par construction, 3,7–6,2 ms) : seule
  piste qui réduit le **nombre** de draws sans toucher au rendu.
- `ringmap` (1,5–2,5) en complément.

## 5. Décision demandée

Autoriser une session de validation pixel pour `smallcull`/LOD (arbitrage
visuel), ou se limiter à `mirror-lite` + `frustumcull` + `ringmap` et viser le
**jalon** sans l'objectif ?

## 6. Trois questions fermées (4 h)

1. **Voie d'architecture** (multithread vs pipeline à 1 image de retard) :
   tranchée par les mesures — le coût est dans le draw invité, pas le runtime.
2. **Priorité** : le mirror/record, confirmé (15,3 ms, 82 % du `record`).
3. **Budget visuel** : seul point restant ouvert — c'est la question du §5.

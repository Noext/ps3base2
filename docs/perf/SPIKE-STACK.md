# SPIKE-STACK — zéro spike, un levier à la fois (aucun run)

Source `SPIKE-MARGIN` (`aaeb0550`) : 606 F1 sur 880 images ≥ 50 ms ;
117 explosions pipelines échappent au rasage. Ordre (Δ solo) :

| # | Étape | Δ/min | Reste F1 |
|---|---|---:|---:|
| 1 | `precreate-probe-2021` (ou `asyncpipe`) | 12,3 | 489 |
| 2 | ~~`finishgate`~~ **REJETÉE** (`FINISHGATE-REJECTED.md` : Δgap +4,06 ms, spikes +81 %) | — | — |
| 3 | `unifone` | 10,4 | 137 |
| 4 | `texmemo2` | 5,9 | 81 |
| 5 | `bindmemo` | 1,6 | 66 |

**Pile restante (image identique)** : `pipecache` + coût CPU par draw.
`DRAWS-MODEL` : insuffisant pour 100 % ≤33,4 ms — voir §Règle fidélité.

Grille : rasage = 440 sauvées, somme solo = 423 ; reste 49, pas 66.
Pas zéro : attente/résiduel → sondes `vblanksync`/`gpustamp`/`timers`.

## Preuve / risques / rollback
- **Additivité** : Δspikes/min pile_n vs pile_{n−1} (même session) vs Δ solo ; < 50 % = recouvrement.
- **Risques** : `precreate`↔`asyncpipe` redondants ; `texmemo2`↔`bindmemo`
  bind. `constmemo` exclu (chevauche `unifone`). `finishgate` retirée de
  la pile (variante N chunks : étude seulement, `FINISHGATE-REJECTED.md`).
- **Arrêt** : Δ ≤ seuil A/A, p99 ↑, compteur nul, `DEVICE LOST` ⇒ rejet/rollback.
  Seuils (`SPIKE-DECISION`) : 1 session −22 %, 2 sessions −16 % ;
  cumul prouvable en 1 session, `precreate`/`unifone`
  en 2 ou kill-switch, `texmemo2`/`bindmemo` seuls sous le bruit.
  p99 sans `frames.bin` : `n/a`.

## Session

`--probe frames-hist` : sentinelle `sessionframes`, sonde deux bras,
A override sinon exit 2 ; restauration `c36ba73b` prouvée.
**A** = `c36ba73b` + sonde officielle ; **B** = pile instrumentée.
Screening `BA` ≤ 10 min, `ABBA` si Δ net. Verdict : spikes/min A/B ;
p99 A/B ; conclusion. **fps non jugé.**

**Règle fidélité (superviseur)** : on optimise le runtime, jamais le
rendu — image identique. Retirer des draws (LOD/culling/fréquence) =
**étude seule** sans accord de Maxime, pas un réglage.

## Manques étape 1

Aucune pile instrumentée (seules : `precreate-probe-2021`, `unifone-hist`).
`frames-hist-2155` sans `GOWA_FRAMES_HIST` : sentinelle seule à prouver.
Manquent `aa-noise.json`, `vpad-frozen.txt`. Nuit : BA étape 1 si A
armable ; sinon session 0 A/A (`witness-1950`).

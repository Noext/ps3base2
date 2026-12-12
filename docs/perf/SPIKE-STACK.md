# SPIKE-STACK — chemin vers zéro spike (un changement à la fois, aucun run)

Source : `SPIKE-MARGIN` (`aaeb0550`). Sur 880 images ≥ 50 ms (572 s de
marche), 606 sont F1 (`draw > 26,5 ms`). Aucun levier seul ne suffit :
le cumul de rasage draw (13,5 ms/img) en sauve 440 ; restent 166, dont
117 explosions pipelines (`draw ≥ 50 ms`) insauvables par rasage. D'où
l'ordre ci-dessous — un levier par étape, jamais deux à la fois.

| # | Étape ajoutée | Gain attendu Δ vs pile préc. | Cumul F1 sauvées | Reste F1 |
|---|---|---:|---:|---:|
| 0 | référence | — | 0 | 606 (63,4/min) |
| 1 | `precreate-probe-2021` (ou `asyncpipe`, jamais les deux) | 117 pipelines, 12,3/min | 117 (12,3/min) | 489 |
| 2 | `finishgate` | 253, 26,5/min | 370 (38,8/min) | 353 |
| 3 | `unifone` | 99, 10,4/min | 469 (49,2/min) | 137 |
| 4 | `texmemo2` | 56, 5,9/min | 525 (55,1/min) | 81 |
| 5 | `bindmemo` | 15, 1,6/min | 540 (56,7/min) | 66 |

Cumul modèle grille (seuil 26,5 ms) : 440 sauvées par le rasage seul
(46,1/min), soit > somme solo 423 — effet de seuil. Total attendu :
557/606 sauvées, reste 49–66 F1. **Ce n'est pas zéro** : les familles
attente pure et résiduel (`SPIKE-FAMILIES-ALL` #2/#4) exigent les
sondes `vblanksync`/`gpustamp`/`timers` puis une candidate dédiée, et
l'absorption grille est à valider sur console.

## Preuve, risques, rollback (par étape)

- **Additivité** : Δspikes/min entre pile_n et pile_{n−1}, même
  session, comparé au Δ solo du tableau (tolérance bande A/A) ; < 50 %
  du solo = recouvrement, > 150 % = synergie à expliquer.
- **Interactions** : `precreate`↔`asyncpipe` redondants (même famille
  pipelines ; l'autre n'est qu'un repli si rejet) ; `finishgate`↔
  `unifone` sur le même cycle de chunk (`wgpu_backend.cpp`) ;
  `texmemo2`↔`bindmemo` recouvrent le bind. `constmemo` exclu
  (chevauche `unifone`, non cumulable).
- **Arrêt/rollback** : Δ ≤ seuil A/A, p99 ↑, compteur inopérant
  (`precreate` N = 0, `created` non plat, `SLOWCREATE` > 0 ; mémos
  `saved = 0`), ou `DEVICE LOST` ⇒ rejet, rollback du commit, la pile
  reste à l'étape précédente.

## Protocole de session

`--probe frames-hist` (`xbox-fair-ab-session.sh`) : sentinelle
`LocalState\sessionframes` déposée et relue avant chaque manche ;
sonde exigée des deux bras (chaînes `sessionframes`/`GOWA_FRAMES_HIST`),
A en override obligatoire (sinon refus exit 2) ; restauration
`c36ba73b` toujours prouvée. **A** = frames-hist officielle
(`c36ba73b` + sonde, via `A_SRC`/`A_MD5`/`EXPECT_A_ID`) ; **B** = pile
courante instrumentée. Screening : `BA` ≤ 10 min ; confirmation
`ABBA` si Δ net. Verdict en 3 lignes : spikes/min A vs B ; p99 A vs B ;
conclusion. **Le fps n'est pas jugé** (secondaire, jamais critère).

## Ce qui manque avant l'étape 1

Aucune DLL de pile instrumentée n'existe (seules sondées :
`precreate-probe-2021`, `unifone-hist`) — les builds cumulées sonde
`GOWA_FRAMES_HIST` sont à produire. Le bras A officiel
(`frames-hist-2155`) ne porte pas la chaîne `GOWA_FRAMES_HIST` :
armement par sentinelle seule à prouver (`sessionframes armed` au
log). Manquent aussi `aa-noise.json` (session 0 A/A) et
`vpad-frozen.txt`. Si une seule session cette nuit : screening BA
étape 1, A frames-hist vs B `precreate-probe-2021` (déjà NAS,
sonde `sessionframes`) ; si le bras A n'est pas armable, session 0
A/A (`witness-1950`) pour figer le seuil — aucun levier jugé.

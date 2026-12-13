# PIPECACHE-VERDICT2 — (b) mal mesuré, pas nul prouvé

Session `20261213-0016-pipecache-abba`, lecture seule — jamais opposé à charge égale.

| Manche | draws/flip | pipecache L/C/M/H | SLOWCREATE fenêtre |
|---|---|---|---|
| A1 | 1143 | — | 0 |
| B1 | 1114 | 0/110/110/0 | 0 |
| B2 | **960** | 112/2/2/**110** | 0 |
| A2 | 1110 | — | 0 |

1. **B2** : nav réussie, ni `DEVICE_LOST`/crash, pas de purge (112 clés relues).
Mais scène divergente (−14 %, fait guest) : exclusion légitime au
gate d'équité préexistant, non cherry-pick.
2. **Ordre** : ABBA suppose A stationnaire ; or A2≠A1 (+5,4 %,
motif officiel d'invalidité). Le biais BA (+9,5 % fps) explique
l'arête A1→B1 ; A2 ≠ niveau A1.
3. **Compteurs** : B1 froid, `hits=0`, 110 créations à la demande
comme A — le « −11,4 pts B2 exclue » ne mesure pas le levier.
B2 seul chaud (110 hits réels). Surtout **zéro SLOWCREATE en fenêtre partout** (B2 : anticipés
t=1,4–4,2 s) : Δ≈0 par construction ; +3,2 = artefact @1000.

**Session décisive (≤16 min)** : un boot B chaud jeté, puis ABBA
sans purge pipecache ; valide ssi `hits≥100, created≤5` et
draws/flip à ±2 % ; `ly-` 30 s ; Δgap apparié @draws ±10 %.
SLOWCREATE fenêtre A = 0 ⇒ nul-en-fenêtre, clos.

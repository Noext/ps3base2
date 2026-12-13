# TARGET20 — `≥3 vb ≤20 %` plausible ? (analyse, aucun run)

Session `fair-session-mirror-lite-hist-0452`, rejouée
`xbox-vb-dist.py --match-draws 10`, fenêtre marche, vb estimés. Cible :
bras B apparié ≤20 % @1000, borne haute IC95 incluse, deux sessions.

| Métrique | A | B (`mirror-lite`) | Δ [IC95] |
|---|---:|---:|---:|
| ≥3 vb brut | 36,3 % [33,2 ; 39,5] | 31,0 % [28,1 ; 34,1] | −5,2 [−9,6 ; −0,9] |
| ≥3 vb apparié ±10 % [850 ; 1038] | 26,0 % [22,7 ; 29,7] | **12,7 % [10,4 ; 15,4]** | −13,3 [−17,6 ; −9,0] |
| charges tardives | 981/img | 913/img (méd. comm. 944) | — |

**Pourquoi l'appariement change tout.** La charge explique ≥3 vb
(~0,2 pt/draw). B court plus léger (944 vs 1004) : en brut, B est
avantagé avant même le levier, et le Δ masque l'effet réel. À charge
égale, A tombe à 26,0 % (ses images lourdes sortent) et B à 12,7 %
(ses images légères, faciles, sortent) : le Δ vrai est −13,3 pts,
cohérent avec Δdraw −4,4 ms × ~3 pts/ms. Lire le brut (36,3 %) juge
la scène, pas le levier.

**Verdict : la cible est probablement tenue, mais pas verrouillée.**
12,7 % [10,4 ; 15,4] laisse 4,6 pts de marge à la borne haute — une
session. Même résultat deux fois ⇒ crédible. Session 1 : >20 %
(incl. IC haut) ou Δ qui s'effondre ⇒ cible improbable à deux
sessions ; 16–20 % ⇒ tendu, la session 2 doit trancher ; ≤15 %
borne haute ⇒ conforme. Un seul >25 % rend deux ≤20 % improbables
sans cause de mesure identifiée.

| Échec de mesure | Contrôle qui le détecte |
|---|---|
| Charge trop différente | couverture appariée <50 % ⇒ non concluant ; médianes draws/bras |
| Fenêtre tronquée (0452 : 17,7 s < 20 s) | `xbox-window-check` : n≥300, tardif≥100, couverte |
| A1≠A2 (ordre/dérive) | \|A1−A2\| ≥3 vb >5 pts, draws/flip >2 % ⇒ invalide |
| Navigation ratée / scène ≠ | vpad figé, `nav.log`, pixel, charge tardive hors bande |

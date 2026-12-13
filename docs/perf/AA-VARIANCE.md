# AA-VARIANCE — bruit entre sessions, même DLL, aucun run

La DLL `frames-hist-2332` (`fbb1c43f…`) a donné % ≥3 vb = 24,2 / 26,7 / 57,4 /
58,8 selon les sessions (référence historique : 56 %). Tant que ce bruit entre
boots n'est pas chiffré, aucun verdict inter-sessions n'est fiable.
`scripts/xbox-aa-variance.py MANCHE…` agrège les manches A : distribution,
CV, IP95, MDE. Ce document fixe le protocole qui rend le chiffre exploitable.

## Protocole (à exécuter)

- **N = 6 manches** (4 min., 6 visés), 6–8 min chacune, **consécutives sans
  autre équipe entre deux si possible** (tour GTA→LEGO→forge ; sinon noter
  l'écartement) : même DLL `frames-hist-2332` (md5 relu par manche,
  `--strict-md5`), même route, fenêtre marche `ly-` `[t+at+5,0 ; t+at+for]`
  (62 s). Source vb notée par manche (`gap` estimé `round(gap/16,667)` ici ;
  ne pas mélanger exact/estimé dans un même `s`).
- Par manche : n, % ≥3 vb, % ≥4 vb, gap moy., draw moy. Inter-sessions :
  moyenne, `s` (ddof=1), CV, médiane, min/max, IC95 moy. (t, df=N−1),
  **IP95** = moy ± t·s·√(1+1/N) truncatée [0 ; 100] (%), bruit binomial
  intra-manche √(p(1−p)/n) et effet session en excès √(s²−var_intra).
- **Seuil de verdict** : entre sessions indépendantes, un levier n'est
  crédité que si |Δ| dépasse le **MDE80 du design** (α=5 %, puiss. 80 %) :
  MDE = 2,80·s·√(2/m), m = sessions/bras — soit ≈3,96σ à m=1 (le « 2σ » du
  superviseur est donc couvert, et même dépassé). En ABBA intra-session,
  seuil = IC95 Newcombe (`VERDICT-VB`) + garde-fou |A1−A2| ≤ 5 pts
  (`ABBA-SESSIONS`) ; dérive > 5 pts ⇒ verdict invalide. Jamais de
  comparaison de niveaux absolus entre sessions.

## Premier chiffre (manches archivées, imparfait)

Fenêtre marche, source `gap` estimée, md5 homogène `fbb1c43f…` (5/5) :

| Manche A 2332 | n | ≥3 vb | ≥4 vb | gap | draw |
|---|---:|---:|---:|---:|---:|
| `nopace-hist-0124` | 1445 | 24,2 % | 1,7 % | 39,46 ms | 24,14 ms |
| `unifone-hist-2332` | 1472 | 26,7 % | 1,2 % | 38,72 ms | 24,80 ms |
| `finishgate-fix-0038` | 1440 | 24,3 % | 1,9 % | 39,63 ms | 24,91 ms |
| `framebudget-hist-0117` | 1332 | 57,4 % | 1,5 % | 42,72 ms | 25,25 ms |
| `gridanchor-hist-0025` | 1306 | 58,8 % | 3,0 % | 43,68 ms | 26,61 ms |

| Métrique | N=5 moy. | s | CV | IP95 | MDE80 z (m=1) |
|---|---:|---:|---:|---|---:|
| % ≥3 vb | 38,3 pts | 18,13 | 0,47 | [0 ; 93,4] | 71,8 pts |
| % ≥4 vb | 1,85 pts | 0,68 | 0,37 | [0 ; 3,9] | 2,7 pts |
| gap moy. | 40,84 ms | 2,21 | 0,05 | [34,1 ; 47,6] | 8,7 ms |
| draw moy. | 25,14 ms | 0,92 | 0,04 | [22,4 ; 27,9] | 3,6 ms |

Le bruit binomial intra-manche (1,23 pts) est négligeable devant `s` :
99 % est un **effet session** (excès 18,09 pts), distribution **bimodale**
(bas 24–27 %, s=1,41 ; haut 57–59 %, s=0,98 ; écart 33 pts) = deux régimes
de boot. `gap`/`draw` varient peu (CV ≤ 5 %) : le régime bascule 2 vb→3 vb
sans changer le coût — règle déjà posée par `NOPACE-RESULT`. `s`=18,13
mesure un historique à régimes mélangés : le protocole N=6 consécutives
doit donner le `s` à régime fixe.

## 5,8 pts : sessions requises, et meilleur usage du temps

MDE80 non apparié = 2,80·s·√(2/m) ; détecter 5,8 pts exige s ≤ 2,07·√m :

| s (pts) | MDE m=1 | m=2 | m=4 | m=6 | sessions/bras (z) |
|---|---:|---:|---:|---:|---:|
| 18,1 (historique) | 71,8 | 50,8 | 35,9 | 29,3 | **154** |
| 5 | 19,8 | 14,0 | 9,9 | 8,1 | 12 |
| 3 | 11,9 | 8,4 | 5,9 | 4,9 | 5 |
| 2 (intra-groupe) | 7,9 | 5,6 | 4,0 | 3,2 | 2 |

154 sessions/bras (≈19 h/bras) est impraticable : entre sessions
indépendantes, 5,8 pts est **indétectable** à ce régime. D'où :

- **ABBA (960 s, 4 manches) = meilleur usage** : l'effet session commun
  s'annule dans B−A, dérive bornée par |A1−A2| ≤ 5 pts, seuil Newcombe
  poolé ≈2,9 pts < 5,8. BA simple ne contrôle ni ordre ni dérive (filtrage
  grossier seulement).
- **A/A répété** ne sert qu'à calibrer `s` (ce protocole) — jamais à juger
  un levier. Reste σΔ = s(A1−A2) intra-session à chiffrer : seul ABBA
  archivé (`pipecache`, DLL 2155) : |A1−A2| = 13,4 pts, invalide au
  garde-fou 5 pts. Si σΔ ≈ 10 pts persiste, il faudra des ABBA répétés
  (σΔ/√m ≤ 2,07) ou un levier plus gros.

**Conclusion** : lancer N=6 consécutives (`--strict-md5`) pour un `s` à
régime fixe ; d'ici là, tout Δ inter-sessions < ~30 pts sur ≥3 vb est du
bruit, et tout verdict repose sur le Δ intra-session ABBA + cohérence.

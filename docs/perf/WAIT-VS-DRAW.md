# WAIT-VS-DRAW

Session `framebudget-hist-0117` (manche B). **Corr. 13/12 : fenêtre de marche
`ly-` +5,2→+62,2 s, n=1 187** (ci-dessous), pas le log entier (4 173 images,
boot/menus diluent les vb élevés). Anciens 18 % / 8,6 % = log entier.
Moyennes ms draw/wait/submit/total.

| vb (marche) | n | % marche | total moyen ms |
|---:|---:|---:|---:|
| 1 | 83 | 7,0 | — |
| 2 | 439 | 37,0 | — |
| 3 | 347 | 29,2 | — |
| 4 | 206 | 17,4 | — |
| 5 | 97 | 8,2 | — |
| 6–11 | 16 | 1,3 | — |
| **≥4** | **318** | **26,8** | **48,0 (total moyen fenêtre)** |

**3 vb (347, 29,2 % de la marche) : franchissement par le draw** (13,8→21,5 ms,
wait ~21 ms inchangée — cf. moyennes log entier `docs/perf/WAIT-VS-DRAW.md`
racine). **≥4 vb (318, 26,8 %) : stalls d'attente** — la famille attente pèse
autant que le draw en marche et ce sont les images les plus visibles.
37 % seulement à 2 vb : la marche n'est pas à 2 vb par défaut.
**Submit négligeable** : 0,1–0,8 ms.

**Seuil critique.** À 2 vb : 34,4 ms > 33,4 ms ; 2 vblanks valent 33,37 ms. « 100 % ≤33,4 ms » est donc limite même sans défaut. Proposition mesurable : « 0 image ≥3 vb » ou « ≤2 vb + X ms ».

**Référence (`REFERENCE-BAND` `190e3368`, n=4 frames).** Bande maniement
±4,6 ms sur la moyenne. Gap moyen de cette fenêtre : **48,0 ms** contre
**42,12 ± 1,67 ms** sur les quatre manches de référence — écart +5,88 ms,
hors bande (±4,6). À trancher : scène différente (trajet contenu) ou build
(framebudget-hist) différent de la référence.

**Leviers.** 3 vb : unifone/texmemo2/pipecache. ≥4 vb : fifoprio/fifospin/gridanchor/timeres/presentmode. En marche : draw 347 ≈ attente 318 — aucune famille ne domine en nombre ; l'attente domine en sévérité visible.

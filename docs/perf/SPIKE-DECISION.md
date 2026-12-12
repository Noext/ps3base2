# SPIKE-DECISION — tableau officiel spikes/min (analyse, aucun run)

Sources : `SPIKE-NOISE` (`39d010b7`), `SPIKE-MARGIN` (`aaeb0550`).
Baseline : 880 images ≥ 50 ms / 572 s = **92,3/min** (F1 : 63,6/min).
Seuils appariés, log, 95 % : 1 session ÷1,28 (**−22 %**) ;
2 sessions ÷1,19 (**−16 %**). n = 2–4 : ordres de grandeur.

| Levier | Gain/min | % totaux | % F1 | Verdict |
|---|---:|---:|---:|---|
| `finishgate` | 26,5 | −28,7 % | −41,7 % | **1 session** |
| `precreate` | 12,3 | −13,3 % | −19,3 % | 2 sess. / kill-switch |
| `unifone` | 10,4 | −11,3 % | −16,4 % | 2 sess. / kill-switch |
| `texmemo2` | 5,9 | −6,4 % | −9,3 % | sous le bruit (seul) |
| `bindmemo` | 1,6 | −1,7 % | −2,5 % | sous le bruit (seul) |
| Cumul pile | 46,1 | −49,9 % | −72,5 % | **1 session** |

**1 session** : `finishgate` et le cumul dépassent −22 %.
**2 sessions ou kill-switch** : `precreate`, `unifone` (F1 seuls
atteignent −16 % ; en totaux, seul le kill-switch, apparié dans
le boot, les prouve en solo). **Sous le bruit seuls** :
`texmemo2`, `bindmemo` — valeur en pile seulement.

**p99** : sans `frames.bin`, le p99-bloc (~45–50 ms) est une
moyenne de bloc qui masque la queue réelle (vrai p99 mesuré :
77 ms, session frametimeline). Tout verdict p99 sans distribution
par image est **`n/a`**, jamais estimé.

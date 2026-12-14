# CULL25-RESULT — cull 25 % : **modèle réfuté**

> **Corrigé le 14/12 — voir `CANON.md`.** `37,5 ± 1,2` est la moyenne de **deux populations** (2 `stackop` + 3 `stackppu`), jamais « `stackop` 37,5 » : `stackop` = 36,6 (1 run). Les trois `stackppu` ne valent que comme niveau, pas pour l'attribution (2 leviers, `AUDIT-RUNS`).

**Run.** #342 `run-1797209352173669904-389652`, `gta-2118a1502fdd`. Culling actif : `fraction=25,00 %`, `skipped` p50 = 266/1062 (25,02 %), 8,1 sommets/draw.

**Référence.** Tous les `stackop`/`stackppu` de la nuit, p50 dans **leur** bande, 180 s :

| run | build | images | rét. | p50 bande |
|---|---|---:|---:|---:|
| #310 | `stackop-2600` | 4 642 | 47,1 % | 36,6 |
| #327 | `stackop` repl1 | 4 115 | 19,8 % | 38,3 |
| #331 | `stackppu` réf. | 4 359 | 45,2 % | 39,1 |
| #334 | `stackppu` repl1 | 4 693 | 44,2 % | 36,3 |
| #335 | `stackppu` repl2 | 4 319 | 17,9 % | 37,1 |
| **#342** | **cull 25 %** (712–862) | 4 261 | 77,4 % | **41,4** |

**n=5** : moyenne **37,5**, σ **1,18**, min 36,3, max **39,1**. Le « 43,4 » du brief est le p50 **brut** de #327 (38,3 en bande).

**Position.** Cull **41,4** : 3,3 σ au-dessus de la moyenne, **2,3 ms au-dessus du max**. Intervalle 95 % d'un run neuf : 33,9–41,1 (dehors de 0,3 ms) ; la prédiction (37,5−5,3 = **32,2**) est à 9,2 ms de la mesure.

**Erreur.** +2,6 contre 38,8 pour −5,3 prédit ⇒ **+7,9 ms** ; IC 95 % (σ propagé) **±4,6** : exclue de 1,7×, intervalle étroit.

**Verdict.** **Modèle réfuté** (erreur 7,9–9,2 ms, pas ±1,5) ; le cull ne gagne pas 5,3 ms, il coûte 2,6–3,9. **2 runs cull de plus (3 au total)** pour prouver le ralentissement.

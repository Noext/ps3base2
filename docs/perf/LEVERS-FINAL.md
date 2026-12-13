# LEVERS-FINAL — tableau final des leviers

Aucun levier n'est encore prouvé sur la **cadence** (Δgap + ≥3 vb, session propre) ; `mirror-lite` est prouvé sur le **coût** (Δdraw). **Un levier peut être prouvé sur le coût et non prouvé sur la cadence ; les deux ne se confondent pas.** `pipecache` est révisé à **à refaire** le 13/12 (`PIPECACHE-REVISED`, voir ci-dessous). La colonne « valeur Xbox » donne ce que chaque levier vaut réellement sur console, mesuré dans la même session.

| Levier | État | Preuve / chiffre | Valeur réelle sur Xbox |
|---|---|---|---|
| `pipecache` | **À refaire** (révisé 13/12) | Poolé ABBA : Δgap apparié −0,25 ms [−1,27 ; +0,79] nul ; ajusté @1000 Δ +3,2 pts (≥20 s) / −1,9 pt (mi-fenêtre), IC ∋ 0 ou > 0 ; max 581→198 (pic A1 isolé), p99,9 A1 172/B1 139. L'acquis ne tient que B2 exclue. Voir `PIPECACHE-REVISED` | 0 ms de gap compté en poolé ; mécanisme conservé, effet vb/gap non mesuré à charge égale |
| `mirror-lite` | **Coût prouvé, cadence non prouvée** | (a) Coût : mécanisme −4,6 µs/draw, Δdraw **−4,4 ms [−5,2 ; −3,5] prouvé**, jamais inversé, tient au retrait de chaque manche (`MIRROR-ROBUSTNESS`) ; `hash_hit_pct` 99 %, `memo_hits` 11 %. (b) Cadence : ≥3 vb −13,7 pts apparié brut **non acquis**, borné ≈ −6 pts (biais d'ordre A2), Δgap app. −1,5 à −2,6 ms ; ≥4 neutre (+0,3, IC ∋ 0) | Δdraw acquis ; cadence : session propre requise avant comptage |
| `unifone` | Mesuré nul | Δ nul en session | 0 ms |
| `counterbatch` | Mesuré nul | ~15 M d'updates épargnées, Δdraw IC95 inclut 0, compteur actif | 0 ms |
| `nopace` | Mesuré nul | +37 pts ≥3 vb brut, neutre une fois ajusté à charge égale | 0 ms ; la grille d'attente est disculpée |
| `finishgate` | Négatif mesuré | +4,06 ms de gap (IC95 [3,05 ; 5,02]) | Perte nette : à rejeter |
| bundles | Fermé par analyse | Offsets ring incompatibles | 0 ms, voie close |
| replay (command buffers rejouables) | Fermé par analyse | Stabilité 0 | 0 ms, voie close |
| `statememo` | Fermé par analyse | `saved=0` | 0 ms, voie close |
| `pipememo` | Fermé par analyse | Base déjà élaguée | 0 ms, voie close |
| `gridanchor` | Fermé par analyse | Grille déjà précise (<1 ms) | 0 ms, voie close |
| `fifospin` | Fermé par analyse | Code mort (`spins=sleeps=0`) | 0 ms, voie close |
| `ringmap-0455` | Corrompu | Re-map impossible | Injugable : à refaire (`ringmap-fix`) |
| `drawbatch-0329` | Corrompu | Crash / refus pipeline, `merged` non mesuré | Injugable : à refaire (`drawbatch-fix`) |
| `stageu-lite` | En attente | Lot `_STAGEU` isolé, 1–2 µs/draw attendus | Espéré ~1–2 ms/img, non encore mesuré sur Xbox |
| `frustumcull` | En attente | Dépend de `skipped/tested` réel + preuve pixel (200 paires) | ~0–2 ms nets aux parts plausibles (5–15 % hors champ) |
| `drawgroups-fix` | En attente | Mesure seule : part `(vus1+vus2)/total` | 0 ms direct ; tranche la piste des groupes |
| `ringmap-fix` | En attente | À livrer/valider (`fallback=0`, `writes=mapped`) | Inconnu tant que non mesuré |
| `drawbatch-fix` | En attente | À valider (`merged>0`, monde atteint, pixel identique) | Inconnu tant que non mesuré |

## Correction sur `mirror-lite`

L'erreur initiale comparait un **cumul** µs/draw contaminé par l'initialisation (15–16 vs 14,3) à une référence inter-sessions. La mesure valide du **coût** est le **taux fenêtré** `drawprof2 mirror` dans la même session, post-init : **−4,6 µs/draw, Δdraw −4,4 ms [−5,2 ; −3,5], prouvé** (`MIRROR-ROBUSTNESS` : signe jamais inversé, tient au retrait de chaque manche). Pour la **cadence**, le ≥3 vb apparié brut (−13,7 pts, 26,0 % → 12,7 %) n'est plus tenu pour acquis : A2 est atypique (≥3 app. A2 33,2 % vs A1 18,9 %), le résidu de charge ramène le gain à ≈ −6 pts — **non prouvé tant qu'une session propre n'a pas eu lieu**. Le brut ≥3 vb (−5,1 pts) sous-estime par composition (médianes 1004 vs 944) ; l'apparié brut surestime par biais d'ordre : entre les deux, borne ≈ −6 pts. ≥4 vb : neutre confirmé (+0,3 pt, IC inclut 0) — pas de dégradation de queue.

## Conclusion

Prouvé sur le coût : `mirror-lite` seul = **Δdraw −4,4 ms [−5,2 ; −3,5]** ; Δgap apparié négatif (−1,5 à −2,6 ms) mais cadence non prouvée (≥3 vb borné ≈ −6 pts, session propre requise) — **0 ms de gap compté au budget cadence tant que la session propre n'a pas tranché**. `pipecache` révisé à 0 ms compté en poolé (`PIPECACHE-REVISED` : ne plus compter ses anciens −1,83 ms ; fonctionne mécaniquement, aucun effet démontré à charge égale — livrable sans risque, hors budget). Avec `stageu-lite` (1–2) et `frustumcull` (1–2) si confirmés, et si la cadence `mirror-lite` se confirme : **6,4–8,4 ms**, sous la fourchette 9–16 ms requise pour ≤5 % d'images ≥3 vb — le jalon exige un levier supplémentaire ou une cible révisée.

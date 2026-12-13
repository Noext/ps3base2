# LEVERS-FINAL — tableau final des leviers

Un seul levier est prouvé sur Xbox (`mirror-lite`, 2 plans) ; `pipecache` est révisé à **à refaire** le 13/12 (`PIPECACHE-REVISED`, voir ci-dessous). La colonne « valeur Xbox » donne ce que chaque levier vaut réellement sur console, mesuré dans la même session.

| Levier | État | Preuve / chiffre | Valeur réelle sur Xbox |
|---|---|---|---|
| `pipecache` | **À refaire** (révisé 13/12) | Poolé ABBA : Δgap apparié −0,25 ms [−1,27 ; +0,79] nul ; ajusté @1000 Δ +3,2 pts (≥20 s) / −1,9 pt (mi-fenêtre), IC ∋ 0 ou > 0 ; max 581→198 (pic A1 isolé), p99,9 A1 172/B1 139. L'acquis ne tient que B2 exclue. Voir `PIPECACHE-REVISED` | 0 ms prouvé en poolé ; mécanisme conservé, effet vb/gap non mesuré à charge égale |
| `mirror-lite` | **Prouvé (2 plans)** | Mécanisme −4,6 µs/draw, Δdraw −4,37 ms (`drawprof2 mirror`, même session, post-init) ; vb apparié ±10 % ≥3 vb 26,0 % → 12,7 %, Δ −13,3 pts [−17,6 ; −9,0] (attendu −14,4 = 3,3 pts/ms × −4,37 ms) ; `hash_hit_pct` 99 %, `memo_hits` 11 % ; ≥4 vb brut +1,7 pt, apparié neutre +0,5 [−1,3 ; +2,2] | Gain acquis : à conserver |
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

L'erreur initiale comparait un **cumul** µs/draw contaminé par l'initialisation (15–16 vs 14,3) à une référence inter-sessions. La mesure valide est le **taux fenêtré** `drawprof2 mirror` dans la même session, post-init : **−4,6 µs/draw, Δdraw −4,37 ms, prouvé**. Le vb apparié ±10 % confirme : ≥3 vb 26,0 % → 12,7 %, Δ −13,3 pts [−17,6 ; −9,0], cohérent avec les −14,4 pts attendus (3,3 pts/ms × −4,37 ms). Le brut ≥3 vb (Δ −5,2 pts) sous-estime par composition (médianes draws 1004 vs 944) : seul l'apparié fait foi. ≥4 vb : +1,7 pt brut, neutre apparié (+0,5 [−1,3 ; +2,2]) — pas de dégradation de queue.

## Conclusion

Prouvé : `mirror-lite` seul = **draw −4,29 ms, gap −1,95 ms** (Δdraw −4,37 ms en taux fenêtré `drawprof2 mirror`), ≥3 vb apparié 26,0→12,7 % (`pipecache` révisé à 0 ms prouvé en poolé, `PIPECACHE-REVISED` : ne plus compter ses anciens −1,83 ms ; fonctionne mécaniquement, aucun effet démontré à charge égale — livrable sans risque, hors budget). Avec `stageu-lite` (1–2) et `frustumcull` (1–2) si confirmés : **6,4–8,4 ms**, sous la fourchette 9–16 ms requise pour ≤5 % d'images ≥3 vb — le jalon exige un levier supplémentaire ou une cible révisée.

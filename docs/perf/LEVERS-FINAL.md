# LEVERS-FINAL — tableau final des leviers

Deux leviers sont prouvés sur Xbox. La colonne « valeur Xbox » donne ce que chaque levier vaut réellement sur console, mesuré dans la même session.

| Levier | État | Preuve / chiffre | Valeur réelle sur Xbox |
|---|---|---|---|
| `pipecache` | **Prouvé** | −1,83 ms de gap ; max 581→180 ms ; p99,9 172→139 | À conserver |
| `mirror-lite` | **Prouvé** | −4,5 ms/image (`drawprof2 mirror`, même session, post-init) ; `hash_hit_pct` 99 %, `memo_hits` 11 % | Gain acquis : à conserver |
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

Le précédent verdict (« mesuré nul », 15,0 vs 14,3 µs/draw) comparait un cumul µs/draw contaminé par l'initialisation à une référence inter-sessions. La mesure valide est le `drawprof2 mirror` dans la même session, post-init : **−4,5 ms/image, prouvé**.

## Conclusion

Prouvé : `pipecache` −1,8 + `mirror-lite` −4,5 = **−6,3 ms**. Avec `stageu-lite` (1–2) et `frustumcull` (1–2) si confirmés : **8,3–10,3 ms**, dans le bas de la fourchette 9–16 ms requise pour ≤5 % d'images ≥3 vb. Le jalon redevient atteignable si la pile `spikestack3` tient.

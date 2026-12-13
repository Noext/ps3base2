# LEVERS-FINAL — tableau final des leviers

Un seul levier est prouvé sur Xbox. Les autres sont mesurés nuls ou négatifs, fermés par l'analyse, corrompus et à refaire, ou encore en attente de mesure. La colonne « valeur Xbox » donne ce que chaque levier vaut réellement sur console — pas ce que le banc promettait : plusieurs gains de banc (RADV) ne se sont pas transférés sur D3D12.

| Levier | État | Preuve / chiffre | Valeur réelle sur Xbox |
|---|---|---|---|
| `pipecache` | **Prouvé** | −1,83 ms de gap ; max 581→180 ms ; p99,9 172→139 | Seul gain acquis : à conserver |
| `unifone` | Mesuré nul | Δ nul en session | 0 ms |
| `counterbatch` | Mesuré nul | ~15 M d'updates épargnées, Δdraw IC95 inclut 0, compteur actif | 0 ms |
| `mirror-lite` | Mesuré nul | 15,0 vs 14,3 µs/draw (+0,7) ; `hash_hit_pct` 99 %, mécanisme actif | ≈0, légèrement négatif ; le gain de banc RADV ne transfère pas sur D3D12 |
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

## Conclusion

Si tout ce qui reste réussit — `stageu-lite`, `frustumcull`, `ringmap-fix`, `drawbatch-fix` — la somme réaliste est de **4–6 ms**, contre **9–16 ms requis** pour tenir ≤5 % d'images à ≥3 vb. L'écart ne se comble pas par des micro-leviers : il faut accepter un écart visuel ou réviser la cible.

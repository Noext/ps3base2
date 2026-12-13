# LEVERS-FINAL — tableau final des leviers

Premier levier **image identique** prouvé sur la **cadence**, sur deux sessions : `-O3` (voir ci-dessous). Le reste tient toujours : la famille mirror/pipe est **close au verdict à l'œil (13/12, Maxime, juge final)** : `mirror-vb2-0902`, `mirrorwin-0816`, `mirrorpipepre-0822` joués, aucune différence visible (`FAMILY-MIRROR-CLOSED`). **Un levier peut être prouvé sur le coût et non prouvé sur la cadence ; les deux ne se confondent pas** — et un coût prouvé ne vaut pas une soumission. La colonne « valeur Xbox » donne ce que chaque levier vaut réellement sur console, mesuré dans la même session.

| Levier | État | Preuve / chiffre | Valeur réelle sur Xbox |
|---|---|---|---|
| `-O3` (runtime + PPU) | **Acquis** — image identique, 2 sessions | p50 41,4 → 39,46 (`opt3-2100`) → **36,74 ms** (`opt3b-2200`) ; ≤33,4 ms 25,35 %, ≥50 ms 2,28 %, fps 25,72 (n=10 864, `device_lost=0`, monde atteint) ; critère pré-enregistré p50 ≤ 40 ms **et** pics ≤ 2,5 % tenu deux fois | **≈4,7 ms de p50 acquis** |
| `pipecache` | **Clos — famille mirror/pipe** (`FAMILY-MIRROR-CLOSED`, 13/12) | Poolé ABBA : Δgap apparié −0,25 ms [−1,27 ; +0,79] nul (`PIPECACHE-REVISED`) ; retiré des candidats, plus aucune soumission | 0 ms, non livrable comme gain |
| `mirror-lite` (+ `mirrorwin`, `mirrorpipepre`, `mirrormap`) | **Clos — joué, aucune différence visible** (`FAMILY-MIRROR-CLOSED`, 13/12) | Coût vrai : Δdraw −4,4 ms [−5,2 ; −3,5] (`MIRROR-ROBUSTNESS`) ; cadence : verdict à l'œil — `mirror-vb2-0902` / `mirrorwin-0816` / `mirrorpipepre-0822` joués sans effet | 0 ms de cadence ; coût seul, ne se soumet plus |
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
| `stageu-lite` | **Clos — famille mirror/pipe** (`FAMILY-MIRROR-CLOSED`, 13/12) | Micro-levier d'accompagnement de `mirror-lite`, retiré des candidats | 0 ms compté |
| `frustumcull` | En attente | Dépend de `skipped/tested` réel + preuve pixel (200 paires) | ~0–2 ms nets aux parts plausibles (5–15 % hors champ) |
| `drawgroups-fix` | En attente | Mesure seule : part `(vus1+vus2)/total` | 0 ms direct ; tranche la piste des groupes |
| `ringmap-fix` | En attente | À livrer/valider (`fallback=0`, `writes=mapped`) | Inconnu tant que non mesuré |
| `drawbatch-fix` | En attente | À valider (`merged>0`, monde atteint, pixel identique) | Inconnu tant que non mesuré |

## Clôture `mirror-lite` (13/12)

Le Δdraw −4,4 ms [−5,2 ; −3,5] (`MIRROR-ROBUSTNESS`) reste un fait de **coût** ; il ne vaut pas de cadence. Trois variantes de la famille ont été **jouées par Maxime** (`mirror-vb2-0902`, `mirrorwin-0816`, `mirrorpipepre-0822`) : même verdict à l'œil, **aucune différence visible**. La famille mirror/pipe est close (`FAMILY-MIRROR-CLOSED`) : `mirror-lite`, `winlite`, `stageu-lite`, `pipepre`, `pipecache`, `mirrormap`, `spikestack*`, `stack-pdb` ne sont plus des candidats, même si un chiffre de mécanisme est bon. L'ancienne lecture « session propre requise » est caduque : le juge a tranché en jouant.

## Conclusion

**Cumul image identique : `-O3` ≈ 4,7 ms de p50 (mesuré) + `storefast2` et GPR en locaux (en file).** `-O3` est le premier levier image identique validé sur deux sessions depuis le début ; il reste ~2,7 ms à gagner pour p50 ≤ 33,4 ms. Sur le coût seul et hors image identique, `mirror-lite` = Δdraw −4,4 ms — fait clos, sans valeur de livraison ; `pipecache` : 0 ms compté en poolé (`PIPECACHE-REVISED`). L'ancien jalon ≤5 % (9–16 ms) reste hors de portée par les micro-leviers ; seuls des prototypes d'architecture (`QUEUE-GTA-ARCH-ONLY`) peuvent encore avancer.

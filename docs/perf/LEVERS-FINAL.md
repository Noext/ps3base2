# LEVERS-FINAL — tableau final des leviers

Aucun levier **image identique** n'est validé de bout en bout. `-O3` réduit la médiane de ≈**3,5 ms** (8 %), images identiques, mais les pics ≥60 ms restent à 11/min : il est conservé dans la base parce qu'il ne coûte rien, ce n'est pas une victoire. Le reste tient toujours : la famille mirror/pipe est **close au verdict à l'œil (13/12, Maxime, juge final)** : `mirror-vb2-0902`, `mirrorwin-0816`, `mirrorpipepre-0822` joués, aucune différence visible (`FAMILY-MIRROR-CLOSED`). **Un levier peut être prouvé sur le coût et non prouvé sur la cadence ; les deux ne se confondent pas** — et un coût prouvé ne vaut pas une soumission. La colonne « valeur Xbox » donne ce que chaque levier vaut réellement sur console, mesuré dans la même session.

| Levier | État | Preuve / chiffre | Valeur réelle sur Xbox |
|---|---|---|---|
| `-O3` (runtime + PPU) | **Dans la base — non validé (médiane seule)** | p50 42,6 → **39,1 ms** (≈3,5 ms, 8 %), p95 45,2, p99 54,0, ≤33,4 ms 3 %, ≥50 ms 21/min, ≥60 ms 11/min (base : 48 et 11/min) ; 25,3 img/s ; images identiques ; pics ≥60 ms **inchangés** | ≈3,5 ms de médiane, aucun gain sur les pics |
| `pipecache` | **Clos — famille mirror/pipe** (`FAMILY-MIRROR-CLOSED`, 13/12) | Poolé ABBA : Δgap apparié −0,25 ms [−1,27 ; +0,79] nul (`PIPECACHE-REVISED`) ; retiré des candidats, plus aucune soumission | 0 ms, non livrable comme gain |
| `storefast2` | **Rejeté — régression médiane et pics** (`STOREFAST2-RESULT`) | n=3 561, monde atteint, pas de gel ; **19,8 fps** ; p50 **49,9 ms** (base `lwmux-wake1` 42,6 ; `opt3b` 39,1) ; ≥50 ms **587/min** (48 / 21) ; ≥60 ms **41/min** (11 / 11) ; ≤33,4 ms 0 % ; max 129 ms | 0 ms ; ferme la **famille chemin mémoire rapide** (`storefast-1810` gel, `storefast2-2045` régression) ; `stackos-2500` et `stack3-2700` condamnées par construction |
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

**Cumul image identique : 0 ms validé de bout en bout.** `-O3` donne ≈3,5 ms de médiane (8 %), images identiques, mais les pics ≥60 ms ne bougent pas (11/min avant comme après) : il reste dans la base parce qu'il ne coûte rien, pas comme victoire. Règle de validation : un levier est validé quand l'OSD de fin de run est meilleur **et** que les pics baissent ; un écart de médiane seul ne valide rien (intervalles entre `wgpu: submit(frame): enter`, 180 dernières secondes). Le chemin mémoire est **clos** : `storefast-1810` gèle, `storefast2-2045` régresse (p50 49,9 ms contre 42,6 / 39,1 ; 587 et 41 pics ≥50/≥60 ms par minute contre 48/21 et 11/11), et `stackos-2500` (O3+mémoire) comme `stack3-2700` (O3+GPR+mémoire) sont **condamnées par construction** — ne jamais les soumettre. **Le seul levier image identique encore vivant est le travail par instruction hors mémoire (`-O3` médiane ≈3,5 ms, GPR en locaux en mesure)** ; il manque ≈5,7 ms pour p50 ≤ 33,4 ms. Sur le coût seul et hors image identique, `mirror-lite` = Δdraw −4,4 ms — fait clos, sans valeur de livraison ; `pipecache` : 0 ms compté en poolé (`PIPECACHE-REVISED`). L'ancien jalon ≤5 % (9–16 ms) reste hors de portée par les micro-leviers ; seuls des prototypes d'architecture (`QUEUE-GTA-ARCH-ONLY`) peuvent encore avancer.

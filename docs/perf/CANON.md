# CANON — chiffres de référence (14/12)

**Règle de lecture : deux colonnes qui ne se mélangent jamais dans une phrase.**

- **p50 brut** : méthode du superviseur — intervalles `wgpu: submit(frame): enter`, fenêtre 180 s, run entier. Valide avant comme après `a9c133c5` ; comparable seulement à **contenu et lift identiques**.
- **p50 bande** : sélection `draws/image` **par image** (950–1 150), rétention ≥ 20 %, outil `a9c133c5` ou ultérieur. Seule valeur comparable entre contenus différents. Toute « bande » antérieure à `a9c133c5` est **invalide** (moyenne de 8 intervalles).
- **Lift** : 63,6 Mo = `.text` `e2cc63e7` (build de 21:03) ; 72,0 Mo = lift régénéré, `.text` `90ae4461`. Ne jamais apparier les deux.
- `37,5 ± 1,2` = moyenne de famille (2 `stackop` + 3 `stackppu`), **pas** `stackop` ; `37,5 ± 3,6` = les 3 `stackppu` seuls.
- `38,1 → 38,7` (`LIMITER`) = moyennes de runs de 400 s, pas des p50 de 180 s.

Détail des divergences : `AUDIT-CHIFFRES.md`.

| build | p50 brut | p50 bande | runs | run (source) | statut |
|---|---:|---:|---:|---|---|
| `gta-76ae94483762` vanilla 21:03 | 41,4 | 40,1 | 1 | #302 | valide, **lift 63,6** — ne pas appareiller |
| `gta-d2bac1f32b5f` base A | 43,7 | 39,5 | 1 | #323 | non interprétable (2 `lego`) |
| `gta-f882bc03603b` base B | 48,9 | 42,2 | 1 | #324 | non interprétable (rét. 11,4 %) |
| `stackop-2600` | 38,3 | **36,6** | 1 | #310 | valide |
| `gta-40f2084188d6` stackop repl1 | 43,4 | 38,3 | 1 | #327 | non interprétable (rét. 19,8 %) |
| `opt3b-2200` (-O3) | 39,2 | 37,7 | 1 | #259 | valide |
| `ppureg2-2400` (GPR) | 38,7 | 37,9 | 1 | #269 | valide |
| `gta-76c510789414` stackppu | 40,8 | 39,1 | 1 | #331 | niveau valide, attribution nulle (2 leviers) |
| `gta-b7f244d62dc2` stackppu repl1 | 38,0 | 36,3 | 1 | #334 | idem |
| `gta-a45f11f7b7fb` stackppu repl2 | 41,1 | 37,1 | 1 | #335 | idem + rét. 17,9 % |
| `gta-5f88d226` drawfast | 42,6 | 40,7 | 1 | #318 | valide |
| `gta-ea91273a` audiooff | 40,6 | 39,7 | 1 | #303 | valide, non fidèle |
| `gta-2dc2ca3f` memmove | 42,0 | 39,5 | 1 | #329 | valide |
| `gta-ff21b89e` ffifast | 44,9 | 38,4 | 1 | #321 | **invalide (outil)** : compteurs 0, rét. 19,6 % |
| `gta-2118a150` cull 25 % (bande 712–862) | n.d. | 41,4 | 1 | #342 | valide, bande 0,75× |
| `gta-9ee67092` SSBO | 224,6 | — | 1 | #339 | invalide (4 fps) |

*n = 1 partout : aucun écart < 3 ms n'est prouvé (`NOISE-BAND`).*

**Documents corrigés le 14/12** (une ligne en tête de chacun) : `BILAN-0030`,
`CONTENT-NORMALIZED`, `CONTENT-NORMALIZED-V2`, `REANALYSE-ARCHIVES`,
`ADDITIVITY`, `CULL25-RESULT`, `STACKPPU-ARM`, `DECISION`, `METHODE-MESURE`,
`REGISTRE`, `SYNTHESE-NUIT`, `INDEX`.

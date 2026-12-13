# SPIKE-PROFILE — pics `record` : un draw, pas une classe

Archives relues sans run : `drawgroups-0152/B`, `framebudget-hist/B`,
`mirror-lite` ; `drawbatch` avorté pré-monde (0 compteur). Aucune
n'enregistre l'identité d'un draw lent : `drawgroups` = marges
taille/60 images (distance 100 % inconnue), `frametimeline` =
agrégats/image, `framebudget` = top1/top5 sans `DrawInputs`,
`slowdraw` = 0 ligne. Topologie, passe, instanciation, premier usage,
upload index : non mesurés.

| Archive | Fenêtre | Extrêmes | top1 | Exclu |
|---|---|---|---|---|
| framebudget/B | marche, n=1 187 | 8 `draw>50` | 6/8 à 57–85 % | submit ≤1,1 ms, pipes 0 |
| drawgroups/B | 53×60 img | 23–27 ms/img stables | marges stables | tex ≤0,5 ms aux extrêmes |
| mirror-lite | 4 bras | 156 `draw>50` | n/a | stageu/submit ≈ normaux |
| drawbatch/B | avorté | — | — | 0 compteur |

Signature négative seule. Aux extrêmes, un seul
`draw()` paie 74–85 % (f3279 : 130,5/153,8 ms, 1 001 draws
normaux) ; en régime normal ce rang vaut déjà 3 ou 12 ms
(436/733 images), donc extrême = draw récurrent ×3–11. Isolé (7/8),
dispersé t=109–150 s, sans pipeline ni texture ni submit anormal.
Aucune signature positive (shader, objet, passe) n'est lisible.

**Verdict : aucun levier avant sonde par draw.** Borne si top1
retombait au récurrent : −26 à −118 ms, 1–4/6 extrêmes
repassent <50 ms selon plafond 12/3 ms (≈0,3 ms/img, fort en p99) ;
risque maximal : cause inconnue. Préalable : `slowdraw` étendu
(topologie, cible/zeta, premier-usage, upload, rang ; coût connu).
Présentation d'abord (`VARIANCE-TARGET`).

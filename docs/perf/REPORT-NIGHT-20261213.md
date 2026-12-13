⚠ SNAPSHOT DATÉ — ne pas utiliser comme état courant ; voir STATE-0800.md / DELIVERABLE-V2.md
# REPORT-NIGHT-20261213 — nuit du 12 au 13 décembre

## Chronologie

Recadrage « zéro spike » : objectif abandonné, cibles = mécanismes
mesurables. Candidates jugées au fps gelées ; plan anti-spikes écrit.
Sessions : A/A apparié (bruit de fond), `pollless` rejeté (226 vs 48
spikes/min), ABBA `pipecache` invalidé pour équité (B2 : scène
divergée) mais mécanisme confirmé sur manches propres. Découvertes de
mesure : spikes/min plus bruité que Δgap/fps ; uploads réfutés ;
résiduel non attribué. Outillage produit : `xbox-mechanism`,
`xbox-mechanism-verdict` (+`--arms`/`--exclude`), `slowdraw_report`.

## Prouvé

Pipecache : max 581→180 ms, p99.9 172→139 ms, Δgap −1,83 ms/image,
IC95 [−3,19 ; −0,66] — chiffre rétracté le 13/12 — voir PIPECACHE-REVISED.md. Cache correct (survit entre boots) mais non
représentatif : 7 nouveaux états.

## Réfuté

Uploads de textures (83–95 % des spikes sans upload, r = +0,01),
GC/alloc/I/O, chunk, bruit d'ordre fixe.

## Manque

Attribution du résidu +11…+21 ms sur images lentes (`framebudget`),
`finishgate` instrumenté, verdict final de pile.

## Leçons

Un seul changement par variante ; mesurer le mécanisme, pas le total ;
exclure les manches à `draws/flip` > 12 % ; ne jamais conclure sur
spikes/min seul.

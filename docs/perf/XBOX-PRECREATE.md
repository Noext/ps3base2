# XBOX-PRECREATE — pré-création des pipelines au chargement

## Mécanisme

`pipeline_for` crée modules et pipelines au premier draw (médiane
139–144 ms, max ~700 ms ; 59/61 dumps à ±1,5 s d’un draw ≥100 ms).
`precreate_at_load()` (fin de `init()`, avant le premier draw) rejoue la
même fonction pour chaque clé complète du plan : device et `pipe_layout`
existent, les mots arrivent de `wgpu-words.bin` (append au premier usage
par hash programme, chargé au boot), l’état vient de la clé (formats,
blend, depth, bias, inputs). Sur le thread d’init, pas le RSX.
Kill-switch `PS3BASE_PRECREATE=0`.

## Pourquoi le plan restait vide

`std::rename` (CRT Windows) refuse d’écraser la destination : dès que
`wgpu-pipeplan.bin` existait, toute sauvegarde échouait en silence.
Correctif : `std::filesystem::rename` (+ repli remove/retry),
`create_directories("shader_cache")` et journalisation de tout échec.
Égalité `PipeKey` aussi par champ : le padding de queue est indéfini
(clang y laisse des octets d’alias).

## Couvert / reste on-demand

Couvert : clé dont les deux programmes ont leurs mots persistés.
On-demand : clé jamais vue, programme sans mots, premier lancement,
mot corrompu — `pipeline_for` inchangé en repli.

## Risque

Aucun changement de rendu : mêmes pipelines, créés plus tôt. Une clé
dont les formats liés diffèrent reste créée à la demande. Mots périmés :
premier mot gagnant, création refusée capturée, repli on-demand.

## Signature attendue (2ᵉ lancement)

Boot : `precreate: N pipelines created at load`, plat dès le menu,
`SLOWCREATE pipeline` absent en marche, 0 dump corrélé, `created` stable.

# VARIANT-LODCULL — ÉTUDE SEULE — aucune session, hors pile, accord de Maxime requis

Prototype **désactivé par défaut**, branche `perf/lodcull` depuis
`76ae9448` (= `c36ba73b`), commit `9b994ff5`. Un seul fichier touché :
`runtime/src/gpu/rsx_renderer.cpp` (+60 l.). **Aucune session Xbox,
aucune console, aucune place dans la pile anti-spike** : supprimer des
draws change ce que le jeu affiche, et la règle du projet est la
fidélité — on optimise le runtime, pas le rendu. Décision produit en
attente de Maxime. Build bac neuf POSIX : recette corrigée
(`toolchain-posix.cmake`, GCC 14-posix, `poll_wait.h` build-local
`d213cbd5…`), `PS3BASE_BUILD_ID=lodcull-0145`, `strip --strip-all`.

## Mécanisme

Dans `draw()`, juste après `vcount = vmax - vmin + 1` et **avant**
tout bind de texture, décodage vertex ou lookup pipeline :

- seuil `PS3BASE_LODCULL_MIN_VERTS` (défaut **0 = aucun filtrage**,
  historique exact ; valeurs testables 16/32/64/128) : les draws dont
  le span de vertices est sous le seuil sont **sautés** (`return
  skip(__LINE__)`) — pas de fusion (plus risquée, pas plus simple) ;
- kill-switch `PS3BASE_LODCULL=0` = historique exact même avec un
  seuil posé ;
- garde-fou : jamais filtré un draw qui écrit dans la cible
  principale (`colors[0]->main`) avec un blend non trivial (blend
  activé, facteurs ≠ ONE/ZERO, équation ≠ ADD, logic op) — protège
  effets et UI ; un prepass depth-only (masque couleur 0) n’est jamais
  filtré non plus ;
- compteurs par fenêtre de 1000 draws sous seuil :
  `lodcull: skipped=N kept=N threshold=… guarded=N`
  (`kept` = sous-seuil gardés par le garde-fou).

## Ce qui serait retiré visuellement

Les petits draws opaques hors cible principale en dessous du seuil :
détail lointain, petits props, géométrie fine de fond. Le garde-fou
exclut les transparents/UI/composites principaux, mais un seuil à 128
peut encore faire disparaître des détails visibles à l’écart — d’où
le statut étude-seule : l’écart est à juger sur captures, pas sur
compteurs.

## Critère (si, et seulement si, Maxime autorise)

- Captures obligatoires **t0/t30/t60** comparées à la référence
  (`76ae9448` / witness) : toute régression visuelle visible =
  **rejet**, sans discussion ;
- `draws/image` −X % et `gap` −Y ms mesurés (même séquence, même
  session), p99.9 en baisse, avec X/Y consignés par seuil
  (16/32/64/128) ;
- `lodcull: skipped=` cohérent avec la baisse de `draws/image`
  (`frames.bin` GFRM1) : si les compteurs ne se recouvrent pas, le
  gain est ailleurs et la fiche est fausse.

## Note pour Maxime (10 lignes)

> Bloc à copier tel quel — décision sur l’écart visuel, pas sur le code.
>
> 1. Sujet : étude LOD cull — retirer des draws pour tenir les 33,4 ms, prototype désactivé, aucune session lancée.
> 2. Contexte DRAWS-MODEL : ≈700 draws tiennent en 33,4 ms, l’image médiane en fait 1049 → il faut retirer 27 à 35 % des draws.
> 3. Seuil testable : PS3BASE_LODCULL_MIN_VERTS=16/32/64/128 saute les draws opaques sous le seuil, hors cible principale et hors blend non trivial.
> 4. Garde-fous : UI/effets protégés (blend non trivial, cible principale, prepass depth), kill-switch PS3BASE_LODCULL=0 = historique exact.
> 5. Gain estimé à 32–64 verts : de l’ordre de −10 à −25 % de draws/image, soit ≈−3 à −8 ms de gap sur la médiane (b≈24 µs/draw) — à mesurer, pas promis.
> 6. Écart visuel attendu : pop-in et perte de détail lointain (props, géométrie fine) ; aucun effet garanti nul sans captures.
> 7. Fiche : docs/perf/VARIANT-LODCULL.md (branche perf/lodcull, commit 9b994ff5, base 76ae9448) — étude seule, hors pile anti-spike.
> 8. Compteurs prévus : `lodcull: skipped=N kept=N threshold=… guarded=N` par fenêtre de 1000 draws sous seuil.
> 9. captures avant/après à produire **uniquement** si Maxime autorise une session de comparaison (t0/t30/t60 vs référence).
> 10. Décision demandée : autoriser ou non une session de comparaison captures ; sans accord, le prototype reste figé et désactivé.

## Paquet

`_candidates/gta/lodcull-0145.dll/.json` marqués `etude-seule`
(aucune session, hors pile) : préflight gta OK attendu (12 DLL,
KERNEL32=77, GCC 14-posix) — voir le JSON compagnon pour md5/taille
relus en flux. Chaînes attendues : `lodcull: skipped=`,
`PS3BASE_LODCULL_MIN_VERTS`, `PS3BASE_LODCULL`.

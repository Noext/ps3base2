# PIXEL-CAMPAIGN — preuve ON/OFF ≥200 paires (`frustumcull`/`smallcull`)

Outil : `scripts/xbox-pixel-campaign.sh` (+ copie
`ps3base2/scripts/`). Déploie une DLL unique (md5 prouvé) ;
seule la sentinelle du levier change entre manches (`frustumcull`
0/1, `smallcull` 0/16/32, relue *put*+*get*). Puis
`xbox-pixel-proof.py --pairs <ON> <OFF> --min 200` (`PIXEL-PROOF.md`).

Par manche : purge prouvée (manche 1 seule) → nav vpad → marche,
captures à intervalles fixes (200 × 0,2 s = 40 s) nommées
`img-0001.png`…`img-0200.png`, même vpad, même seed → armement exigé
(`tested/skipped/us>0`, sinon INVALIDE code 4).

Verdicts : 0 `preuve OK` ; 1 `divergent` (levier fautif **ou**
scène non déterministe — même signature) ; 2 `preuve insuffisante`
(<200 paires appariées : rien n'est prouvé) ; 3 restauration KO ;
4 manche invalide. Refus de conclure sous le seuil.

Pièges : scène non déterministe, captures décalées (le rang vient
de l'ordre d'horloge, jamais d'une renumérotation), levier non
armé, overlay écran (`fps_overlay=0`). Le déterminisme n'est pas
contrôlé à part : l'égalité stricte elle-même le vérifie — toute
divergence rend `divergent`, le signal attendu.

200 paires : un cull faux mais rare échappe à 3 captures ; 40 s de
marche traversent les zones où le levier saute.

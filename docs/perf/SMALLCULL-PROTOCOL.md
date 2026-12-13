# SMALLCULL-PROTOCOL — preuve d'invisibilité de `smallcull-0502`

`smallcull-0502` (md5 `74bc60a6d4e26822c0b495fe09cd1691`, 63 594 496 o), désactivé par défaut, levier **visuel** tant que non prouvé invisible (`VARIANT-SMALLCULL.md`, rigueur `PIXEL-PROOF.md`).

## Séquence

Même DLL/seed/trajet ; ≥200 captures/boot ; un boot par valeur via sentinelle `LocalState\smallcull` (sans rebuild) : `0`, `16`, puis `32` si 16 passe. Log : `smallcull -> …=<seuil>`. Fenêtre 60 presents : `smallcull: skipped/kept/verts_max/skipped_us/kept_us/thresh`, `thresh`=sentinelle, `verts_max<thresh`, `skipped+kept` cohérent, `skipped>0`+`skipped_us>0` (sinon manche invalide).

## Critère

`xbox-pixel-proof.py DIR_ON DIR_OFF`, égalité stricte, zéro tolérance. `preuve OK` (0 pixel différent sur 200 images) ⇒ invisible, utilisable à ce seuil. Tout `divergent` ⇒ rejet immédiat, levier visuel hors périmètre sans accord de Maxime. `preuve insuffisante` (<200, manquante/indécodable) ⇒ ne rien conclure. 16 prouvé ≠ 32.

## Gardes, non-couvert

Sautés seulement : cible principale unique, blend opaque trivial, masque plein, ni alpha-test/stencil/query, triangles seuls, non plein écran, blacklist UI, sans glyphe. Sinon : écriture ailleurs (offscreen/prepass), état modifié (alpha-test/stencil) ou image changée (UI/composite). `vcount` est heuristique : un grand triangle de 3 sommets les passe, d'où la preuve empirique.

## Gain

`ms/image = skipped_us/60/1000` (jusqu'à décision ; net = Δ draw `frames.bin`, plafond drawgroups <64 sommets ≈7,345 ms/image). Effet : `% ≥3 vb` ajusté @1000 (`LOAD-ADJUSTED.md`) ; ≤5 % exige 9–16 ms cumulés (`VB-SAVING-SIM`).

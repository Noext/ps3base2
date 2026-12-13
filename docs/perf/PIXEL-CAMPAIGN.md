# PIXEL-CAMPAIGN — preuve ON/OFF ≥200 paires (`frustumcull`/`smallcull`)

Outil : `scripts/xbox-pixel-campaign.sh` (+ copie `ps3base2/scripts/`).
DLL unique déployée (md5 prouvé) ; seule la sentinelle change entre
manches. Puis `xbox-pixel-proof.py --pairs <ON> <OFF> --min 200`.

Deux modes (`--sentinel <nom> --mode presence|value --values 0,16,32`) :
*presence* — `frustumcull_on` vide déposé = ON, retiré = OFF (build
`frustumcull-sentinel-0555`) ; *value* — entier relu *put*+*get*
(`smallcull` 0/16/32, `frustumcull` legacy 0/1). Défauts du levier.

Par manche : purge prouvée (manche 1 seule) → nav vpad → **ligne de
boot vérifiée dans `grove-start.log` avant toute capture**
(`sentinel=found|absent … mode=ON|OFF` ; mismatch ⇒ manche abandonnée
code 4, 0 capture) → captures à intervalles fixes (200 × 0,2 s =
40 s) `img-0001.png`…`img-0200.png`, même vpad/seed → armement exigé
(`tested/skipped/us>0`, sinon code 4).

Verdicts : 0 `preuve OK` ; 1 `divergent` (levier fautif **ou** scène
non déterministe) ; 2 `preuve insuffisante` (<200 paires) ; 3
restauration KO ; 4 manche invalide. Le déterminisme est vérifié par
l'égalité stricte elle-même. Pièges : captures décalées (rang =
ordre d'horloge), ON silencieusement OFF (d'où le contrôle avant
captures), overlay (`fps_overlay=0`).

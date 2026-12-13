# PIXEL-PROOF — preuve d'activation de `frustumcull`

Outil : `scripts/xbox-pixel-proof.py DIR_ON DIR_OFF` (copie durable
`ps3base2/scripts/`). Lecture seule, aucun run.

Protocole : captures **même seed, même trajet, même build**, culling
ON vs OFF. **≥200 paires** par index (ou `--pairs` par nom). Chaque
paire : **égalité stricte bit à bit** — octets égaux, ou pixels
décodés égaux si l'encodage diffère. Un pixel différent suffit.

Verdicts : `preuve OK` (exit 0, seuil atteint, zéro écart) ;
`divergent` (exit 1) ; `preuve insuffisante` (exit 2 : <200 paires,
manquante ou indécodable — jamais conclure sous le seuil). `--min N`,
`--check` (`$PIXEL_PROOF_ON`/`$PIXEL_PROOF_OFF`). Tests :
`scripts/test_xbox_pixel_proof.py` (12 cas).

Pas de PSNR : il tolère quelques pixels faux — un objet culled à
tort sur quelques pixels garde un PSNR excellent en changeant
l'image. Le culling exact doit être invisible ; tout écart prouve
un faux positif. L'activation par défaut exige l'identité, pas la
ressemblance.

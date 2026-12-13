# REGIME-CHECK — charge avant verdict (REGIMES 0bde05a6)

Outil : `scripts/xbox-regime-check.py` (copies durable +
`xbox-proof/scripts/`), lecture seule. Fenêtre `ly-` +5 s → fin.

`xbox-regime-check.py MANCHE [--expected BAS|HAUT] [--json]` :
MANCHE = répertoire, `frames.bin` GFRM1 ou `ps3base.log` (repli
`game clear`). `draws/image` tardif (≥20 s) + tranches de 5 s.
BAS ≈999±5 %, HAUT ≈1154±5 %, AUTRE sinon. Verdict : `charge
conforme` ou `charge atypique — verdict non comparable` (+écart %).
Codes 0/1/2.

`--pre` : log/bin partiel (queue tronquée ignorée). <20 s :
provisoire, jamais conforme définitif ; ALERTE dès sortie de
bande, dernière tranche de 5 s affichée.

Vérifié : BAS 976,2 / 1000,8 / 1019,2 ; HAUT 1149,9 / 1158,3 ;
intermédiaire unifone/B 1072,5 → AUTRE (+7,4 % vs BAS).

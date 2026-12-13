# LATE-ALIGN — tardif aligné CHARGE-WINDOW-FIX, aucun run

`xbox-vb-dist.py` et `xbox-load-adjusted.py` gardaient `LATE_S=20` fixe :
sur fenêtre 20 s, tranche tardive vide (mirror-lite-0452, counterbatch :
ajustés indéterminés) ; sur 62 s, seuil ≥20 s ≠ mi-fenêtre.

Alignement : tardif = `--late-frac` (défaut 0,5) de la fenêtre
demandée — ≥10 s sur 20 s, ≥28,5 s sur la fenêtre vb-dist 62 s
(57 s : `ly-` +5,0/+62,0) — même définition que `charge_post_check`
et `xbox-regime-check.py`. Sans fenêtre (span) : même fraction du
span observé, étiquetée. Span tronqué : tardif sur fenêtre demandée,
`n_late` réduit signalé. Minimum ≥100 images tardives : signalé
(vb-dist), gate Δ (load-adjusted, `indéterminée` sinon).

Rejeu @1000 : pipecache-0016 neutre (−1,9, conforme PIPECACHE-REVISED
mi-fenêtre ; ≥20 s : +3,2) ; mirror-lite-0452 dégradation (+8,8,
tardifs = CHARGE-WINDOW-FIX) ; counterbatch dégradation (+14,1) ;
finishgate dégradation (+23,3 vs +17,0 à ≥20 s). Tests 27/27, 12/12
(cas 20 s, 62 s, tronqué neufs).

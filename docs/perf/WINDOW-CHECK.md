# WINDOW-CHECK — fenêtre avant verdict

Outil : `scripts/xbox-window-check.py` (copies durable +
`xbox-proof/scripts/`), lecture seule, aucun run.

`xbox-window-check.py SESSION [--fix-suggest] [--json]` :
SESSION = dossier ABBA/AB ou manche unique. Tableau par manche
(`manche / span / n / n_tardif / OK|KO`) sur la fenêtre demandée
`[t_inj+5,20 ; t_inj+25,20]`.

Critères : (a) couverte (`t_last ≥ +25,20−0,5 s`) ; (b) `n ≥300` ;
(c) `n_tardif ≥100` (2ᵉ moitié, rel ≥10 s — CHARGE-WINDOW-FIX) ;
(d) bras comparables (Δspan/Δn ≤10 %). Verdict `fenêtre exploitable`
ou `non exploitable` + raison. Codes 0/1/2.

`--fix-suggest` : fenêtre maximale exploitable
`[t_inj+5,20 ; t_last]` (manche la plus courte, commune aux bras).

Vérifié : mirror-lite KO couverture seule (−1,1…−2,3 s ; tardif
199–232 OK) ; gridanchor/finishgate OK.

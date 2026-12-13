# WINDOW-EQUITY-FIX — équité fenêtre demandée (20 s), aucun run

**Cause 1.** L'équité rejetait si les `window_span_s` (premier→dernier flip
dans `[t_inj+5,20 ; t_inj+25,20]`) différaient de >10 % (`FAIR_MAX_WIN`).
`counterbatch-0320` : A=14,87 s/360 flips, B=17,92 s/420 (+20,5 %) →
`invalide`, fenêtre demandée (20 s) pourtant identique.

**Cause 2.** `xbox-regime-check.py` cherchait `rel ≥20 s` dans une fenêtre
de 20 s : vide par construction (« aucune image tardive »). Sonde copiée
avant l'arrêt du Grove (A : rel 16,3 s).

**Correctif.** Équité sur la fenêtre demandée : ≥300 images/manche
(`FAIR_MIN_WIN_IMAGES`, Δflip) ; span signalé, jamais rejetant. Tardif :
`rel ≥15 s` sur 20 s (`≥20 s` en fenêtre longue), couverture tronquée
signalée. Sonde relue après l'arrêt.

**Rejeu** `counterbatch-0320` : équité `comparable` (360/420 ≥300) ;
regime A conforme BAS (968,1, n=29), B atypique (947,3, n=119).
Tests 69/69 + dry-run + `bash -n`.

# REGIME-REPLAY — rejeu CHARGE-WINDOW-FIX (aucun run)

**À réviser : oui, deux verdicts.** `pipecache-0016` : équité
*invalide* (seul motif B2=911,3 hors [950,1200]) → *comparable*
([850,1200]). Mais son acquis publié repose sur des Δ ajustés
@1000 de `xbox-load-adjusted.py`/`xbox-vb-dist.py` (`LATE_S=20` s
fixe, repli fenêtre entière sur 20 s) : à recalculer.
`mirror-lite-0452` : *invalide*→*comparable*, déjà corrigé
(`MIRROR-LITE-FINAL.md`).

Rejeu lecture seule, 22 sessions/45 manches. Ancien : rel≥15 s,
[950,1200], n≥300. Nouveau : 2ᵉ moitié, [850,1200], n≥100.
Équité rejouée (bloc courant) ; fenêtres 62 s inchangées sauf
pipecache B2. Classes BAS/HAUT (±5 %) basculent sans effet
verdict.

| Session | Enregistrée | Ancien rejeu | Nouveau rejeu |
|---|---|---|---|
| mirror-lite-0452 | invalide | invalide ×4 | **comparable** |
| counterbatch-0441 | invalide | invalide (B n<300) | invalide (A n=91) |
| vslots2-0502 | comparable | invalide ×2 | comparable |
| pipecache-0016 (+disk) | invalide | invalide (B2) | **comparable** |
| finishgate-0135 | comparable | comparable | comparable |
| autres (17 sessions) | variés | invalide/comparable | identique |

Tests : suite garde-charge 72/72 rejouée, aucun cas
[950,1200]/rel≥15/n≥300 résiduel. `CHARGE-WINDOW-FIX.md` exact
sur 20 s, muet sur 62 s et les deux outils non alignés.

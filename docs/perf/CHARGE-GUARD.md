# CHARGE-GUARD — fenêtre 20 s, rejet précoce hors bande

Script : `scripts/xbox-fair-ab-session.sh` (copie durable
`xbox-proof/scripts/`). Fenêtre par défaut `ly-@0.20:25`,
`[t_inj+5,20 ; t_inj+25,20]` (DETERMINISTIC-WINDOW `5a661b8e` :
au-delà de 20 s la scène diverge, `draws/image` 999 vs 1154).

Garde en début de manche (~10 s) : `draws/flip` ALIGNÉ sur le log
partiel (`counters: draws` × `rsx: flip`, fenêtre `[t_inj+5,20 ;
+6,5]`, centre `CHARGE_DPF=1083` ±`CHARGE_BAND_PCT` % (défaut 15) =
[921, 1245]). Hors bande : journal `CHARGE HORS BANDE (draws/flip
x,%) — manche rejetée`, `die()` → trap EXIT (arrêt Grove,
restauration `c36ba73b` prouvée, ligne `free`), budget rendu sans
attendre la fin de fenêtre. Source absente/<2 flips : pas de rejet
(pas de preuve ≠ hors bande). `CHARGE_GUARD=0` désactive (à
journaliser).

Contrôle post-manche (log complet) : `draws/flip` plein + `draws/image`
tardif (frames.bin sinon `game clear`, parse `xbox-regime-check.py
--pre`) vs `CHARGE_BAND` (défaut 999 = BAS ; 1000, 1150, 1154,
BAS/HAUT) ±10 %. Hors bande ⇒ `charge-post-reject.txt` ⇒ verdict
équité invalide (jamais d'abort). Pourquoi l'ancienne garde
`draws/image` à 10 s était muette : voir `CHARGE-GUARD-FIX.md`.

Test : `scripts/test_xbox_fair_charge_guard.sh` (47 cas, aucun run).

# CHARGE-GUARD — fenêtre 20 s, rejet précoce hors bande

Script : `scripts/xbox-fair-ab-session.sh` (copie durable
`xbox-proof/scripts/`). Fenêtre par défaut `ly-@0.20:25`,
`[t_inj+5,20 ; t_inj+25,20]` (DETERMINISTIC-WINDOW `5a661b8e` :
au-delà de 20 s la scène diverge, `draws/image` 999 vs 1154).

Garde en début de manche (~10 s de fenêtre) : `draws/image` calculé
sur `frames.bin` (sonde) sinon log `game clear` Δdraws/ΔN, même
parse que `xbox-regime-check.py --pre`. Bande `CHARGE_BAND`
(défaut 999 = BAS ; 1000, 1150, 1154, BAS/HAUT acceptés)
±`CHARGE_BAND_PCT` % (défaut 10). Hors bande : journal
`CHARGE HORS BANDE (x,%) — manche rejetée`, `die()` → trap EXIT
(arrêt Grove, restauration `c36ba73b` prouvée, ligne `free`),
budget rendu sans attendre la fin de fenêtre.
<10 s exploitables ou source absente : pas de rejet (pas de preuve
≠ hors bande). `CHARGE_GUARD=0` désactive (à journaliser).

Test : `scripts/test_xbox_fair_charge_guard.sh` (31 cas, aucun run).

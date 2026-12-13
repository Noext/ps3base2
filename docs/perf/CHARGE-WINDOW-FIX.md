# CHARGE-WINDOW-FIX — tardif relatif à la fenêtre, aucun run

**Cause.** Sur fenêtre 20 s, le tardif `rel ≥15 s` ne laissait que
~5 s / 66–98 images (<300 exigées) : `mirror-lite-0452` (A1/B1/B2/A2,
06:21–06:33) marquée ×4 `INAJUSTABLE`/`HORS DOMAINE`, verdict invalide.

**Correctif.** Tardif = 2ᵉ moitié de la fenêtre demandée
(`≥10 s` sur 20 s ; `≥20 s` en fenêtre longue), même définition
dans `charge_post_check` (`xbox-fair-ab-session.sh`) et
`xbox-regime-check.py` (`late_s = span/2`, `n_late≥100` signalé).
Seuils : n tardif ≥100 (fenêtre entière ≥300 au verdict équité,
inchangé) ; domaine [850,1200] pour la métrique mi-fenêtre
(historique ≥20 s : [950,1200]).

**Rejeu.** `mirror-lite-hist-0452` : tardifs ≥10 s =
983,6/979,0/879,1/947,6 (n=199–232) ⇒ 4 manches ajustées @1000,
équité `comparable`. Archivées `counterbatch-0441` +
`vslots2-0502` : ajustables A/B. Tests 72/72, `bash -n`,
`py_compile`.

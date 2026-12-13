# VERDICT-ALL — rapport unique

Outil : `scripts/xbox-verdict-all.py` (copies durable + `xbox-proof/scripts/`), lecture seule, aucun run. Réunit `vb-dist` (bruts, Δ Newcombe), `load-adjusted` (ajustés @1000), `record-delta` (Δ draw), `ms-per-draw`/`drawcost` (Δ ms/draw), `capture-diff` (pixel), `regime-check` (BAS/HAUT), Δ gap, `DEVICE_LOST`, sonde vblank.

```sh
xbox-verdict-all.py SESSION [--reference-load 1000] [--match-pct 10] [--no-pixels] [--json]
```

Page unique : tableau A/B/Δ (n, charge tardive, régime, ≥3/≥4 vb bruts et ajustés), Δ draw/ms-draw/gap, pixel, manches (`hist_*`), puis 3 lignes `vb : ≥3 vb`, `vb : ≥4 vb`, `verdict :`, avec `charge A/B` et `ajusté oui/non`.

Décision : sources ≠ → refus ; charge appariable (couverture ≥50 %) → Δ apparié ; sinon Δ ajusté si concordant avec le brut ; discordance brut/ajusté sans appariement → refus motivé ; sinon refus (données manquantes). Exit 0 concluant, 3 refus, 1 usage/IO.

Rendus réels (lecture seule) : `aa-abba-2332` → non concluant (brut neutre, ajusté amélioration, appariement 49,2 % ; pixel divergent A1/B1) ; `drawgroups-0152` → non concluant (aucun `frames.bin`, Δ n/a). Test synthétique 12/12.

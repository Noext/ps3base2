# FRUSTUM-VERDICT — verdict du levier `frustumcull`

Outil : `scripts/xbox-frustum-verdict.py` (copies durable `ps3base2/scripts/` + `xbox-proof/scripts/`), lecture seule, aucun run.

```sh
xbox-frustum-verdict.py SESSION [--expected on|off] [--reference-load N] [--json]
xbox-frustum-verdict.py --arms DIR_OFF DIR_ON | --log LOG…
```

Fenêtres `frustumcull:` (60 presents, `tested/skipped/skipped_state/vp_nonaffine/us/planes`) → par fenêtre et poolées par bras : `skipped/tested`, `us/tested`, `us` en ms/image. Verdict : `invalide` si `tested=0`/absent (sentinelle non pris) ; `coût prohibitif` si `us/tested > 1 µs` ; `levier actif` si `≥10 %` sur ≥3 fenêtres ; `inactif` si `<5 %` poolé. Comparaison ON/OFF déléguée : `% ≥3/≥4 vb` ajustés (`xbox-load-adjusted`), `Δ draw ms` (`xbox-record-delta`).

Rendu archivé (sans `frustumcull:`) : `invalide`, comme attendu. Test synthétique 9/9.

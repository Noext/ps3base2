# Compteurs mécanisme (`xbox-mechanism.py`)

Fenêtre `ly-` +5,2→+62,2 s. Absent = `n/a`, jamais estimé.

- **pipelines** : sauts positifs de `pipelines (created N)` (`counters`), `SLOWCREATE … ms`, `shader dumped`. Compteurs croissants, aucun seuil : déterministe. `SLOWCREATE` = créations lentes seules → borne basse.
- **flip/finish** : `gap >5/10/20/50/100 ms` (`frames.bin`), `wait_ms` (`framebudget`), « 3 vb » = `GVBS1 nb_vb==3` si flux cohérent, sinon `n/a`.
- **uploads** : `wtex`/`texcrea` (`appels/trame`) ; uploads/Mo `texture hash` Σ×60 (blocs /60 flips remis à zéro).
- **timer** : `wake_err_us` p95/max (`timeres`), valeurs brutes.
- **totaux** : spikes/min, max, p99.9, p99, p50, histogramme. Sans `frames.bin` : repli compteurs `>50ms`/bloc (spikes/max exacts, quantiles `n/a`).

Lire les familles, pas le total : « créations 23→0 » prouve le cache
malgré des spikes bruitées stables ; « `wtex` ×3 » explique des spikes
hors pipeline. `--compare FROID CHAUD`, sinon 1re→2e manche.

# MECHANISM-VERDICT — Δ moyen draw/gap, IC excluant 0

`scripts/xbox-mechanism-verdict.py SESSION [--short] [--json] [--bootstrap N] [--delta-ms δ]` : 3 lignes superviseur + preuve. Primaire = `gap` frames.bin GFRM1 ; repli `draw_ms` si `gap` absent mais lignes `framebudget:` présentes (composantes `draw_ms`/`wait_ms`/`submit_ms` détaillées). Fenêtre `ly-` +5,2→+62,2 s. Par manche/bras : n, moyenne, médiane, σ, IC95 bootstrap blocs circulaires L=10 (φ≈10, graine fixe), n requis (1,96σ/δ)². Δ apparié session = pool B − pool A, IC95 indépendant. **Confirmé** si IC95 exclut 0 et |Δ| ≥ 1 ms/image. Absent → `n/a`, jamais de traceback.

Session `20261213-0016-pipecache-abba` (A1/B1/B2/A2) :
Δgap −2,36 ms/image (−5,5 %), IC95 [−3,30 ; −1,48] → **mécanisme confirmé**.
Spikes (même session) : Δ +5,5 %/min, verdict **neutre** — non tranchant (CV 35–55 %).

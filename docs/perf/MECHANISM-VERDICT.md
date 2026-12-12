# MECHANISM-VERDICT — Δ moyen draw/gap, IC excluant 0

`scripts/xbox-mechanism-verdict.py SESSION [--short] [--json] [--bootstrap N] [--delta-ms δ] [--exclude NOM …]` : 3 lignes superviseur + preuve. Primaire = `gap` frames.bin GFRM1 ; repli `draw_ms` si `gap` absent mais lignes `framebudget:` présentes (composantes `draw_ms`/`wait_ms`/`submit_ms` détaillées). Fenêtre `ly-` +5,2→+62,2 s. Par manche/bras : n, moyenne, médiane, σ, max, p99.9, IC95 bootstrap blocs circulaires L=10 (φ≈10, graine fixe), n requis (1,96σ/δ)². Δ apparié session = pool B − pool A, IC95 indépendant. **Confirmé** si IC95 exclut 0 et |Δ| ≥ 1 ms/image. Absent → `n/a`, jamais de traceback.

`--arms DIR_A DIR_B` compare deux manches choisies (répertoires arbitraires) au lieu des pools : Δ = DIR_B − DIR_A, même verdict (Δ moyen `gap`, et `draw`/`wait`/`submit` si présents, IC bootstrap, seuil |Δ| ≥ 1 ms/image, max/p99.9 de chaque bras). SESSION et `--arms` sont exclusifs.
`--exclude NOM` (répétable) écarte une manche du pool d'une session ABBA (`A1/B1/B2/A2`) ; elle reste tracée, marquée EXCLUE, dans la preuve.

**Règle d'exclusion** : toute manche dont `draws/flip` diverge de plus de 12 % de sa manche jumelle du même bras (ou du bras adverse) a une scène divergée → elle doit être exclue du pool (`--exclude`) ou écartée par `--arms` sur les manches propres. Un Δ poolé incluant une telle manche mélange deux scènes et n'est pas un verdict propre.

Session `20261213-0016-pipecache-abba` (A1/B1/B2/A2 ; B2 draws/flip = 960 contre B1 = 1114, −13,8 % → B2 exclue) :
- Poolé A vs B (4 manches, B2 incluse, à titre de comparaison) :
  Δgap −2,36 ms/image (−5,5 %), IC95 [−3,30 ; −1,48] → **mécanisme confirmé** — gonflé par B2 (scène divergée).
- Propre A1 vs B1 (`--arms …/A1 …/B1`) :
  Δgap −1,83 ms/image (−4,2 %), IC95 [−3,19 ; −0,66] → **mécanisme confirmé** (max/p99.9 : A1 580,78/172,39 ms, B1 179,99/139,17 ms).
  Équivalent `--exclude B2` (pool A1+A2 vs B1 seul) : −1,82 ms/image, IC95 [−2,79 ; −0,91].
Spikes (même session) : Δ +5,5 %/min, verdict **neutre** — non tranchant (CV 35–55 %).

# OPT3-VALIDATION — mesuré, non validé — médiane seule, pics inchangés

**Statut.** `-O3` (runtime + PPU) est **mesuré, non validé**. Il abaisse la médiane et ne touche pas aux pics. Le gain n'est ni retenu ni confirmé comme acquis : il reste dans la base parce qu'il ne coûte rien, pas comme victoire.

**Méthode.** Intervalles entre `wgpu: submit(frame): enter`, 180 dernières secondes, images identiques. Les chiffres de `histogram_ms.le_33_4` / `submit_frame_log` comptent des images **soumises**, pas présentées : ils ne valident rien.

**Mesure (`opt3-2100`, `-O3` runtime + PPU, `gta_walk`, monde atteint, `device_lost=0`) :**

| métrique | base (`lwmux-wake1`) | `-O3` |
|---|---|---|
| p50 | 42,6 ms | **39,1 ms** (≈3,5 ms, 8 %) |
| p95 / p99 | — | 45,2 / 54,0 ms |
| ≥50 ms | 48/min | 21/min |
| ≥60 ms | 11/min | **11/min — inchangé** |
| ≤33,4 ms | — | 3 % |
| cadence | — | 25,3 img/s |
| images | — | identiques |

**Lecture.** La médiane gagne ≈3,5 ms (8 %), les pics ≥60 ms sont strictement inchangés (11/min avant, 11/min après). Au sens de la règle « OSD meilleur **et** pics en baisse », **`-O3` n'est pas validé**. Un écart de médiane seul ne valide rien. La 2ᵉ session (`opt3b-2200`) ne change pas ce constat : aucun critère de pics n'est tenu.

**Ne comptent pas** : une session isolée, une comparaison à un seul run de base, un chiffre sans `n` ni fenêtre, un ratio d'images soumises (`histogram_ms.le_33_4`).

**Lecture du run** (aucun run, aucune console) :

```sh
forge metrics <run-id> --json | jq '.metrics | (.forge_metrics // .) \
  | {p50: .frame_time_ms.p50, ge60: .histogram_ms.ge_60.ratio}'
# API : curl -H "Authorization: Bearer $FORGE_TOKEN" \
#   "$FORGE_URL/api/runs/<run-id>/metrics"
```

Extraire les intervalles `wgpu: submit(frame): enter` (p50 et pics ≥60 ms/min) sur les 180 dernières secondes. Pas de verdict sans les deux.

# OPT3-VALIDATION — deux sessions, sinon rien

**Session 1** (`opt3-2100`) : fps 24,84 ; p50 39,46 ms ; p95 46,30 ; p99 62,16 ; ≤33,4 ms 18,35 % ; ≥50 ms **2,06 %** ; n=10 133 ; `device_lost=0` ; monde atteint.

**Session 2** (`opt3b-2200`, même code, build-id neuf, `gta_walk` 480 s, en file) doit tenir : p50 ≤ 40 ms **et** ≥50 ms ≤ 2,5 %, monde atteint, `device_lost=0`.

**Lecture.** Les deux tiennent → gain **retenu** (+3–4 % de marge CPU), base des leviers suivants. La seconde ne tient pas → gain **non démontré** ; `-O3` reste un réglage neutre, pas un acquis.

**Ne comptent pas** : une session isolée, une comparaison à un seul run de base, un chiffre sans `n` ni fenêtre.

**Lecture du run** (aucun run, aucune console) :

```sh
forge metrics <run-id> --json | jq '.metrics | (.forge_metrics // .) \
  | {p50: .frame_time_ms.p50, ge50: .histogram_ms.ge_50.ratio}'
# API : curl -H "Authorization: Bearer $FORGE_TOKEN" \
#   "$FORGE_URL/api/runs/<run-id>/metrics"
```

Extraire `frame_time_ms.p50` et `histogram_ms.ge_50.ratio` (fraction). Pas de verdict sans les deux.

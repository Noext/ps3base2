# MIRROR-LITE-COUNTERS — compteurs `mirrorlite:`

Tous les 5000 draws (`ml_emit_window`, cumulatifs, `_COUNTERS`) :

```text
mirrorlite: us_per_draw p50=… avg=… candidates=… hash_hits=…
            hash_miss=… hash_hit_pct=… memo_hits=… draws=…
```

## Attendu si l'allègement fonctionne

- `us_per_draw` ≈ **8,4 µs** (vs **14,3**, `MIRROR-IN-LOGS`, 19 manches) ;
- `hash_hit_pct` élevé, sinon la clé BG allégée ne sert à rien ;
- `candidates` ≈ `draws` ; `memo_hits` croît avec `hash_hits`.

## Diagnostic

| Écart | Signification |
|---|---|
| `us_per_draw` ~14 | Aucun allègement actif : kill-switch `PS3BASE_MIRROR_LITE=0` (ou lot `=0`) ou branche non prise. |
| `hash_hit_pct` faible | Clé hachée qui ne matche pas : chercher pourquoi avant de conclure. |
| µs/draw baisse, `Δ draw` non | Temps déplacé (stageu/flush/submit), gain masqué en aval. |
| `candidates` ≪ `draws` | Branche lite partielle : comparer par lot. |

Le **mécanisme se lit avant le vb** : un `Δ µs/draw` net (IC95 < 0) est la
première preuve ; le `% ≥3 vb` vient ensuite, à charge ajustée. Absent : `n/a`.

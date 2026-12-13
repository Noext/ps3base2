# MIRROR-LITE-COUNTERS — lecture des compteurs `mirrorlite:`

Ligne émise tous les 5000 draws (`runtime/src/gpu/wgpu_backend.cpp`,
`ml_emit_window`, compteurs cumulatifs, gatés `_COUNTERS`) :

```text
mirrorlite: us_per_draw p50=… avg=… candidates=… hash_hits=… hash_miss=…
            hash_hit_pct=… memo_hits=… draws=…
```

## Attendu si l'allègement fonctionne

| Champ | Cible | Référence |
|---|---|---|
| `us_per_draw p50` (et `avg`) | ≈ **8,4 µs** | 14,3 (`MIRROR-IN-LOGS`, 19 manches) |
| `hash_hit_pct` | élevé | sinon la clé BG allégée ne sert à rien |
| `candidates` | ≈ `draws` | 1 candidat/draw passé par `bind_for` |
| `memo_hits` | croissant avec `hash_hits` | hits de génération (anti-UAF) |

## Diagnostic

| Écart observé | Signification |
|---|---|
| `us_per_draw` reste à ~14 | Aucun allègement actif : kill-switch `PS3BASE_MIRROR_LITE=0` (ou lot `_…=0`) ou branche lite non prise. Vérifier env + `candidates > 0`. |
| `hash_hit_pct` faible | La clé hachée ne matche pas (clé différente par draw) : chercher pourquoi avant de conclure — l'allègement BG est inopérant et le gain s'effondre. |
| `us_per_draw` baisse mais `Δ draw` non | Temps déplacé ailleurs (stageu, flush, submit) : le gain mirror est réel mais masqué en aval. |
| `candidates` ≪ `draws` | Branche lite partiellement prise ; comparer par lot (`_BGKEY`, `_STAGEU`, …). |

## Ordre de lecture

Le **mécanisme se lit avant le vb** : un `Δ µs/draw` net et cohérent
(IC95 < 0, ≈ −6 µs vs 14,3) est la première preuve ; le `% ≥3 vb` vient
ensuite, à charge ajustée (jamais brut). Compteurs absents (`_COUNTERS=0`
ou bras A) : `n/a`, jamais estimé (`MIRROR-VERIFY.md`).

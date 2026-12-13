# MIRROR-COUNTERS-0621 — bras B (provisoire)

Fenêtre : `p50=18 avg=15 candidates=1654999 hash_hits=1653331 hash_miss=1668 memo_hits=187083 draws=1655000`.

- **`avg=15` : aucun gain.** Cumulatif tronqué : 15 vs 14,3 (+5 %, bruit). Seul le Δ incrémental (+IC95) tranche.
- **`p50` suspect.** Médiane des 64 derniers draws (`ml_samples[64]`), µs tronquées : 4 vs 18 = deux queues de 64 tirages, pas la fenêtre de 5000.
- **Clé `_BGKEY` saine.** `hash_hit_pct=99` = division entière (exact : 99,90 %) ; `miss` = 0,10 %.
- **Memo faible.** 187083/1653331 = 11,3 % des hits ; 88,7 % retombent sur `unordered_map` après échec du memo mono-clé.
- **Branche complète.** `candidates/draws` ≈ 1654999/1655000.

| Lot | Lecture |
|---|---|
| `_BGKEY` | clé efficace, économie nulle sous D3D12 |
| Memo | 11,3 % des hits |
| `_STAGEU` | −1..−2 µs/draw espérés : invisibles |
| `_PROBES` | nul par construction |

Aucun allègement lisible dans `avg` : le gain RADV (−8,15 µs/draw) ne transfère pas sous D3D12 (`MIRROR-TRANSFER-PROBABILITY`). Reste Δ incrémental + IC95 + pixel ; document à compléter par le verdict final.

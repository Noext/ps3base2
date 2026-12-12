# Plan mirror — 5 pistes (conception, aucun code)

Base : `perf/base76` `0db9c388`, `wgpu_backend.cpp`. Cible (`MIRROR-BUDGET.md`) :
à 1 207 draws, 30 fps stable = mirror ≤14,3 µs ; 60 fps ≤2,6 µs, hors portée
(`before` 6 µs). Gains Xbox µs/draw, non additifs.

| # | Piste | µs/draw | Risque | Preuve Xbox |
|---|---|---|---|---|
| 1 | **Cache bind-group** : `BG_CACHE` OFF (l.526) → création par draw (l.5384) + set (l.5405). Clé 49 mots (l.5244), hit sans poll, set redondant élagué (l.5263). Historique 10,1 ms/set (l.519) à re-mesurer. | 2,0–5,0 | Moyen | A/B même session, `bind cost` l.4700, pixel-proof |
| 2 | **Units sans maps** (3,10 µs) : 16× `add_pair` (l.5157) ; caches map texture l.3708, vues l.5081, sampler l.3330, scan pending l.5000. Hash direct. | 0,8–2,2 | Moyen-élevé | `bind_for detail` l.4685, captures |
| 3 | **Uniforms par contenu** (2,15 µs) : 4× réserve+copie (l.4850/4884) ; réutilisation OFF (l.4834) ou réserve groupée. | 0,3–1,2 | Moyen | Sonde ns l.7350, readback identique |
| 4 | **Vertex élagué** : N slots (l.6110) déjà remplacés par vslots entrelacé (l.5987–6058) ; memo du dernier lié (cf. l.5263). | 0,2–1,0 | Faible si exact | Compteurs `g_svb_*` l.553 |
| 5 | **Tail** (6 µs, l.6171/6225) : blend memoïsé l.6195, draw unique l.6207 — gain via #1/#2 ; pas de flush avant chunk (l.6305). | 0,0–0,8 | Faible | `chunk` l.6301, `ledger` l.6255 |

**Fidélité** : aucun draw supprimé/fusionné, aucune condition par jeu, mêmes
octets/bindings ; layout 44 entrées inchangé (l.4399).

**Branches** : `perf/mirror` (base76) ; `perf/bind`+`bindlayout` (#1/#2) ;
`perf/vslots` (#4) ; `perf/uniform`/`ubocache` (#3). #1 bloquée par la preuve
Xbox D3D12 (gains Linux non transposables).

**Chemin** : #1+#2 ≈ −7 µs → ≈9–10 µs à 1 207 draws = 30 fps stable ; 60 fps
exige aussi `before`÷2. Ordre : #4, #1, #3, #2, #5.

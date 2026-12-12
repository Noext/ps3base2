# bindlayout × cache bind-group — D3D12 (RYZEN9-VM, 12/12/2026)

VM virtio-GPU RX 6600 (drv 32.0.21045.29003), backend 4 (D3D12),
`capture-cutscene.gta` 3 470 draws, `WGPU=1 LEDGER_PROBE=1 CALL_PERF=1`,
3 reps (0 jetée), 12 invocations entrelacées 16:54–16:56, `LEGACY_LAYOUT`
absent partout. A = base76 `651e6005…`, B = blclean `1d33c005…` (`6613a56c`).
Médianes chaudes (n=6/cellule), µs/draw sauf `create/set`.

| cfg | p50/p95 | wall ms/fr | stage_draw | stage_bind | bgcreate* | bgent/draw | create/set |
|---|---|---|---|---|---|---|---|
| A cache ON | 13/35 | 22,27 | 24,58 | 6,50 | 0,00 | 44† | 0,069/1,000 |
| B cache ON | 6/16,5 | 14,75 | 15,93 | 3,45 | 0,00 | 14,80 | 0,069/1,000 |
| A cache OFF | 33/62,5 | 44,92 | 48,92 | 28,76 | — | 44† | 1,000/1,000 |
| B cache OFF | 14/36 | 25,95 | 27,83 | 14,61 | 11,14 | 14,80 | 1,000/1,000 |

\* `stage_bgcreate_us` (B seul, log) ; A OFF non instrumenté en CSV.
† A legacy = 44 entrées fixes (4 uniformes + 40 texture/sampler dummy).

**Réponse : le gain subsiste sans cache, amplifié.** Δp50 B−A = −7 ON,
−19 OFF ; Δbind = −3,05 ON, −14,16 OFF ; Δdraw = −8,64 ON, −21,09 OFF.
Sans cache, chaque draw crée son groupe (`create_bind` 1,000/draw des
deux côtés, `set_bind` 1,000) : la création B (14,8 entrées) coûte
~11,1 µs/draw contre un `stage_bind` A OFF de 28,8 — le layout réduit
coûte nettement moins par création, pas seulement par hit. Le cache
vaut +22,3 µs bind en A, +11,2 en B : il masque une partie du gain.

**Défaut UWP vérifié dans le code** (`uwp_entry.cpp` md5 `93107cdb…`,
identique A/B) : `PS3BASE_WGPU_BG_CACHE=1` forcé en préinit et en main.
La config ON mesurée est donc celle de la session Xbox ; OFF n'est
qu'un contre-factuel de bureau (variable absente, `bg_cache_enabled()`
= présence seule). `LEGACY_LAYOUT` absent = variantes bindlayout ON
pour B (sinon `bgentries` vaudrait 44).

12/12 rc 0, `perf-replay: ok (0)`, 0 erreur wgpu/DEVICE LOST.
**Risque Xbox : nul sur ce levier** — le cache reste ON par défaut ;
le gain bindlayout ne dépend pas de lui. Limites : VM virtio (absolus
non transposables), `present` non comparable, rejeu seul (pas de
preuve pixel OFF).

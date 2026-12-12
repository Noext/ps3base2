# bindlayout propre vs base76 — D3D12 (RYZEN9-VM)

B = `perf-replay-blclean.exe` md5 `1d33c00538a7d5b3a9971cdc757662e0`, 1 022 133 o, depuis
`6613a56c` (harnais `PS3BASE_WINREPLAY` grafté, mingw+wgpu v29, `-O3`).
Vérifié : 3 fichiers GPU, aucun `lv2/`, grep guard vide. A = base76.
ABBA, `WGPU=1 BG_CACHE=1 LEDGER_PROBE=1 CALL_PERF=1`, 3 470 draws,
3 reps (rep 0 jetée), 0 erreur.

| µs/draw (méd. chaudes) | A | B | Δ apparié (B−A) |
|---|---|---|---|
| p50 / p95 | 13,0 / 32,5 | 7,0 / 20,0 | −6,0 (−7…−6) / −12,5 (−16,5…−11,0) |
| total (wall) | 26,90 | 20,69 | −22 249 µs/run |
| `stage_draw` | 25,29 | 19,55 | −6,08 (−8,59…−5,74) |
| `stage_bind` | 6,72 | 4,49 | −2,32 (−2,46…−2,15) |
| `uniform/units/upload/key/set` | 2,61/5,20/0,58/0,49/0,26 | 2,62/3,27/0,19/0,28/0,30 | −0,06/−1,94/−0,40/−0,23/+0,01 |

`bind_for` : units 1 009 589→317 809 µs, miss 961=961, `bgcreate` 0,00,
`bgentries/draw` 14,797, `create_bind` chaud 0.

Vs contaminé `4ac42364` (p50 12→6) : le gain reste (−6,0 apparié,
`stage_draw` −6,08). Ni `object.h` ni guard : Δ inchangé.
Seuls les appariements valent (run A5 dégradé).

Verdict Xbox : gain confirmé, −6 µs/draw p50 via `units/upload` +
`stage_bind` (pas `create`). A/B console ; `present` non comparable.

# bindlayout vs base76 — D3D12 (RYZEN9-VM)

Provenance : `perf-replay-bl76.exe` construit depuis `4ac42364`
(graft du harnais `PS3BASE_WINREPLAY` de l’arbre winreplay, mingw +
wgpu-native v29, `-O3`), md5 `78fbced5…`, 1 021 499 o, import
`wgpu_native.dll` seul. A = `perf-replay-base76.exe` md5 `651e6005…`.
VM RX 6600 backend 4, `WGPU=1 BG_CACHE=1 LEDGER_PROBE=1 CALL_PERF=1`,
`capture-cutscene.gta` 3 470 draws, 3 reps (rep 0 jetée), ABBA
interlacé A-B-B-A-A-B même minute (15:11–15:12), 0 erreur wgpu,
rc 0 partout, aucun `ps3base` restant.

| métrique µs/draw | A | B | Δ apparié (B−A, n=6) |
|---|---|---|---|
| p50 / p95 | 12,00 / 28,00 | 6,00 / 16,00 | −6,00 (−5…−7) / −11,50 (−8…−13) |
| total (wall) | 24,61 | 16,67 | −7,94 |
| `stage_draw` | 23,15 | 15,88 | −6,88 (−3,85…−8,42) |
| `stage_bind` | 6,21 | 3,55 | −2,55 (−2,00…−2,86) |
| `uniform/units/upload/key/set` | 2,34/4,76/0,49/0,46/0,23 | 2,09/2,60/0,16/0,25/0,23 | −0,11/−1,96/−0,33/−0,22/+0,02 |
| `bind_for detail` (10 000 draws) | units 1 047 874 µs (upload 1 021 599/8 419) | units 313 382 µs (upload 282 891/8 419) | miss 961 → 961 |

`bgentries/draw` B = 14,797, `bgcreate` chaud 0,00, `layouts +0`,
`create_bind` chaud 0 (961 = warm-up), `submit/trame` 15 inchangé,
`set_bind` 1,000/draw. Détails `set` plats (+0,02, bruit).

Paquet sain en D3D12 : 0 erreur validation, cohérence callperf OK.
Vs RADV (−1,80 p50, −1,16 bind) : gain D3D12 ~3× supérieur, porté
par `units/upload` (−1,96/−0,33) et non `create` (stable) — l’inverse
du profil RADV. Ne pas extrapoler le détail RADV à Xbox.

Verdict Xbox : paquet validé en D3D12, gain p50 borné observé
−6 µs/draw apparié (6/6) ; A/B console à mener sur ce paquet, en
attendant `present` non comparable (virtio).

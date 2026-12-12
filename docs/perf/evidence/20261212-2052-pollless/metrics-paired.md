## A/B apparié — A=`/root/Dev/ps3/xbox-proof/precreate-session/A/ps3base.log` B=`/root/Dev/ps3/xbox-proof/precreate-session/B/ps3base.log`

**Verdict : adopte** (fps +9.57 % (>= +2 %); draw -5.58 ms (<= -0,5 ms); fenetres non comparables — verdict a relire avec prudence)

| Métrique | A | B | Δ (B−A) |
|---|---:|---:|---:|
| fps | 22.90 | 25.09 | 2.19 (9.57 %) |
| draw médian (ms) | 30.08 | 24.50 | -5.58 |
| mirror médian (µs/draw) | 18.0 | 18.0 | 0.0 |
| before mirror (µs/draw) | 6.0 | 6.0 | 0.0 |
| vblanks/flip (sonde) | 2.64 | 2.38 | -0.26 |
| build-id | unversioned | pollless-1927 | |
| durée effective (s) | 57.6 | 57.4 | |

### IC bootstrap 95 % (Δ B−A)

| Métrique | IC95 |
|---|---|
| draw_median | [-7.440, -1.430] |
| mirror_median | [0.000, 0.000] |
| before_median | [0.000, 0.000] |
| vblanks_median | [-0.390, -0.130] |

### Avertissements de comparabilité

- draws/frame divergent >10 % (A=1291.156, B=1088.154) — monde/trajet differents ?

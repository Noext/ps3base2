## A/B apparié — A=`/root/Dev/ps3/xbox-proof/bindlayout-session/A/ps3base.log` B=`/root/Dev/ps3/xbox-proof/bindlayout-session/B/ps3base.log`

**Verdict : rejete** (degradation fps -1.39 %, draw +0.63 ms)

| Métrique | A | B | Δ (B−A) |
|---|---:|---:|---:|
| fps | 25.14 | 24.79 | -0.35 (-1.39 %) |
| draw médian (ms) | 21.99 | 22.62 | 0.63 |
| mirror médian (µs/draw) | 18.0 | 15.0 | -3.0 |
| before mirror (µs/draw) | 6.0 | 9.0 | 3.0 |
| vblanks/flip (sonde) | 2.38 | 2.38 | 0.00 |
| build-id | unversioned | bindlayout-clean-1435 | |
| durée effective (s) | 57.3 | 58.1 | |

### IC bootstrap 95 % (Δ B−A)

| Métrique | IC95 |
|---|---|
| draw_median | [-1.050, 1.600] |
| mirror_median | [-3.000, -3.000] |
| before_median | [3.000, 3.000] |
| vblanks_median | [-0.105, 0.175] |

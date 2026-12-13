# ACTIVE-WAIT — l'attente active suffit-elle à priver MainThread ?

**Source.** `forge-runs/sp2/log.bin` (stallprobe2-1530), 240 lignes `stall:`
monde (t 100,1–289,0 s). Aucun run, aucune console.

**1. Qui attend quoi.** 240 images ; `wrapper` = pc `0x1a71c`
(141 usleep, 43 yield, 130 event_queue, 97 lwmutex).

| thread | running (pc) | blocked (sys) |
|---|---|---|
| MainThread | 240 — stub `0x300054ec` 234, `0x30004ffc` 5, `0x006521c8` 1 | 0 |
| BankLoader | 240 — `0x30004ffc` 112, `0x34001414` 79, stub 49 | 0 |
| file | 240 — **wrapper 240** | 0 |
| textdb | 240 — **wrapper 240** | 0 |
| gcm callbacks, TrophyThread, CdStream | 240 — pc=0 (inactif) | 0 |
| RenderQueue | 58 — wrapper 58 | 182 — 141×181, 43×1 |
| audiops3 | 57 — wrapper 49, `0x30004ffc` 4, stub 4 | 183 — 141×180, 43×3 |
| main_thread | 3 — wrapper 3 | 237 — 141×234, 43×3 |
| StreamThread | 3 — wrapper 3 | 237 — 141×230, 97×4, 43×3 |
| term, _gcm_intr_thread, Movie, auto_load, settings_load | 0 | 240 — 141 / 130 / 41 |

**2. Simultanéité.** 2,47 threads dans le wrapper par image « lente » (médiane 2,
max 5 ; pondéré 2,44). **Aucune** image < 50 ms : c'est le seuil d'émission
(min 50,0 sur 295 lignes) — pas d'échantillon « normal ». Comparateur : le
pré-monde (n=55, médiane 152 ms), qui a **moins** de wrapper (2,05) ;
`corr(gap, wrapper) = −0,06`.

**3. Coût.** 1,86 M appels en 188,7 s = 9 859/s (2,9–3,0 M/run).
Requête moyenne 8,1 → 3,3 µs : sous 100 µs, `sleep_us` spin/yield. Coût
2–6 µs/appel (dispatch, 2 horloges, yields) → 20–60 ms/s = 2–6 % d'un cœur ;
borne haute 9 859 × 5,5 µs = 54 ms/s.

**4. Conclusion.** Non : 0,03–0,06 cœur sur 8 (0,4–0,7 % machine) contre ≈ 7,5
cœurs exigés par B, **~130–190×** trop faible — et la prédiction est inversée (le régime le plus lent a le moins de wrapper).

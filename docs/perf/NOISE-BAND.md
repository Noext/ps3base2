# NOISE-BAND — ce qu'un run unique peut prouver

31 journaux `gta_walk` (24 h), `submit(frame): enter`, fenêtre 180 s.

| build-id | runs | p50 min–max (étendue) | ≥60/min min–max (étendue) |
|---|---|---|---|
| `mirror-vb2-0902` | 4 | 39,0–46,2 (7,2) | 15,3–18,7 (3,4) |
| `frames-hist-vb2-0838` | 2 | 41,6–42,0 (0,4) | 12,3–14,3 (2,0) |

**Bruit intra-build.** p50 stable (σ ≈ 1,7–3,0 ms ; 46,2 = run de chauffe). Les ≥50/min explosent : 34 à 226/min sur le même build. Les ≥60/min varient peu à build constant, mais **11,0 à 15:14 (`lwmux-wake1`) contre 29,3 à 21:07 (vanilla `76ae9448`) pour un code quasi identique** ; à 21:13/21:20, vanilla = 29,3 contre audio-off = 6,0, même machine.

**Dérive temporelle : aucune.** 17 runs propres (10:34→21:07) : p50 −0,04 ms/h (r = −0,08), ≥60 +0,12/min/h (r = 0,09). Le « 11 → 29,3 » est du bruit de run.

**Runs nécessaires** (IC 95 %, puissance 80 %) : 3 ms de p50, σ = 2,2–3,0 ms → **9–16 runs/bras** ; 5 pics/min, σ = 5/min → **16 runs/bras**. Un run seul n'exclut que ±6 ms et ±10 pics/min.

**Règle.** Un run seul ne prouve rien sous 6 ms ou 10 pics/min. Minimum 3 runs/bras, base et variante dans le même créneau (ABAB) ; 8–16/bras pour trancher 3 ms ou 5 pics/min.

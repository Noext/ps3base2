# Biais d'ordre : manche 1 vs manche 2

Sessions équitables récentes : toutes en **BA** (B d'abord, A ensuite),
purge prouvée avant chaque manche, manches dos-à-dos (écart 185–221 s).
Recalcul `frames.bin` (fenêtre `ly-` +5,2…+62,2 s ; %≥3 vb estimé par
`round(gap/16,667)≥3`) : la 2ᵉ manche tend à mieux valoir en `gap`, pas
en `draw`. Δ = 2ᵉ−1ʳᵉ manche.

| Session (B→A sauf ABBA) | Δgap moy (ms) | Δ%≥3 vb (pts) | Δdraw moy (ms) | Δt (s) |
|---|---|---|---|---|
| `finishgate-fix-0038` | −4,06 | −40,6 | +6,60 | 199 |
| `framebudget-hist-0117` | −5,26 | +6,0 | −4,30 | 221 |
| `gridanchor-hist-0025` | +0,74 | +3,6 | −0,17 | 186 |
| `nopace-hist-0124` | −4,29 | −37,1 | −2,88 | 186 |
| `unifone-hist-2332` | −2,27 | −14,6 | +0,03 | 202 |
| `pipecache-disk-2350` ABBA A1→B1→B2→A2 | −1,83/−1,07/+2,88 | −5,6/−8,3/+27,3 | −1,48/−2,28/+3,07 | 195/187/188 |

Moyennes BA (n=5) : Δgap −3,03±2,37 ms (4/5 négatifs ; signe p=0,38),
Δ%≥3 −16,6±21,9 pts (3/5 ; p=1,0), Δdraw −0,15±4,19 ms (IC∋0). Signe
non uniforme (`gridanchor` inverse), `draw`/`gap` divergents
(`finishgate`). ABBA pipecache : pas de dérive monotone (A2−A1 gap
−0,01 ms, %≥3 +13,4 pts). Intra-manche, la 2ᵉ moitié se dégrade
(+1,40 ms, +16,3 pts ; 16 manches). Purge identique avant chaque
manche, Δt quasi constant, témoins A/A BA de signes opposés
(+9,0 %/−8,6 % fps) : aucun mécanisme fixe testable.

**Verdict** : tendance 2ᵉ manche ≈2–3 ms (≈15 pts) sur `gap−draw`,
non significative, du même ordre que les leviers — tout verdict BA
|Δgap|<3 ms inattribuable (`unifone` : Δdraw B−A −0,03 ms, Δ%≥3
+14,6 pts). Pas d'ABBA généralisé (13 min mesurées contre 6,5 min,
dérive linéaire seule annulée) : répéter BA+AB inversé, ou kill-switch
intra-session.

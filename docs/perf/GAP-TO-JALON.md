# GAP-TO-JALON — écart restant vers ≤5 % ≥3 vb

Depuis `vslots2` (52,1 % ≥3 vb ajusté @1000, tracker `59733b7`), il reste **47,1 pts** vers le jalon ≤5 % : ≈243 draws/image, ≈5,9 ms/image en linéaire `LOAD-CURVE`. Ce linéaire est optimiste : les seuils réels de `VB-SAVING-SIM` sont **9–16 ms/image** pour ≤5 %. Besoin à retenir : 9–16 ms ; 5,9 ms n'est qu'un plancher.

`mirror-lite` révisé (`MIRROR-TRANSFER-PROBABILITY`, `02fcec7a`) : seul `_STAGEU` a une probabilité élevée de transférer, pour probablement **1–2 ms/image** — plus seulement si `_BGKEY` transfère (`_BE` incertain, `_PROBES` nul). Ne plus annoncer −8 ms (−8,15 µs/draw banc RADV) sur Xbox, ni dans les documents destinés à Maxime.

`mirror-lite` (1–2) + `ringmap` (1,5–2,5) = **2,5–4,5 ms/image** : très en dessous du besoin réel 9–16 ms — le duo ne suffit plus, même au cas favorable.

`frustumcull` (3,7–6,2 ms, image identique) devient indispensable : cumul **6,2–10,7 ms/image**, couvrant seulement le bas du besoin réel. Le jalon n'est atteignable que si `frustumcull` prouve `skipped/tested ≥20 %` (régime franc de `FRUSTUM-COST`) et pixel ≥200 images identiques ; sinon, abandon — d'autant plus si `_BGKEY` ne transfère pas (`hash_hit_pct` bas, `memo_hits` nul).

| Combinaison | Gain (ms/image) | Besoin réel 9–16 ms | Jalon ≤5 % |
|---|---|---|---|
| `mirror-lite` seul | 1–2 probable | ≪9 | Non |
| + `ringmap` | 2,5–4,5 | <9 | Non |
| + `frustumcull`* | 6,2–10,7 | ≥9 si haut de fourchette | Oui, si conditions* |

\* Preuve 200 images identiques + `skipped ≥20 %` ; sinon abandon (`FRUSTUM-COST`).

**Conclusion.** Avec l'attente révisée, le trio est indispensable et le jalon reste conditionnel : sans preuve `skipped ≥20 %` de `frustumcull` (et sans transfert de `_BGKEY`), ≤5 % est hors de portée. Valider `mirror-lite` (`_STAGEU` : Δ µs/draw ~1–2, `stageu` en baisse) d'abord, `ringmap`/`frustumcull` ensuite, jamais l'empilement théorique seul.

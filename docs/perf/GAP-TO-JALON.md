# GAP-TO-JALON — écart restant vers ≤5 % ≥3 vb

Depuis `vslots2` (52,1 % ≥3 vb ajusté @1000, tracker `59733b7`), il reste **47,1 pts** vers le jalon ≤5 % : ≈243 draws/image, ≈5,9 ms/image en linéaire `LOAD-CURVE`. Ce linéaire est optimiste : les seuils réels de `VB-SAVING-SIM` sont **9–16 ms/image** pour ≤5 %. Besoin à retenir : 9–16 ms ; 5,9 ms n'est qu'un plancher.

`mirror-lite` révisé (`MIRROR-TRANSFER-PROBABILITY`, `02fcec7a`) : seul `_STAGEU` a une probabilité élevée de transférer, pour probablement **1–2 ms/image** — plus seulement si `_BGKEY` transfère (`_BE` incertain, `_PROBES` nul). Ne plus annoncer −8 ms (−8,15 µs/draw banc RADV) sur Xbox, ni dans les documents destinés à Maxime.

`ringmap-0455` est **corrompu** (re-map impossible, repli invalide) : hors jeu jusqu'à `ringmap-fix`, ses 1,5–2,5 ms ne comptent plus.

`mirror-lite` (1–2) + `frustumcull` (3,7–6,2 ms, image identique à prouver) = **4,7–8,2 ms/image** : sous le plancher du besoin réel 9–16 ms, même au cas favorable. Le jalon n'est plus atteignable avec les leviers image identique connus, sauf si `frustumcull` prouve `skipped/tested ≥40–50 %` — au-delà de son plafond supposé 30–50 % (`FRUSTUM-FEASIBILITY`) — et pixel ≥200 paires identiques (voir `EXPECTATIONS-0620`).

| Combinaison | Gain (ms/image) | Besoin réel 9–16 ms | Jalon ≤5 % |
|---|---|---|---|
| `mirror-lite` seul | 1–2 probable | ≪9 | Non |
| + `frustumcull`* | 4,7–8,2 | <9 toujours | Non, sauf `skipped ≥40–50 %`* |
| + `ringmap` si réparé | 6,2–10,7 | bas du besoin si tout tient | hypothèse, pas un levier |

\* Preuve 200 images identiques + `skipped ≥40–50 %` ; sinon abandon (`FRUSTUM-COST`).

**Conclusion.** Le jalon ≤5 % est hors d'atteinte en image identique, sauf dépassement du plafond de `frustumcull`. Restent deux voies : (a) retrait de draws sous accord (`frustumcull` + `smallcull`) ; (b) architecture (`record`/bundles fermé, ou multi-thread `ARCH-MULTITHREAD` 2–5 ms). Valider `mirror-lite` (`_STAGEU` : Δ µs/draw ~1–2, `stageu` en baisse) puis `frustumcull` ; ne jamais rejouer `ringmap-0455` avant `ringmap-fix`.

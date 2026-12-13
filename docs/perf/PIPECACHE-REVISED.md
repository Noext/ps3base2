# PIPECACHE-REVISED — rejeu pipecache-0016, aucun run

Session `20261213-0016-pipecache-abba` (ABBA, `ly-` 62 s), vb estimée
`round(gap/16,667)`. Tardif corrigé : `charge_post_check` (`late_s=20`
si span >25 s) ; mi-fenêtre ≥28,5 s. Pente 0,160 pt/draw (≥3 vb).

| Périmètre | Brut ≥3 vb A→B | Apparié ±10 % | Ajusté @1000 A→B | Δ≥3 vb [IC95] |
|---|---|---|---|---|
| Poolé, ≥20 s | 53,0→36,5 % | 42,3→33,1 % | 30,2→33,4 % | **+3,2 [+0,6;+5,8]** |
| Poolé, mi-fenêtre | idem | idem | 31,1→29,2 % | −1,9 [−4,5;+0,7] |
| B2 exclue, ≥20 s | 53,0→40,7 % | — | 28,9→17,5 % | −11,4 [−14,8;−8,2] |

≥4 vb ajusté : 0,9→2,2 % (≥20 s), 1,0→1,8 % (mi-fenêtre). Δgap apparié :
**−0,25 ms [−1,27;+0,79]** ; Δdraw +0,26 [−0,25;+0,81] ; ratio −0,94
[−19,2;+23,0], illisible (dénominateur ≈0). Couverture appariée 56/49 %.

**Queue.** Max gap A 580,8 (A1, pic isolé) → B poolé 198,0 ; « 581→180 »
publie A poolé contre B1 seul (179,99). p99,9 A1 172,4 / B1 139,2 ;
p95/p99 sans baisse nette.

**Verdict : à refaire.** L'acquis ne tient que B2 exclue ; en poolé,
nul à mi-fenêtre, dégradation à ≥20 s, Δgap nul. Mécanisme inchangé,
sans effet mesuré à charge égale. Ne plus cumuler −1,83 ms.

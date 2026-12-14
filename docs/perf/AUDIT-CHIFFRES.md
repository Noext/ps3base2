# AUDIT-CHIFFRES — mêmes chiffres, valeurs différentes

Relevé du 14/12 sur `docs/perf/` (366 fichiers) et son miroir. **23 divergences**,
dont **18 légitimes** (outil, fenêtre, lift, bande ou population différente) et
**5 défauts** réels : trois libellés faux, une erreur factuelle de lift, un
brut/bande confondu.

## Légitimes — la différence est explicable

| # | chiffre | valeurs | pourquoi |
|---:|---|---|---|
| 1 | `stackop` p50 bande | 36,6 vs 37,0 | 36,6 = après `a9c133c5` (#310) ; 37,0 = avant (`CONTENT-NORMALIZED`, `REANALYSE-ARCHIVES` @2721daa6) |
| 2 | `stackop` | 36,6 vs 38,3 | 36,6 = bande de #310 ; 38,3 = **brut** de #310 **et** bande de repl1 #327 |
| 3 | `stackop` repl1 | 38,3 vs 38,9 | après vs avant `a9c133c5` (#327) |
| 5 | `stackop` trame | 38,1 | moyenne d'un run de 400 s (`LIMITER`), pas un p50 de 180 s |
| 6 | vanilla `76ae9448` | 41,4 / 40,8 / 40,1 | brut (#302) / bande avant / bande après `a9c133c5` |
| 7 | « base » | 42,6 | autre run : `lwmux-wake1` (#225), base de `opt3`/`ppureg2` |
| 10 | base A `d2bac1f3` | 39,5 vs 40,1 | après vs avant `a9c133c5` ; 40,1 est aussi la bande post-fix de `76ae` — collision de chiffre |
| 11 | base B `f882bc03` | 42,2 vs 43,1 | après vs avant `a9c133c5` |
| 12 | `opt3b` brut | 39,2 vs 39,1 | `REGISTRE`/`ADDITIVITY` vs `PPUREG2`/`SYNTHESE` ; 0,1 ms, deux relevés |
| 13 | `opt3b` bande | 37,7 vs 38,3 | après vs avant `a9c133c5` |
| 14 | `ppureg2` | 38,7 / 37,9 / 38,6 | brut / bande après / bande avant |
| 15 | `ffifast` | 44,9 / 38,4 / 38,5 | brut / bande après / bande avant |
| 16 | `audiooff` | 40,6 / 39,7 / 40,5 | brut / bande après / bande avant |
| 17 | `drawfast` | 42,6 / 40,7 / 41,7 | brut / bande après / bande avant |
| 18 | `37,5` | ± 1,2 vs ± 3,6 | n=5 (2 `stackop` + 3 `stackppu`) vs les 3 `stackppu` seuls |
| 19 | `38,1 → 38,7` | vs 36,6 / 39,1 | moyennes 400 s (`LIMITER`) vs p50 de 180 s |
| 20 | cull | 41,4 (712–862) | bande propre = 0,75 × 950–1 150 : comparaison correcte (`CULL-REPORT`) |
| 22 | `stackppu` #331/#334/#335 | 39,1 / 36,3 / 37,1 | valides comme **niveau atteint**, invalides pour l'attribution (2 leviers, `AUDIT-RUNS`) |

## Défauts — corrigés en place

| # | défaut | correction |
|---:|---|---|
| 4 | `37,5 ± 1,2` présenté comme `stackop` (`CULL25-RESULT`) | c'est une moyenne de famille ; `stackop` = 36,6 (1 run) |
| 8 | base à **41,8** | aucune base à 41,8 : c'est `pipewarm-1320` (#211, non interprétable, `RUNS-BASELINE`) |
| 9 | « base A » = `76ae` (`BILAN-0030`, `CONTENT-NORMALIZED-V2`) vs = `d2bac1f3` (`ADDITIVITY`, `REGISTRE`, `STACKPPU-ARM`) | alias explicité : base A = `d2bac1f3` |
| 21 | `METHODE-MESURE` : « `.text` identiques » 63,6 vs 72,0 | faux : `e2cc63e7` ≠ `90ae4461` (`BASE-REPL`) |
| 23 | `schedfix` 40,2 (`VERDICT-JOURNAL`) vs 43,6 / 40,8 (`REGISTRE`) | 40,2 = bande, 43,6 = brut |

**Conséquence de fond.** `76ae` (lift 63,6 Mo) ne s'apparie pas aux variantes
(lift 72,0 Mo) : `BILAN-0030` compare ses 41,4/40,1 à des builds d'un autre
lift. La base appareillable est `d2bac1f3` (39,5 en bande), non `76ae`.

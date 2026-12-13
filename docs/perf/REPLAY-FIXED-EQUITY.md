# REPLAY-FIXED-EQUITY — rejeu `3bd8f864` sur archives, aucun run

Règle rejouée : fenêtre `[t_inj+5,20 ; +25,20]`, ≥300 images/manche (Δflip log), span non rejetant, A1/A2 span signalé seul. ≥3/≥4 vb fenêtre 20 s, source `gap` (`frames.bin` non apparié), ajusté@1000 = brut + pente intra-manche 20 s·(1000 − charge moyenne 20 s). Couverture = dernier rel `frames.bin`. Archives déplacées 05:31 sous `sessions/**` (md5 identiques) ; doublons écartés : `pollless-2333`/`-2`, `0016-pipecache-abba`/`-disk`, `fair-session`=`2312-aa2`.

| Session | Ancien → nouveau équité | Δflip A/B (20 s) | ≥3 vb brut→@1000 A→B | ≥4 vb brut→@1000 A→B | n A/B, cov. |
|---|---|---|---|---|---|
| counterbatch-0320 | invalide → **comparable** | 360/420 ≥300 | 43,3→36,7 ; 44,2→48,3 | 1,8→1,1 ; 9,3→9,8 | 393/471, 16,3†/20,0 |
| pipecache-disk-2350 | invalide → **comparable** | 420–480/420–480 | poolé 35,2→32,0 ; 21,4→27,6 | 2,2→1,9 ; 2,4→3,0 | 970/1028, 20,0 |
| drawgroups-0152 | invalide → comparable* | 300/360 ≥300 | n/a (sans `frames.bin`) | n/a | —, span 13,4/14,9 |
| finishgate-fix-0038 | comparable → comparable | 420/420 | 47,7→46,1 ; 39,6→48,2 | 4,1→3,8 ; 3,5→4,9 | 468/487, 20,0 |
| framebudget-hist-0117 | comparable → comparable† | 480/360 | 33,1→41,4 ; 50,6→50,0† | 2,4→2,2 ; 28,2→28,2† | 498/405, 20,0 |
| gridanchor-hist-0025 | comparable → comparable | 420/420 | 42,2→36,4 ; 38,0→31,5 | 3,2→1,7 ; 2,7→1,0 | 472/484, 20,0 |
| nopace-hist-0124 | comparable → comparable | 420/420 | 48,2→46,6 ; 35,8→46,8 | 2,7→2,7 ; 1,6→2,1 | 475/494, 20,0 |
| unifone-hist-2332 | comparable → comparable | 420/420 | 21,9→20,7 ; 37,0→40,3 | 2,4→2,3 ; 1,6→1,8 | 511/495, 20,0 |
| pollless-2120 (2333) | comparable → comparable* | 480/420 | n/a (sans `frames.bin`) | n/a | — |
| vslots2-hist-0334 | comparable → comparable | 420/360 | 21,6→21,1 ; 52,7→43,5 | 2,1→2,1 ; 2,8→2,3 | 476/425, 18,5/18,3 |
| aa-abba-2332 (A1,B1,B2, pas d'A2) | sans verdict fair → équité OK par manche | 420/420/420 | A1 35,5→43,9 ; B poolé 51,3→50,0 | 2,4→3,1 ; 3,2→3,1 | 493/934, 20,0 |
| fifospin-hist-0214, spikestack2-0157 | abort A → toujours invalide | A absent ; B 420 | B seul : 31,4→30,5 ; 44,8→52,0 | 3,9→3,9 ; 1,5→1,9 | —/488, —/482 |
| drawbatch-0329 | abort nav → toujours invalide | aucune manche | n/a | n/a | — |
| 2052-pollless, 2228-aa, 2312-aa2, bindlayout, precreate1711b | pas de `fair-verdict` → vb incalculable | 360–480/chaque | n/a (sans `frames.bin`) | n/a | — |

**Changent (2 + 1 conditionnel).** `counterbatch` : levier inchangé (actif neutre), équité comparable ; A tronquée 16,3 s (tardif ≥15 s n=29), B AUTRE (947,3) — Δ@1000 descriptif. `pipecache` : seul motif A1/A2 span (5,4 %) retiré ; |A1−A2| brut 3,0 pts tient. `drawgroups` : comparable au sens strict (300 pile), toujours inexploitable (`frames.bin` absent).

**Tiennent.** Tous les `comparable` BA ci-dessus (≥300 partout, device/crash = 0, aucun `charge-post-warn`) restent comparables ; leurs verdicts compteurs (`rejete`, perte/neutre) ne sont pas modifiés par l'équité. `framebudget` † : équité tient, mais Δ vb reste refusé en source officielle (`log` exact B vs `gap` A) ; les @1000 ci-dessus sont en `gap` forcé, à titre descriptif.

**Toujours invalides/inexploitables.** Manches absentes ou sans `frames.bin` : ni % vb ni @1000 (7 sessions log-only + drawbatch/fifospin-A/spikestack-A). Aucune autre bascule : tout Δflip 20 s lisible est ≥300.

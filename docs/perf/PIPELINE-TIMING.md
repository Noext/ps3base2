# PIPELINE-TIMING — créations en marche (analyse, aucun run)

Corpus `SPIKE-MARGIN` (`aaeb0550`) : 9 journaux, `t_inj` = dernière
ligne `ly-`, marche `ly-→fin` (572 s). `SLOWCREATE` : seuil 40 ms,
log plafonné 16/fichier ; `created` ~0,18 s.

| Événement | t depuis `t_inj` | Durée | Spike ≥50 ms |
|---|---|---|---|
| `SLOWCREATE` | 0 journalisé en marche (153 au boot) | méd. 139 ms, max 754 ms | — |
| `shader dumped` | 76 ; 1er +1,7…+2,6 s | non mesurée | 76/76 ±1,5 s |
| Sauts `created` | 133, +189 pipelines | non mesurée | 132/133 |
| Rafale +1,7…+4,6 s | 52/76 dumps, 64/133 sauts | — | oui |
| Queue fenêtre +5,2…62 s | 23 dumps, 68 sauts, +72 pipelines | — | 38/52 `draw ≥50` |
| Événement (c) | aucun marqueur hors `ly-` | — | pics +10 s, +32 s orphelins |

**Verdict** : (a) domine (`ly-→fin`) : 73/76 dumps et 121/133 sauts ≤20 s ;
(c) rejeté. Mais la fenêtre mesurée garde 72 pipelines à créer (8 hashes
dans 8/9 fichiers, 0 recyclé du boot) : `precreate` doit les couvrir
aussi, liste statique possible. Queue >20 s et 14/52 orphelins :
`asyncpipe` indispensable en filet ; (b) seul ne domine pas.

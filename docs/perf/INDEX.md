# INDEX — documents perf à jour vs snapshots datés

## À jour (état courant)

| Document | Description |
|---|---|
| `STATE-0800.md` | État consolidé 08h00 : acquis prouvé = `mirror-lite` seul (gap −1,95 ms) ; `pipecache` à refaire, 0 ms compté. |
| `DELIVERABLE-V2.md` | Livrable du jour : `mirror-lite` seul prouvé, `pipecache` neutre sans claim, jalon ≤5 % et cumul −6,3 ms retirés. |
| `TARGET-OPTIONS.md` | Cibles de rechange recalculées à charge appariée : cumul prouvé = `mirror-lite` seul, ≤5 % abandonné. |
| `XBOX-TEST-QUEUE.md` | File ordonnée des variantes ARMABLES (md5 relu en flux NAS le 13/12 ~08:14) avec critères de verdict. |
| `ARBITRAGE.md` | Arbitrage pour Maxime : voie coût-seul close, options présentation / retrait visible / cible révisée. |
| `DECISION-MAXIME.md` | Décision chiffrée demandée : livrer `mirror-lite`, tenter la présentation, sinon `smallcull` ou cible révisée. |
| `HARD-TRUTH.md` | Vérité sans détour : le raccourci par le coût du dessin est épuisé, la cible devient pics et attente d'affichage. |

Référence des rétractations : `PIPECACHE-REVISED.md` (rejeu poolé : `pipecache` à refaire, Δgap apparié −0,25 ms nul).

## Datés (snapshots — ne pas utiliser comme état courant)

| Document | Description |
|---|---|
| `RESUME-0700.md` | Résumé 07h00 pour Maxime : affirmait deux leviers prouvés et cumul −6,3 ms — rétracté le 13/12. |
| `STATUS-0300.md` | Point de situation 03:00 de la nuit : `pipecache` « prouvé » — rétracté le 13/12. |
| `STATUS-0400.md` | Point de situation 04:00 : `pipecache` seul levier confirmé — rétracté le 13/12. |
| `STATUS-0530.md` | Point du matin 05:30 : `pipecache` seul levier confirmé — rétracté le 13/12. |
| `HANDOVER-0500.md` | Passation 05:00 (commandes et pièges) : `pipecache` prouvé — rétracté le 13/12. |
| `REPORT-NIGHT-20261213.md` (canonique) / `NIGHT-REPORT-2026-12-13.md` (miroir `moteur/docs/perf/`) | Rapport de la nuit 12→13 déc. généré 06:19 : `pipecache` prouvé — rétracté le 13/12 (canonique). |
| `NIGHT-2-LOG.md` | Journal de nuit 04:00–07:00 : cumul prouvé −6,2 ms — rétracté le 13/12. |

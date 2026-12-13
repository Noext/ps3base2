# INDEX — documents perf à jour vs snapshots datés

## À jour (état courant)

| Document | Description |
|---|---|
| `PPUPROF-TOP30.md` | Profil PPU `ppuprof-1903` (6 fenêtres, dernier relevé 360 k éch. `inv_pure=95,3 %` / `syscall=4,7 %`) : top 1 = 7,0 % (boucle d'attente `0x1b000`, syscall 141+43), top 3 = 17,0 %, top 10 = 28,5 %, top 30 = 46,1 % ; **cible n°1 hors attente = `0x00643824` memmove, 6,7 % = 2,7 ms/frame** (623 sites), puis l'anneau de commandes `0x504e8`/`0x65f674` (5,5 %). |
| `STATE-0800.md` | État consolidé 08h00 : acquis prouvé = `mirror-lite` seul (gap −1,95 ms) ; `pipecache` à refaire, 0 ms compté. **Note 13/12 : famille mirror/pipe close au verdict à l'œil (`FAMILY-MIRROR-CLOSED`) — acquis cadence nul, 0 ms compté.** |
| `DELIVERABLE-V2.md` | Livrable du jour : aucun levier mirror/pipe livrable comme gain (joué, aucune différence visible) ; jalon ≤5 % et cumul −6,3 ms retirés. |
| `TARGET-OPTIONS.md` | Cibles de rechange recalculées à charge appariée : cumul prouvé = `mirror-lite` seul, ≤5 % abandonné. **Note 13/12 : famille close (`FAMILY-MIRROR-CLOSED`), 0 ms de cadence compté.** |
| `XBOX-TEST-QUEUE.md` | File à jour 13/12 20:52 : `ppureg2-2400` **MESURÉE** (médiane −3,9 ms, pics ≥60 ms 9,3 vs 11/min, non validée — `PPUREG2-RESULT`), **aucun run en cours**, `stackop-2600` **PRÊTE non soumise** (additivité `-O3` × GPR), `frameprobe-2900` **EN PRÉPARATION** (pics), mesures `censuson2-2330` / `ppuprof-1903` / `fncount-2130` prêtes. `storefast2-2045` **REJETÉ** (p50 49,9 ms, pics 587/41 par min) et `stackos-2500`, `stack3-2700` **INTERDITES — condamnées par construction** (chemin mémoire clos). Un build-id = un run, `gta_walk` seul, jamais deux DLL du même nom. |
| `AUDIO-COST.md` | Où part le CPU audio : 1 thread `cellAudio` à 187,5 Hz, mixage identique audio ON/OFF (1876 blocs/5 s), 0,2–0,5 % d'un cœur → l'écart de 9,1 ms est la sortie WASAPI partagée (audiodg/SRC) ; levier fidèle (d), son conservé. |
| `STOREFAST2-RESULT.md` | Verdict `storefast2-2045` : **REJETÉ — régression médiane et pics** ; ferme la famille chemin mémoire rapide (`storefast-1810` gel, `storefast2-2045` régression) et condamne `stackos-2500` / `stack3-2700` par construction. |
| `PPUREG2-RESULT.md` | Verdict `ppureg2-2400` : **MESURÉ, NON VALIDÉ — médiane seule, pics inchangés** (0 trap, 25,5 fps, p50 38,7 ms, ≥60 ms 9,3/min contre 11) ; additivité avec `-O3` non acquise, à mesurer via `stackop-2600`. |
| `MEM-TRIM.md` | Hypothèse pression mémoire / trim du working set : **PEU PLAUSIBLE** (0,9 Gio de commit estimé pour 8,09 Gio de CommitLimit mesuré ; empreinte non corrélée aux pics : 160 Mio → 90 pics, 365 → 101 ; `vm::watch_faults` 0,0/image). Mesure `PageFaultCount`/`WorkingSetSize` par image lente prête dans `MEM-TRIM-CODE.md` (kill-switch `GOWA_MEM_PROBE`), levier ring 64 → 32 Mio en un changement. Aucun run, aucun build. |
| `NAS-INVENTORY.md` | Inventaire daté 13/12 ~14:59 des 126 DLL de `_candidates/gta` (taille, md5 relu en flux, JSON, build-id dans le nom) — 0 écart de taille, 0 md5 dupliqué. |
| `ARBITRAGE.md` | Arbitrage pour Maxime : voie coût-seul close, options présentation / retrait visible / cible révisée. **Note 13/12 : « garder `mirror-lite` » caduc — famille close (`FAMILY-MIRROR-CLOSED`).** |
| `DECISION-MAXIME.md` | Décision chiffrée demandée : livrer `mirror-lite`, tenter la présentation, sinon `smallcull` ou cible révisée. **Note 13/12 : option `mirror-lite` close au verdict à l'œil (`FAMILY-MIRROR-CLOSED`).** |
| `HARD-TRUTH.md` | Vérité sans détour : le raccourci par le coût du dessin est épuisé, la cible devient pics et attente d'affichage. |

Référence des rétractations : `PIPECACHE-REVISED.md` (rejeu poolé : `pipecache` à refaire, Δgap apparié −0,25 ms nul) ; `FAMILY-MIRROR-CLOSED.md` (13/12 : famille mirror/pipe close au verdict à l'œil, plus aucune soumission).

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

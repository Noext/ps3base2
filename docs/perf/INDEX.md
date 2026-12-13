# INDEX — documents perf à jour vs snapshots datés

## À jour (état courant)

| Document | Description |
|---|---|
| `METHODE-MESURE.md` | **Règle de comparabilité** : contenu apparié (`draws/image` en bande ou coût par draw), même lift (`.text` identique vérifié), même durée de fenêtre, ≥3 runs/bras, jamais un run unique ; trois pièges chiffrés (contenu 848→1 471 draws/image, « répliques » 63,6 vs 72,0 Mo, rampe draw 23→37 ms) ; procédure 3 runs/bras + critère appliqué dans la bande ; scénario à fixer ou à normaliser par le coût par draw ; **aucune comparaison inter-builds du 13/12 n'est démontrable**. |
| `SCENARIO-CONTENT.md` | **`gta_walk` ne rejoue pas la même scène** : départ commun puis 7 lieux distincts à t=120 s sur 12 runs, y compris à DLL identique (`mirror-vb2` : draws/image 848→1 471, textures 694→1 571) ; écart intra-build σ 200 vs inter 56 (3,6×) ⇒ comparer le coût par draw ou des images appariées (bande 950–1 150), pas le p50 brut. |
| `ETAT-MINUIT.md` | **État de minuit** (tableau mesuré des runs du soir) : `drawfast` 42,6/29,3/5,0 et `ffifast` 44,9/286,0/25,3 mesurés une fois ; base A 43,7/380,5/249,4 ; démontré (queue de l'audio, classe 60–80, coût FFI par draw, `chunkpost` hors chemin critique, top 30 PPU) / rejeté / en file ; écart `stackop` 38,3/19/10 ; bruit ±3,6 ms, rien de prouvé en ABAB. |
| `JOURNAL-13DEC-NUIT.md` | **État à 23 h 30** : top 30 PPU (`0x1b000` 7,0 %, memmove 6,7 %, anneau 5,5+5,6 %), 23 µs/draw dont `chunkpost` 6,66 µs, bruit ±3,6 ms/34–226, budget −9,3 à −14,9 ms ; prouvé / rejeté / en file / en build ; **aucun run ne passe, meilleur fidèle `stackop` 38,3 / 19 / 10**. |
| `SYNTHESE-NUIT.md` | Table des leviers du soir (base 41,4 ; `audiooff` 40,6 ; `audiofast` 43,0 ; `hostprio` 47,1 ; `-O3` 39,1 ; GPR 38,7) et lecture : l'audio porte la queue, `-O3` ne gagne que la médiane, chemin le plus court 9,3–14,9 ms non couvert. |
| `ARMES-NUIT.md` | Plan des trois armes (livraison `audiofast2`, borne `plafond`, instruction `stackop`) avec critères, pièges et ordre ; 18 runs, ≤3 en file ; réplication par commits vides. |
| `NOISE-BAND.md` | Bruit mesuré sur 31 journaux : p50 σ 1,7–3,0 ms, ≥50/min 34–226 sur un même build, dérive temporelle nulle ; 9–16 runs/bras pour 3 ms, 8–16 pour 5 pics/min. |
| `BASE-REPL.md` | Répliques A/B de `76ae9448` (`gta-d2bac1f32b5f` / `gta-f882bc03603b`, `.text` `90ae4461…` identique) ; le build de 21:03 a un `.text` différent — ne pas l'utiliser en ABAB. |
| `STACKOP-REPL.md` | `stackop-2600` + 3 répliques (`.text` `45f10041…` identiques entre elles, 4 octets de RIP contre la référence) ; plan ABAB base/repl1/base/repl2/base/repl3. |
| `STACKDRAW.md` | Pile `stackop` (mesuré p50 38,3) + `drawfast` (1 submit/image, audité, sha256 identiques, ≈7 ms/image) ; critère p50 ≤ 34 et ≥60 ≤ 5/min ; repli `drawfast` seul. |
| `WAITFAST.md` | Boucle d'attente de `f_0001b000` : drapeau 0x7CD558 écrit seulement au teardown, donc les boucles ne tournent pas ; `usleep(1100)` → 50 µs aux reprises, gain attendu nul, plafond 1,8 ms (le coût est l'acquire `cellSync2`). |
| `STACKAUDIO.md` | Pile fidèle `-O3` + GPR + `audiofast2` (47 écritures/s, avance 21,3 ms, dump identique) ; critère p50 ≤ 38, ≥60 ≤ 7 ; repli par moitié. |
| `DRAWPROF2-BREAKDOWN.md` | Décomposition du coût par draw : `before` 7 µs + `mirror` 16 µs = 23 µs (≈31 ms/image à 1 350 draws) ; état compressible ≤ 1 %, le levier est le coût par draw. |
| `MEDIAN-TARGET.md` | Distribution exacte de `audiooff` (4 403 intervalles, tranches de 1 ms) : corps continu, 98,00 % ≤ 50 ms (4 315), 88 images au-dessus, 79,5 % de la queue en 50–60 ms ; gain p50 uniforme. |
| `JOURNAL-13DEC-SOIR.md` | Cinq runs du même créneau (hostprio 47,1 / +O3 40,5 / base 41,4 / audiooff 40,6 / #270 37,5) : aucun ne passe, un seul couple apparié (`audiooff`/base). |
| `PPUPROF-TOP30.md` | Profil PPU `ppuprof-1903` (6 fenêtres, dernier relevé 360 k éch. `inv_pure=95,3 %` / `syscall=4,7 %`) : top 1 = 7,0 % (boucle d'attente `0x1b000`, syscall 141+43), top 3 = 17,0 %, top 10 = 28,5 %, top 30 = 46,1 % ; **cible n°1 hors attente = `0x00643824` memmove, 6,7 % = 2,7 ms/frame** (623 sites), puis l'anneau de commandes `0x504e8`/`0x65f674` (5,5 %). |
| `RSXRING.md` | Anneau de commandes côté invité : `0x504e8`/`0x65f674` écrivent des opcodes 17/25 dans l'anneau privé de RAGE (1 Mio), **pas** dans le FIFO RSX ; 5 stores par mot de 4 o (4 `st8` + RMW du curseur, ~485 cy), ≈100 % mémoire / ~0 % attente, double passage oui (invité → FIFO → relecture hôte) ; levier image identique = un `st32` BE par mot → **5,5 % → ~2,0 % (−1,4 ms/image)**. |
| `STATE-0800.md` | État consolidé 08h00 : acquis prouvé = `mirror-lite` seul (gap −1,95 ms) ; `pipecache` à refaire, 0 ms compté. **Note 13/12 : famille mirror/pipe close au verdict à l'œil (`FAMILY-MIRROR-CLOSED`) — acquis cadence nul, 0 ms compté.** |
| `DELIVERABLE-V2.md` | Livrable du jour : aucun levier mirror/pipe livrable comme gain (joué, aucune différence visible) ; jalon ≤5 % et cumul −6,3 ms retirés. |
| `TARGET-OPTIONS.md` | Cibles de rechange recalculées à charge appariée : cumul prouvé = `mirror-lite` seul, ≤5 % abandonné. **Note 13/12 : famille close (`FAMILY-MIRROR-CLOSED`), 0 ms de cadence compté.** |
| `XBOX-TEST-QUEUE.md` | **File à jour 13/12 23 h 30** : quatre leviers à image identique — `drawfast` (≈7 ms, 1 submit/image), `ffifast` (≈3 ms, −1 appel FFI/draw), `memmove` HLE (2,7 ms, 623 sites), `ringfast` (−1,4 ms) — en file (3/3) ou en build ; `waitfast` staged 23:07 (diagnostic, gain nul attendu) ; `stackop-2600` mesuré 38,3/19/10 + 3 répliques prêtes ; closes : `audiofast2` **REJETÉ** (42,1/152,7/89,7), `audiofast` 43,0/49/14,7, `audioprio` 43,3/84/12, `audiooff` non fidèle, `hostprio` négatif, #270 non interprétable, famille mirror/pipe close ; `nothrottle` **à évaluer** ; répliques base A/B et `stackop` repl1–3 listées. Un build-id = un run, `gta_walk` seul. |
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

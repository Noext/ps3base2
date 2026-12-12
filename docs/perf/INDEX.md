# docs/perf — index

Index complet des docs perf (worktree `perf-final`, branche `perf-draws`),
mis à jour le 12/12/2026. Lis dans l'ordre : **état de l'objectif Xbox** →
repères thématiques → contradictions → tables par groupe (pas alphabétique).
Statuts : **livré** = mesure/outillage/analyse consignés et vérifiables ;
**à tester** = protocole/conception/variante prête, aucune mesure Xbox encore ;
**rejeté** = variante ou affirmation rejetée par une mesure ou une session ;
**obsolète** = contredit ou supplanté par un fait établi plus récent (contenu
inchangé : ne pas citer sans recoupement) ; **base76 non applicable** = objet,
levier ou chiffres propres à `perf/base76` (`0db9c388`), absents de
`76ae9448`/`c36ba73b` (voir `ARCH-ALIGNMENT.md`) : ne pas appliquer à la réf.
Date = dernier commit touchant le fichier ; `†` = présent dans le worktree
local mais non commité dans `perf-draws` à la date de cet index.

## État de l'objectif Xbox (à lire d'abord)

- **Référence live** : `76ae9448` (DLL `c36ba73b`, build-id `unversioned`).
  Budget A courant (`XBOX-FRAME-BUDGET.md`, session bindlayout 17:15,
  fenêtre 94–151 s) : médiane **39,78 ms** = draw 21,98 ms (`record` 15,48)
  + attente 17,76 ms ; 25,14 fps ; 2,8 % de frames ≥50 ms. Fenêtre `run2`
  antérieure : 37,9 ms / 26,37 fps (`XBOX-FRAME-10LINES.md`).
- **Objectif** (`QUEUE-ORDER.md`) : médiane **−6,4 ms** et **0 frame ≥50 ms**
  (30 fps stable). Aucun candidat seul n'y suffit : somme optimiste des
  6 prochaines sessions ≈ −2,7 ms.
- **Déjà tranchés sur Xbox** : `base76` rejetée (22,5 fps, `RAPPORT-FINAL.md`
  §5 bis) ; `bindlayout-clean` rejeté (fps −1,39 %, draw +0,63 ms ; mirror
  −3,0 µs/draw mais `before` +3,0 = `vtxcache` base76,
  `XBOX-BEFORE-ANOMALY.md`, preuve `evidence/xbox-bindlayout-2026-12-12/`) ;
  `flipdecouple` rejeté (fps −15,6 %).
- **Contestés (biais d'ordre BA, `ORDER-BIAS.md`)** : `chunk800` et
  `interleave` « rejetés » en BA (≈ −4 %) avec warm-up non exclu → témoin
  A/A `witness-1950` puis ABA/ABBA avant verdict définitif ; `pollless`
  indécis (non comparable : draws/flip 1291 vs 1088), malgré `WAIT-MAP.md`.
- **File suivante** (`QUEUE-ORDER.md`) : 0. témoin A/A ; 1. `precreate-probe-2021` ;
  2. `statememo` ; 3. `pollless` (re-test propre) ; 4. `putspin` ;
  5. `interleave` (si A/A invalide le BA) ; 6. `fifoaffinity`.
- **Spikes** : deux familles — créations shader synchrones sur le thread RSX
  (méd. 139 ms, `XBOX-SHADER-SPIKES.md`) et trou d'attente FIFO non
  instrumenté de 50–67 ms (`XBOX-WAIT-SPIKES.md`) ; décodage texture écarté
  (`TEXTURE-DECODE-WAIT.md`).

## Repères thématiques

| thème | doc(s) de référence | statut |
|---|---|---|
| Budget Xbox | `XBOX-FRAME-BUDGET.md` (A=`c36ba73b`) · `XBOX-FRAME-10LINES.md` · `XBOX-FRAME-DECOMP.md` · `MIRROR-BUDGET.md` | livré |
| Spikes | `XBOX-SPIKES.md` · `XBOX-SHADER-SPIKES.md` (famille 1) · `XBOX-WAIT-SPIKES.md` (famille 2) · `TEXTURE-DECODE-WAIT.md` (écarté) | livré |
| Sessions witness, chunk800, interleave, pollless | `XBOX-SESSION-LOG.md` · `CHUNK800-REJECT.md` · `POLLLESS-MECHANISM.md` · `ORDER-BIAS.md` | witness OK (témoin A/A) · chunk800/interleave rejetés en BA, révisables · pollless indécis |
| Arch alignment | `ARCH-ALIGNMENT.md` | livré |
| Wait map | `WAIT-MAP.md` · `FLIP-WAIT-ARBITRAGE.md` · `FRAME-MODEL.md` | livré (sauf « pollless rejetée » de `WAIT-MAP`, voir contradictions) |
| Record composition | `RECORD-COMPOSITION.md` | base76 non applicable |
| Queue NAS | `NAS-CANDIDATES.md` · `XBOX-TEST-QUEUE.md` | livré |
| Plan d'exécution (exec plan) | `QUEUE-ORDER.md` (les 6 prochaines sessions) | livré |
| Stack plan | `STACK1.md` · `STACK-CLEAN.md` · `MERGE-PLAN.md` | base76 non applicable · obsolète (merge) |
| Preuves objectives (objective evidence) | `evidence/INDEX.md` · `evidence/xbox_ref_metrics.md` · `evidence/xbox-bindlayout-2026-12-12/verdict.md` | livré |
| Protocoles | `FAIR-SESSION-PROTOCOL.md` · `XBOX-BINDLAYOUT-PROTOCOL.md` · `XBOX-CHUNK150-PROTOCOL.md` · `XBOX-PRECREATE-PROTOCOL.md` · `XBOX-MIRROR-SESSION.md` · `XBOX-INPUT-SCENARIO.md` · `XBOX-SESSION-ARCHIVE.md` | livré / à tester / obsolète selon doc (voir tables) |

## Contradictions signalées (statuts corrigés ici, contenus inchangés)

- **`.text` / « +0,89 Mo »** : artefact inter-générations, pas un coût de
  levier (`BOOT-CRASH-FORENSICS.md`, `BUILD-RECIPE-FORENSICS.md` : delta réel
  ≤57 Ko ; `.text` 0x39d–0x39e des variantes posix cohérents entre eux).
- **Build-id** : réf. A = `unversioned` partout ; `bindlayout-clean-1435`
  cohérent (même md5/taille dans `IDENTITY`, `CLEAN`, `GO-CHECKLIST`,
  protocole) ; `precreate-probe-2021` n'a qu'un préflight « strings »
  (`NAS-CANDIDATES.md`) : build-id non prouvé, préflight complet exigé avant S1.
- **Base76** : `RECORD-COMPOSITION.md`, `PASS-COUNT.md`, `PASSES.md` (et
  `CROSSFLUSH`, `ENCODER-COST`, `MIRROR-PLAN`) décrivent des structures
  absentes de `76ae9448` (`ARCH-ALIGNMENT.md`) → statut corrigé ci-dessous.
- **Paquet contaminé `4ac42364`** : tout Δ issu de `BINDLAYOUT-MEASURE.md`,
  `BINDLAYOUT-BASE76.md`, `BINDLAYOUT-D3D12.md` est écarté
  (`BINDLAYOUT-REFERENCE.md`, `BINDLAYOUT-ARBITRAGE.md`) → obsolètes.
- **Sessions déjà exécutées** : `XBOX-GO-CHECKLIST.md` (NO-GO), en-tête de
  `XBOX-BINDLAYOUT-PROTOCOL.md` (« non exécuté ») et `XBOX-PREDICTION.md`
  (« adopte attendu ») sont périmés : session faite, verdict **rejeté**
  (`evidence/xbox-bindlayout-2026-12-12/`).
- **Pollless** : `WAIT-MAP.md` dit « rejetée » ; `XBOX-SESSION-LOG.md` dit
  indécis non comparable → indécis fait foi (re-test ABA requis).
- **Chunk800** : ligne V3 « à tester » de `XBOX-TEST-QUEUE.md` périmée
  (même doc, `CHUNK800-REJECT.md`) ; verdict BA lui-même contesté par
  `ORDER-BIAS.md` → rejeté provisoire, A/A requis.
- **`evidence/INDEX.md` §optimisée « en cours »** : périmée (session base76
  rejetée ensuite, `RAPPORT-FINAL.md` §5 bis) ; le pack reste livré pour la réf.

## A. Objectif, budget et trame Xbox

| doc | résumé | statut | date |
|---|---|---|---|
| `INDEX.md` | Cet index : état Xbox, repères, contradictions, tables complètes. | livré | 12/12/2026 |
| `RAPPORT-FINAL.md` | Synthèse perf-draws : pistes, A/B Linux+D3D12, verdict Xbox (base76 rejetée). | livré | 12/12/2026 |
| `ARCH-ALIGNMENT.md` | Réalignement `76ae9448` vs base76 : 1 encoder/1 passe vs passes vivantes ; variantes applicables ou non. | livré | 12/12/2026 |
| `XBOX-FRAME-BUDGET.md` | Budget Xbox A=`c36ba73b` : 39,78 ms = draw 21,98 + attente 17,76 ; budget de référence courant. | livré | 12/12/2026 |
| `XBOX-FRAME-DECOMP.md` | Découpage trame Xbox (fenêtre run2) : RSX occupé 80 %, draw 23,7 ms, falaise 2→3 vb à 26,5 ms. | livré (correctif `before` en tête) | 12/12/2026 |
| `XBOX-FRAME-10LINES.md` | Les 10 lignes Xbox harmonisées (26,37 fps, marges, cible −60 % à 60 fps). | livré | 12/12/2026 |
| `XBOX-PREDICTION.md` | Prédiction A/B bindlayout (g≈6 µs/draw → adopte attendu). | obsolète (réfutée : verdict rejeté) | 12/12/2026 |
| `MIRROR-BUDGET.md` | Budget mirror pour 30/60 fps (plafonds µs/draw selon draws/flip). | livré | 12/12/2026 |
| `BEFORE-BREAKDOWN.md` | `before` ventilé : bind textures 3,19 + vertices 1,73, Σ 6,21 µs/draw (réf.) ; régression base76. | livré | 12/12/2026 |
| `MIRROR-BREAKDOWN.md` | Ventilation mirror sonde ledger (17,4 µs/draw : chunkpost, uniforms+unités, tail). | livré | 12/12/2026 |
| `LEVIERS.md` | Leviers mirror priorisés et ordre de mesure ; aucun levier prouvé gagnant sur Xbox. | livré | 12/12/2026 |
| `NEXT-LEVER.md` | Analyse post-precreate : `vtxcache2` neutre, spikes draw-dominés corrélés `shader dumped`. | livré | 12/12/2026 |
| `VM-VS-XBOX.md` | Mirror apparié VM D3D12 (rejeu) vs Xbox sonde : postes voisins, profils différents. | livré | 12/12/2026 |

## B. Spikes, attente, threads guest et FIFO

| doc | résumé | statut | date |
|---|---|---|---|
| `XBOX-SPIKES.md` | Spikes A/B Xbox : gaps ≥50 ms dominés par l'attente, explosions draw, artefacts sonde. | livré | 12/12/2026 |
| `XBOX-SHADER-SPIKES.md` | Famille 1 : créations pipeline synchrones (méd. 139 ms) corrélées aux dumps shader. | livré | 12/12/2026 |
| `XBOX-WAIT-SPIKES.md` | Famille 2 : trou d'attente FIFO 50–67 ms non instrumenté entre draws et submit. | livré | 12/12/2026 |
| `TEXTURE-DECODE-WAIT.md` | `TextureDecodePool::sync` écarté comme cause des spikes (submit+sync couplés). | livré (hypothèse réfutée) | 12/12/2026 |
| `WAIT-MAP.md` | Cartographie de l'attente 17,76 ms/image sur `76ae9448` (sources, exclusions, variantes). | livré (mention pollless corrigée en contradictions) | 12/12/2026 |
| `FLIP-WAIT-ARBITRAGE.md` | Le FIFO attend sur `sleep_until` (≈4,46 ms/image), jamais `pending_flip` en unlock. | livré | 12/12/2026 |
| `FLIP-REPORT-TIMING.md` | Rapport flip à `present` : gain non prouvé, risque réel (handler tôt, rapport tard). | livré | 12/12/2026 |
| `FLIP-GUEST.md` | Publication flip ≠ blocage guest : le guest est libre, la production part en rafales. | livré | 12/12/2026 |
| `FRAME-MODEL.md` | Modèle de trame : médiane 39,8 ms = draw 22,0 + busy non-draw 5,7 + idle FIFO 12,1. | livré | 12/12/2026 |
| `FIFO-NONDRAW.md` | 5,7 ms busy hors draw par image (flip 4,46 + horspaquets/clear/bulk résiduels). | livré | 12/12/2026 |
| `FIFO-SEMAPHORE.md` | Objet 0x68 exclu : les trous sont la production guest, pas un wait sémaphore. | livré | 12/12/2026 |
| `FIFO-SILENCE.md` | Blocages FIFO draws→submit vus en statique (sémaphore, sync décode, `idle_wait`). | livré (statique) | 12/12/2026 |
| `CPU-FAMINE.md` | Famine hôte plausible mais non prouvée (dumps 3 s ≫ trous 50–67 ms). | livré (non prouvé) | 12/12/2026 |
| `GUEST-WAITS.md` | Sur quoi attendent les threads guest (polls 5,1 ms/130 µs, aucun wait pace unique). | livré | 12/12/2026 |
| `GUEST-POLL-5MS.md` | `main_thread` en `usleep(5100)` @ `0x6297b0` : jointure de thread, pas un limiteur. | livré | 12/12/2026 |
| `PACING-GRID.md` | Grille `next_flip` unlock (59,94 Hz) : règle de pace et simulation par image. | livré | 12/12/2026 |
| `RENDERQUEUE-WAIT.md` | Pourquoi `0x570d4` (RenderQueue) tourne à vide : poll du ring, drain par rafales. | livré | 12/12/2026 |
| `RENDERQUEUE-TIMELINE.md` | Timeline RenderQueue par flip (1 278 intervalles, fenêtre sonde 86,9–148,9 s). | livré | 12/12/2026 |
| `RUN-AHEAD.md` | Trame d'avance : producteur-bound, seul le découplage flip aiderait (anneau guest). | livré | 12/12/2026 |
| `DRAW-P99.md` | Distribution draw Xbox A/B bornée (moyennes 60 présents, `slowframe`, `drawprof2`). | livré | 12/12/2026 |
| `XBOX-THREADS.md` | Threads Xbox calme vs spikes (dumps `status: ppu`, aucune signature thread unique). | livré | 12/12/2026 |
| `PROBE-RUN-COMPARE.md` | Sonde 17:56 vs A/B 17:15 : la sonde gonfle gap/≥50 ms, pas le draw. | livré | 12/12/2026 |
| `READBACK-COST.md` | Readback/OSD Xbox : coût par trame <0,1 ms (sondes CPU), variante no-OSD inerte. | livré | 12/12/2026 |
| `SHADER-CACHE-PERSIST.md` | SPIR-V Xbox persiste sur disque ; seul le pipeplan A/B est gelé (rename Windows). | livré | 12/12/2026 |

## C. Sessions Xbox, protocoles et équité A/B

| doc | résumé | statut | date |
|---|---|---|---|
| `XBOX-SESSION-LOG.md` | Log consolidé 12/12 : témoin `witness-1950` OK, chunk800/interleave rejetés BA, pollless indécis. | livré | 12/12/2026 |
| `ORDER-BIAS.md` | Biais d'ordre BA prouvé : tout BA donne B≈−4 % → A/A puis ABA/ABBA exigés. | livré | 12/12/2026 |
| `FAIR-SESSION-PROTOCOL.md` | Protocole de session équitable (manches appariées, rejet si draws/flip divergent). | livré (protocole+script fair) | 12/12/2026 |
| `XBOX-CROSSCHECK.md` | Cross-check indépendant des verdicts A/B (`xbox_ab_crosscheck.py`, appariement draws). | livré | 12/12/2026 |
| `XBOX-BINDLAYOUT-PROTOCOL.md` | Protocole A/B bindlayout vs `c36ba73b` (build scellé, script prêt au moment de la rédaction). | obsolète (session exécutée, verdict rejeté) | 12/12/2026 |
| `XBOX-CHUNK150-PROTOCOL.md` | Protocole Xbox chunk=150 (sentinelle, A/B apparié, critères ≥2 %). | à tester (non exécuté) | 12/12/2026 |
| `XBOX-PRECREATE-PROTOCOL.md` | Protocole A/B pré-création pipelines vs `c36ba73b` (plan+SPIR-V persistés au chargement). | à tester (aucune session) | 12/12/2026 |
| `XBOX-MIRROR-SESSION.md` | Session mesure mirror 100 % + compteurs d'appels (DLL sonde préparée, non lancée). | à tester (non lancée) | 12/12/2026 |
| `XBOX-INPUT-SCENARIO.md` | Scénario d'entrée Xbox : marche 60 s puis conduite 60 s (fichier `vpad` unique). | livré (scénario défini) | 12/12/2026 |
| `XBOX-MSIX-FALLBACK.md` | Repli MSIX si SMB read-only (procédure prouvée, certificats requis). | livré (GO conditionnel) | 12/12/2026 |
| `XBOX-SESSION-ARCHIVE.md` | Archivage d'une session A/B Xbox sous `evidence/` (script + gardes build-id/verdict). | livré (outillage) | 12/12/2026 |
| `XBOX-GO-CHECKLIST.md` | Go/no-go bindlayout du 12/12 16:27 (NO-GO pré-session : verrou, scripts manquants). | obsolète (NO-GO levé, session faite) | 12/12/2026 |
| `POST-SESSION-DECISION.md` | Matrice de décision post-session bindlayout (adopté/neutre/rejeté/invalide). | livré (branche « rejeté » réalisée) | 12/12/2026 |
| `SESSION-SCRIPTS-AUDIT.md` | Audit des scripts de session Xbox (13 pièges reproduits, patch prêt non appliqué). | livré (audit) | 12/12/2026 |
| `CHUNK800-REJECT.md` | Chunk800 rejeté en A/B 20:38 (CPU moins cher, cadence dégradée 3 vb). | rejeté (BA contesté, voir ORDER-BIAS) | 12/12/2026 |
| `POLLLESS-MECHANISM.md` | Mécanisme du +6,6 % pollless : artefact probable (fenêtres divergentes, A lente). | livré (analyse ; re-test ABA requis) | 12/12/2026 |

## D. Bindlayout (propre vs paquet contaminé)

| doc | résumé | statut | date |
|---|---|---|---|
| `BINDLAYOUT-REFERENCE.md` | Référence unique bindlayout : Δ retenus (RADV/D3D12/GPU-PV), rejetés écartés. | livré | 12/12/2026 |
| `BINDLAYOUT-ARBITRAGE.md` | Arbitrage RADV propre (Δ p50 −1,3) : « BASE76 tient ; MEASURE rejetée ». | livré | 12/12/2026 |
| `BINDLAYOUT-MEASURE.md` | Ancienne campagne Linux (p50 −2,83) sous charge 53–76 sans ABBA ni sha256. | obsolète (PÉRIMÉ/REJETÉ, bandeau) | 12/12/2026 |
| `BINDLAYOUT-BASE76.md` | A/B RADV du paquet `4ac42364` (divergences CMake/object.h incluses). | obsolète (paquet contaminé écarté) | 12/12/2026 |
| `BINDLAYOUT-D3D12.md` | A/B D3D12 VM du paquet `4ac42364` (même contamination). | obsolète (paquet contaminé écarté) | 12/12/2026 |
| `BINDLAYOUT-CLEAN-D3D12.md` | B propre D3D12 VM : p50 13→7 µs/draw (ne prédit pas le verdict Xbox réel). | livré (mesure VM) | 12/12/2026 |
| `BINDLAYOUT-CHUNK-D3D12.md` | `CHUNK_DRAWS` × bindlayout D3D12 : 400 optimal des deux côtés, interaction nulle. | livré | 12/12/2026 |
| `BINDLAYOUT-BGCACHE.md` | Gain bindlayout × cache bg D3D12 : indépendant du cache (amplifié cache OFF). | livré | 12/12/2026 |
| `BINDLAYOUT-CLEAN.md` | B propre `6613a56c` : DLL scellée + preuve monde Linux A/B (prêt pour le go, à l'époque). | livré (Linux ; Xbox rejeté ensuite) | 12/12/2026 |
| `BINDLAYOUT-IDENTITY.md` | Fiche d'identité B propre (branche, md5, build-id, `.text` inchangée au rebuild). | livré | 12/12/2026 |
| `BINDLAYOUT-LEGACY.md` | DLL plan B `bindlayout-legacy-1702` (défaut legacy) : build seul, jamais déployée. | à tester (plan B non déployé) | 12/12/2026 |
| `BINDLAYOUT-WORLD.md` | Monde Linux RADV bl76 vs base76 : Δ mirror −2,43 ; verdict Xbox BLOQUÉ de l'époque. | livré (Δ retenu par REFERENCE) | 12/12/2026 |
| `BINDLAYOUT-MENUS.md` | Frame noire t0/pause noire réfutée : aucune unité manquante prouvée (VERT). | livré | 12/12/2026 |
| `BINDLAYOUT-PIPELINES.md` | Churn pipelines non observé (68=68, 4 masques) ; purger le pipeplan au déploiement. | livré | 12/12/2026 |
| `BINDLAYOUT-SCENES.md` | Menus + 2 zones Harbor RX 6600 : sans régression bloquante sur B propre. | livré | 12/12/2026 |
| `BINDLAYOUT-SOAK.md` | Soak 10 min blclean : navigation bloquée sur titre PSN, stabilité titre, monde non atteint. | livré (échec de navigation) | 12/12/2026 |
| `BINDLAYOUT-EDGECASES.md` | Cas limites menus/pause/premier frame de `6613a56c` (analyse statique). | livré | 12/12/2026 |
| `BINDLAYOUT-REVIEW.md` | Audit pré-A/B du paquet `4ac42364` (devenu abandonné au profit de la B propre). | livré (audit du paquet abandonné) | 12/12/2026 |
| `BINDLAYOUT-REBASE.md` | Cherry-pick de bindlayout sur `unifie` : test scratch aborté (15 hunks + 2 modify/delete). | livré (test aborté, aucun merge) | 12/12/2026 |
| `REPLAY-PIXELPROOF.md` | Preuve pixel du rejeu `capture-cutscene` : delta base76 vs bindlayout-clean nul. | livré | 12/12/2026 |
| `XBOX-BEFORE-ANOMALY.md` | `before` +3 en session BA : imputé à `vtxcache` base76, pas à bindlayout. | livré | 12/12/2026 |

## E. Mirror, record, passes et chunk

| doc | résumé | statut | date |
|---|---|---|---|
| `RECORD-COMPOSITION.md` | Composition du `record` (16,5 ms/image) : appels wgpu/draw sur modèle base76. | base76 non applicable | 12/12/2026 |
| `PASS-COUNT.md` | Passes réelles Xbox ≈6/flip (pas 18) ; structures décrites = base76. | base76 non applicable (sauf comptage Xbox) | 12/12/2026 |
| `PASSES.md` | Coût par passe base76 (15–23 passes/tr. RADV, Finish ≈76 %). | base76 non applicable | 12/12/2026 |
| `CROSSFLUSH.md` | 126 flushs producteurs cross-cible (garde base76, cœur du coût `guard`). | base76 non applicable | 12/12/2026 |
| `ENCODER-COST.md` | Encodeur partagé par segment (`perf/encoderreuse`) : sans gain, non mergée. | rejeté (base76 non applicable) | 12/12/2026 |
| `D3D12-PER-CALL.md` | Coût D3D12 par appel ≈7 µs/draw non chiffrés sur base76 Xbox. | base76 non applicable | 12/12/2026 |
| `MIRROR-COPIES.md` | Copies/hash du mirror wgpu base76 (débit ≈5,6 Go/s, pistes par poste). | base76 non applicable | 12/12/2026 |
| `MIRROR-PLAN.md` | Plan mirror 5 pistes bâti sur `perf/base76` (conception, aucun code). | base76 non applicable | 12/12/2026 |
| `MIRROR-PHASES-LINUX.md` | Chaîne mirror Linux 100 % RADV/rejeu (base `0db9c388`, instrument phases). | livré (sur base76, signalé) | 12/12/2026 |
| `MIRROR-PHASES-QUIET.md` | Mirror-phases à hôte calme sur PC type (mesure tolérée avant la règle noext). | livré (relatif à cette machine) | 12/12/2026 |
| `CHUNK-D3D12.md` | Rejeu D3D12 VM : chunk 150 meilleur (−7 à −8 % `stage_draw`). | livré (corrigé) | 12/12/2026 |
| `CHUNK-VERIFY.md` | Vérification indépendante chunk : D3D12 confirmé, table RADV de CHUNKPOST infirmée. | livré | 12/12/2026 |
| `CHUNKPOST.md` | Définition `chunkpost` + table RADV 400–800 d'époque, jugée incohérente. | obsolète (bandeau « non vérifié ») | 12/12/2026 |
| `CHUNK-POLICY-LINUX.md` | Politique chunk Linux/RADV (rejeu + monde) : 400 ≈ optimum, 0 désastreux. | livré | 12/12/2026 |
| `VARIANT-CHUNK800.md` | Fiche DLL chunk800-1807 (chunk forcé 800, un seul changement vs `c36ba73b`). | rejeté (session BA, voir C) | 12/12/2026 |
| `VARIANT-CHUNK0.md` | Fiche DLL chunk0-2050 (chunk forcé 0) : prédite négative, à ne pas tester. | rejeté (prédit négatif) | 12/12/2026 |
| `UNIFORM-REUSE.md` | Uniformes par contenu : gain net ≤0,3 µs/draw, verdict ne pas activer (base76). | rejeté (ne pas activer) | 12/12/2026 |
| `UNITS-PROOF.md` | Preuve Linux `perf/units` vs base76 : gain nul (Δ unités +0,02). | livré | 12/12/2026 |
| `UNITS-MIRROR2-PROOF.md` | `units-mirror2` vs base76 (Linux calme) : draw systématique, non prêt Xbox. | livré | 12/12/2026 |
| `MIRROR2-VERIFY.md` | Activation `uniform_reuse` par défaut (mirror2) : gain reproduit sur base76. | livré (sur base76, signalé) | 12/12/2026 |
| `USLEEP-LATENCY.md` | Latence `host::sleep_us` Linux/VM + proto spin ≤200 µs (mesure entrelacée). | livré | 12/12/2026 |

## F. File d'exécution, NAS, stack et fusion

| doc | résumé | statut | date |
|---|---|---|---|
| `QUEUE-ORDER.md` | Ordre chiffré de la file Xbox et plan des 6 prochaines sessions (aucun candidat seul à −6,4 ms). | livré (plan courant) | 12/12/2026 |
| `NAS-CANDIDATES.md` | Inventaire NAS `_candidates/gta/` (20 DLL) : doublons, win32 crashées, garder/supprimer. | livré | 12/12/2026 |
| `XBOX-TEST-QUEUE.md` | File de tests Xbox par variante (une DLL = un changement vs `c36ba73b`). | livré (ligne V3 périmée, voir contradictions) | 12/12/2026 |
| `STACK1.md` | Empilement stack1 (+bindlayout contaminé) sur base76, mesure Linux RADV. | base76 non applicable | 12/12/2026 |
| `STACK-CLEAN.md` | Empilement propre sur B (`6613a56c`) vs B vs base76, D3D12 VM. | base76 non applicable | 12/12/2026 |
| `MERGE-PLAN.md` | Plan de fusion `perf/*` → `unifie` (18 branches, aucune fusion effectuée alors). | obsolète (pré-réalignement) | 12/12/2026 |
| `JOURNAL-SUPERVISEUR.md` | Journal des pistes perf-draws (verdicts par branche, chiffres d'époque). | obsolète (repris corrigés ailleurs) | 12/12/2026 |

## G. Forensique build/boot et fiches variantes

| doc | résumé | statut | date |
|---|---|---|---|
| `BOOT-CRASH-FORENSICS.md` | Crashantes Xbox : discriminant parfait GCC posix vs win32-threads ; faux « +0,89 Mo ». | livré | 12/12/2026 |
| `BUILD-RECIPE-FORENSICS.md` | Recette de build imposée : bac neuf `g++-posix`, gate winpthread/KERNEL32, strip. | livré | 12/12/2026 |
| `VARIANT-PRECREATE.md` | Fiche V1 `precreate-1711d` (pré-création au chargement, préflight OK posix). | obsolète (remplacée par `precreate-probe-2021`) | 12/12/2026 |
| `PRECREATE-REVIEW.md` | Revue statique precreate : corrections requises avant build de test (bloquants listés). | livré | 12/12/2026 |
| `VARIANT-GUARDLESS.md` | Variante guardless : absente de `76ae9448` (aucun `guard_sampled`), rien à livrer. | livré † | 12/12/2026 † |
| `CALLCOUNTER-PROBE.md` | Sonde compteurs d'appels : conception (sentinelle, non déployée ; `callperf` à zéro). | à tester (non déployée) | 12/12/2026 |
| `SPU-PROBE-DESIGN.md` | Pourquoi `EV_JOB` est vide sur GTA ; sonde SPU minimale à construire. | à tester (conception) | 12/12/2026 |

## H. Outils, harnais et rejeu

| doc | résumé | statut | date |
|---|---|---|---|
| `HARNAIS-AB.md` | Harnais A/B de rejeu réel (tourniquet, IC95, rejeu rep 0 jetée). | livré (outillage) | 12/12/2026 |
| `FRAMES-REPORT-TOOL.md` | `frames_report.py` : dépouillement par image de la sonde `frames.bin`. | livré (outillage) | 12/12/2026 |
| `FRAMETIMELINE-TOOL.md` | `frametimeline_report.py` : rapporteur par image sur CSV timeline (aucun run). | livré (outillage) | 12/12/2026 |
| `MIRROR-REPORT-TOOL.md` | `mirrorphases_report.py` : tableau phases post-session mirror + compteurs d'appels. | livré (outillage) | 12/12/2026 |
| `WINREPLAY-PACKAGE.md` | Paquet winreplay corrigé (B propre `6613a56c`, ancien paquet contaminé retiré). | livré | 12/12/2026 |
| `WINREPLAY-GPUPV.md` | Rejeu GPU-PV Hyper-V (gpupv1) : base76 vs paquets bindlayout, Δ p50. | livré | 12/12/2026 |
| `profil-rejeu.md` | Ventilation rejeu réel Linux d'époque (`bind_for`, cache OFF→ON). | livré (d'époque ; voir RAPPORT-FINAL §1) | 12/12/2026 |

## I. Preuves objectives — `evidence/`

| doc | résumé | statut | date |
|---|---|---|---|
| `evidence/INDEX.md` | Pack de preuves reproductibles perf-draws (CSV, extraits, captures ≤640 px). | livré (§optimisée périmée, voir contradictions) | 12/12/2026 |
| `evidence/xbox_ref_metrics.md` | Mesures console de référence GTA (26,37 fps, fenêtre 114–169 s). | livré (données) | 12/12/2026 |
| `evidence/xbox_ref_log_extract.md` | Extrait borné du log de référence (`build: id`, SPIKE, slowframe, pipelines). | livré (données) | 12/12/2026 |
| `evidence/xbox-frame-summary.md` | Découpage final de la trame Xbox (référence vs base76, fenêtres citées). | livré | 12/12/2026 |
| `evidence/xbox-frame-lines.md` | Preuves horodatées ligne à ligne du découpage de la trame Xbox. | livré | 12/12/2026 |
| `evidence/xbox-probe-manifest.md` | Manifeste du pack sonde critpath/ledger (fichiers, tailles, md5, limites). | livré | 12/12/2026 |
| `evidence/xbox-probe-session-extract.md` | Extrait `session.log` de la session sonde critpath/ledger Xbox. | livré (données) | 12/12/2026 |
| `evidence/xbox-probe-ps3base-extract.md` | Extrait `ps3base.log` sonde (build id, ledger, drawprof2, fifo, usleep). | livré (données) | 12/12/2026 |
| `evidence/d3d12_tableau.md` | Détail par run D3D12 VM + compteurs d'appels v3 (4,479 appels/draw). | livré (données) | 12/12/2026 |
| `evidence/linux-world-proof.md` | Preuve de chargement monde Linux de la combinaison base76 (captures avant/après). | livré | 12/12/2026 |
| `evidence/ctest-bindlayout-clean.md` | Preuve ctest de `perf/bindlayout-clean` (`6613a56c`, builds stub/WebGPU). | livré | 12/12/2026 |
| `evidence/xbox-bindlayout-2026-12-12/verdict.md` | Verdict A/B apparié Xbox bindlayout : **rejeté** (fps −1,39 %, draw +0,63 ms). | livré (rejet consigné) † | 12/12/2026 † |
| `evidence/xbox-bindlayout-2026-12-12/RESUME-10-LIGNES.md` | Résumé 10 lignes de la session xbox-bindlayout (verdict, md5 restaurés, captures). | livré † | 12/12/2026 † |
| `evidence/xbox-bindlayout-2026-12-12/manifest.md` | Manifeste de la session xbox-bindlayout du 12/12 (sources, tailles, horodatages). | livré † | 12/12/2026 † |

## Annexe — fichiers non-md de `docs/perf/` et `evidence/`

Racine `docs/perf/` (hors `.md` ci-dessus) :

- `precreate-1711d-preflight.txt` † — sortie du pré-vol DLL de `precreate-1711d` (VERDICT OK, référencée par `VARIANT-PRECREATE.md`).
- `session-scripts-audit.patch` — patch de l'audit scripts de session (311 lignes, prêt, non appliqué ; voir `SESSION-SCRIPTS-AUDIT.md`).

`evidence/` (fichiers non-md, par dossier ; les `.md` sont en table I) :

- `evidence/` : `ab_summary.csv`, `base76-after-ly-640.jpg`, `base76-before-ly-640.jpg`, `blm-base76-boot5.jpg`, `blm-base76-load80.jpg`, `blm-base76-m1.jpg`, `blm-base76-pause.jpg`, `blm-base76-pause2.jpg`, `blm-base76-t0.jpg`, `blm-base76-z2t0.jpg`, `blm-blclean-boot5.jpg`, `blm-blclean-legacy-pause.jpg`, `blm-blclean-legacy-t0.jpg`, `blm-blclean-load80.jpg`, `blm-blclean-m1.jpg`, `blm-blclean-pause.jpg`, `blm-blclean-pause2.jpg`, `blm-blclean-t0.jpg`, `blm-blclean-z2t0.jpg`, `bls-base76-m1.jpg`, `bls-base76-m2.jpg`, `bls-base76-pause.jpg`, `bls-base76-t0.jpg`, `bls-base76-t30.jpg`, `bls-base76-t60.jpg`, `bls-base76-z2.jpg`, `bls-blclean-m1.jpg`, `bls-blclean-m2.jpg`, `bls-blclean-t0.jpg`, `bls-blclean-t30.jpg`, `bls-blclean-t60.jpg`, `bls-blclean-z2.jpg`, `d3d12_summary.csv`, `probe-t0.jpg`, `probe-t30.jpg`, `probe-t60.jpg`, `ref-t0.jpg`, `ref-t30.jpg`, `ref-t60.jpg`, `xbox-probe-critpath-summary.json`, `xbox_ref_metrics.csv` (41 fichiers).
- `evidence/bl76-world-harbors-rx6600/` : `base76-t0.jpg`, `base76-t30.jpg`, `base76-t60.jpg`, `bl76-t0.jpg`, `bl76-t30.jpg`, `bl76-t60.jpg` (6 fichiers).
- `evidence/bl76-world-rtx4060/` : `base76-t0.jpg`, `base76-t30.jpg`, `base76-t60.jpg`, `bl76-t0.jpg`, `bl76-t30.jpg`, `bl76-t60.jpg` (6 fichiers).
- `evidence/soak-bindlayout-clean/` : `base76-t180-small.png`, `base76-t180.png`, `base76-t300-small.png`, `base76-t300.png`, `end-small.png`, `end.png`, `mid1-small.png`, `mid1.png`, `mid2-small.png`, `mid2.png`, `monitor-base76.tsv`, `monitor-blclean.tsv` (12 fichiers).
- `evidence/xbox-bindlayout-2026-12-12/` : `A-nav-extract.log`, `A-ps3base-extract.log`, `A-t0.jpg`, `A-t30.jpg`, `A-t60.jpg`, `B-nav-extract.log`, `B-ps3base-extract.log`, `B-t0.jpg`, `B-t30.jpg`, `B-t60.jpg`, `session-extract.log`, `verdict.json` (12 fichiers).

Corrections appliquées par les docs source (inchangées ici) : `CHUNKPOST.md`
et `CHUNK-D3D12.md` via `CHUNK-VERIFY.md` ; décompositions Xbox via
`BEFORE-BREAKDOWN.md` ; structures base76 via `ARCH-ALIGNMENT.md` ;
paquet `4ac42364` via `BINDLAYOUT-REFERENCE.md` et `BINDLAYOUT-ARBITRAGE.md`.

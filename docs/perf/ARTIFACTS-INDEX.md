# ARTIFACTS-INDEX — `_candidates/gta/` (flux SMB, aucun run)

Inventaire relu en flux (`smbclient dir` + `get <id>.json -`,
`//192.168.100.100/xbox-dev/_candidates/gta`, 13/12 nuit) : **75 DLL, 75 JSON,
10 autres fichiers** (relu 13/12 02:30, flux SMB). Aucune DLL copiée sur noext, aucun serveur HTTP.
`md5 court` = 8 hex du JSON NAS (complet dans le JSON, à relire en flux avant
lancement) ; taille = `dir` NAS (conforme au champ JSON quand il existe).
Statuts : `officielle` / `remplacée` / `inutilisable` / `sonde` / `en réserve` / `prête` / `en build` / `étude seule` (relu 13/12).
Familles `FAMILY-STATUS` : (a) pipelines, (b) attente au flip, (c) uploads
(réfutée), (e) mixte draw+attente/record, (f) résiduel.

## Remplacements imposés (ne pas lancer les remplacées)

- `frames-hist-2155` **remplacée** par `frames-hist-2332` (2155 sans la chaîne
  `GOWA_FRAMES_HIST` : le pré-contrôle `--probe frames-hist` refuse).
- `finishgate-fix-0038` **REJETÉE** (session 01:35–01:42 BA, équité `comparable` :
  Δgap +4,06 ms IC95 [3,05 ; 5,02], spikes/min 77,9→141,3, p99 66,85→69,65 ms) —
  retirée de la pile ; voir `FINISHGATE-REJECTED.md`. `finishgate-2242` remplacée
  (et également écartée avec elle).
- `pipecache-nofs-0039` **inutilisable** (flush jamais atteint : seul appelant
  `shutdown()` sans appelant, arrêt par `ExitProcess` ; `NOFS-TWO-BOOT`).
  `pipecache-disk-2350` reste valide (voir §Prêt).
- `async-20261212` **remplacée** par `asyncpipe-posix-2357` (même levier
  `698af0d8`, mais 2357 ajoute file bornée 16 + compteurs
  `created_async/created_sync/queue` ; 20261212 n'expose aucun compteur).
- `gridanchor-0011` **remplacée** par `gridanchor-hist-0025` (`ddb5ff56…`, 63593472 o, commit `fc0d1624` sur `a41410d6` : même grille t0+k·P + hist portable ; `-0025` relu en flux porte `sessionframes`×2 + `GOWA_FRAMES_HIST`×3, `-0011` 0/0 — ne pas lancer `-0011` en `--probe`).
- `gridanchor-hist-0025` **écartée** (session 02:24–02:31, A=`frames-hist-2332`, `rejete`/`neutre`, `xbox-grid-report.py` INVALIDE : `k_resync` 27,8 %, GVBS1 absent) — grille déjà précise <1 ms, resyncs pendant les stalls ; voir `GRIDANCHOR-RESULT.md`. Ne pas relancer.
- `presentmode-0012` **remplacée** par `presentmode-hist-0157` (`1bc80a05…`, 63594496 o, commit `d1860322` sur `b2c2b742` : même levier present + hist portable, EXE coquille `Grove-presentmode-0012.exe` réutilisé ; `-0157` relu en flux porte `sessionframes`×2 + `GOWA_FRAMES_HIST`×3, `-0012` 0/0 — ne pas lancer `-0012` en `--probe`).
- `nopace-2342` **remplacée** par `nopace-hist-*` **à livrer** (aucune DLL `nopace-hist` sur le NAS au relu 02:30 ; branche `perf/nopace-hist` `10569925` poussée sur origin = `de0ac661` + hist portable `10569925`, aucun paquet déposé — ne pas lancer `nopace-2342` en `--probe`, voir §Ce qui manque encore).
- Les `-live` **gelées/absentes** du NAS (sauf `finishgate-live-0040`) :
  `texmemo2-live`, `ringbatch-live`, `pollless-live`, `unifone-live`,
  `putspin-live` — ne pas les lancer en Live A/B.

## Table des artefacts

| build-id | md5 (8) | taille (o) | famille | statut | compteur mécanisme exposé | session qui doit l'utiliser |
|---|---|---|---|---|---|---|
| `async-20261212` | `b188c1f6` | 63584768 | (a) pipelines | remplacée (→`asyncpipe-posix-2357`) | non (async sans compteur) | aucune |
| `asyncpipe-1931` | `32e5ba46` | 63584768 | (a) pipelines | remplacée (doublon `698af0d8`) | non | aucune |
| `asyncpipe-posix-2043` | `1b8589ed` | 63584768 | (a) pipelines | remplacée (doublon `698af0d8`) | non | aucune |
| `asyncpipe-posix-2357` | `180e6762` | 63585280 | (a) pipelines | officielle | oui : `created_async/created_sync/queue` | mécanisme asyncpipe (fair ABBA) |
| `bindmemo-2142` | `faf1af27` | 63580160 | (e) record bind | en réserve | oui : `bindmemo skipped/emitted` | fair ABBA (classe b) |
| `chunk0-2050` | `a7711871` | 63578624 | (e) submit/chunk | en réserve (famille jugée) | partiel : `chunkpost`, submits/trame | aucune (courbe chunk close-out) |
| `chunk1600-1812` | `d806128d` | 63578624 | (e) submit/chunk | en réserve (prédit ≤ chunk800) | partiel : idem | aucune |
| `chunk800-1807` | `1ca387d1` | 63578624 | (e) submit/chunk | en réserve (rejetée −4 %) | partiel : idem | aucune |
| `chunkbudget-2056` | `ed7c509e` | 63578624 | (e) submit/chunk | officielle (S4) | oui : lignes `chunk [budget_us]` | S4 fair ABBA |
| `clearless-2011` | `8439c557` | 63580672 | (e) record clear | officielle (S3) | oui : `cl_deferred/cl_skipped` | S3 fair ABBA |
| `constmemo-2228` | `f315dd43` | 63581184 | (e) record VP | en réserve | oui : `constmemo saved/emitted` | fair ABBA |
| `drawgroups-0152` | `1714f975` | 63580160 | sonde draws (taille/distance) | sonde (mesure seule) | oui : `drawgroups: v1..v5/d_lt1..d_gt100/total_us` (0 chaîne sonde hist) | session mesure bras unique (aucune `--probe` appariée) |
| `e458dfb0-2026-12-12` | `64877ba5` | 64480768 | (e) prio PPU | inutilisable (win32, crash boot) | indirect (`gap_prod_to_draw`) | aucune |
| `earlypresent-2040` | `8a398524` | 63579648 | (b) tail/flip | en réserve | partiel : `flip_wait` (sonde) | fair ABBA classe d/P3 |
| `fifoaffinity-1918` | `e1b2c015` | 63580160 | (b/e) affinité FIFO RSX | en réserve | indirect (trous FIFO) | fair ABBA |
| `fifospin-2304` | `f3d51dbf` | 63580160 | (b) attente flip | en réserve ⚠ préflight absent du JSON (0 chaîne sonde hist) | oui : `fifospin spins/sleeps` | fair ABBA mécanisme seul après rejeu préflight ; `fifospin-hist-*` à livrer (branche `54dfd82e` poussée, aucun paquet NAS) |
| `finishgate-2242` | `214ede3f` | 63580160 | (b) finish chunk | remplacée (→`finishgate-fix-0038`) | partiel : `waits/chunk/frame` seuls | aucune |
| `finishgate-fix-0038` | `988f1ec2` | 63595008 | (b) finish/attente | **REJETÉE** (perte mesurée, hors pile) | **absent du binaire** (`finishgate-mech` : 0 hit vérifié) | aucune — session 01:35–01:42 close, `FINISHGATE-REJECTED.md` |
| `finishgate-live-0040` | `bf429821` | 63594496 | (b) finish (live) | en réserve (même levier rejeté en `--probe`) | oui : `finishgate live: mode=` + hist | Live A/B phases off/on seulement si variante N chunks relancée |
| `framebudget-0014` | `3f1aaa07` | 64438272 | (e)/(f) sonde draw/wait/submit | sonde | oui : `framebudget: draw_ms/top1/top5/submit_ms/wait_ms/vb/total_ms` + `-win` | sonde #1 (bras unique, sans `--probe`) |
| `framebudget-wtex-0054` | `619da73a` | 64441856 | (c) sonde uploads | sonde | oui : idem + `wtex/wbytes/texcrea/evict` | sonde uploads (réserve) |
| `framebudget-hist-0117` | `56dd9a18` | 63599616 | (e)/(f) sonde + hist | **prête** (combiné livré) | oui : `framebudget:` + `sessionframes`/`GOWA_FRAMES_HIST` (flux relu) | fair ABBA `--probe` (A=`frames-hist-2332`) |
| `frames-hist-2155` | `95c30d24` | 63591936 | sonde hist | remplacée (→`frames-hist-2332`) | oui : `hist_*` (mais non armable en `--probe`) | aucune |
| `frames-hist-2332` | `fbb1c43f` | 63591936 | sonde hist | officielle (bras A) | oui : `hist_*` + `frames.bin` GFRM1 | bras A de toute session `--probe frames-hist` |
| `frames-timeline-2050` | `a30f2e6c` | 63591936 | sonde timeline | sonde | oui : `frametimeline.csv/frames.bin/summary` | session T timeline |
| `gpustamp-2212` | `6c728c38` | 63592960 | sonde fence GPU | sonde | oui : `gpu_ms/gpu_done_ns/gpu_submit` | session sonde (réserve) |
| `gridanchor-0011` | `afdfe955` | 63580672 | (b) grille flip | remplacée (→`gridanchor-hist-0025`) | oui : `err_us p95/max` (0 chaîne sonde hist) | aucune en `--probe` |
| `gridanchor-hist-0025` | `ddb5ff56` | 63593472 | (b) grille flip + hist | **écartée** (session 02:24–02:31 `rejete`/`neutre`, outil INVALIDE) | oui : `gridanchor: err_us p50/p95/max k_resync` + hist (flux relu) | aucune — voir `GRIDANCHOR-RESULT.md` |
| `guestprio-2220` | `4e0140d6` | 63579136 | (e) production put | en réserve | partiel : trous/`gap` (sentinelle `guestprio_off`) | fair ABBA (surveiller audio) |
| `interleave-1720` | `5edcf7f7` | 63587840 | (e) vertex decode | en réserve (rejet provisoire, doublon vtxoffload) | oui : `vtxinterleave hits/miss` | aucune sauf retest motivé |
| `lodcull-0145` | `8faca39b` | 63579648 | étude LOD (retrait draws) | **étude seule** (hors pile, accord Maxime requis) | oui : `PS3BASE_LODCULL_MIN_VERTS` éteint par défaut (0 chaîne sonde hist) | aucune sans accord — prototype figé |
| `nopace-2342` | `b4da5549` | 68606719 | (b) attente flip | remplacée (→`nopace-hist-*` à livrer) | partiel : ≥50 ms/p99 (0 chaîne sonde hist) | aucune en `--probe` (à livrer en `-hist`) |
| `pipecache-disk-2350` | `57a253e2` | 63619072 | (a) pipelines | officielle | oui : `loaded/created/missed/hits` | deux-boots ≤960 s (`--probe frames-hist`) |
| `pipecache-nofs-0039` | `baecc3a1` | 63619584 | (a) pipelines | inutilisable (flush jamais atteint) | exposé mais jamais atteint (`flush`/`deferred_writes`) | aucune — ne pas utiliser |
| `pipememo-2128` | `ed57b31b` | 63579648 | (e) record pipeline | en réserve | oui : `pipememo skipped/emitted` | fair ABBA |
| `pollless-1927` | `3646bdb0` | 68598164 | (e) record poll | remplacée (→`pollless-2120`) | partiel : `c_poll` si activé | aucune |
| `pollless-2120` | `530358f9` | 63578624 | (e) record poll | officielle (S2) | partiel : `c_poll` / record | S2 fair ABBA |
| `pollless-probe-2009` | `f215d616` | 68619211 | (e) poll + sonde | sonde (confirmation S2) | oui : histo + `flip_wait/overlap` | S2-conf. seule (smoke-test exigé) |
| `pollonce-2110` | `0032ed50` | 67831095 | (e) record poll | en réserve (S6 si S2 non rejetée) | partiel : `c_poll` | S6 fair ABBA conditionnelle |
| `ppuprio-20261212` | `d27e9798` | 63579136 | (e) prio PPU | en réserve (garde ppuprio) | non/indirect (`gap_prod_to_draw`) | fair ABBA (un seul ppuprio) |
| `ppuprio-posix-2041` | `80b0b453` | 63579136 | (e) prio PPU | remplacée (→`ppuprio-20261212`) | indirect | aucune |
| `precreate-1711d` | `e1e2d768` | 63588864 | (a) pipelines | remplacée (→`precreate-posix-2350`) | oui : `created at load` (1 ligne) | aucune |
| `precreate-posix-2350` | `353d5b26` | 63588864 | (a) pipelines | en réserve | oui : `pipelines created at load` | deux-boots/l1+l2 sans purge (mécanisme seul) |
| `precreate-probe-2021` | `3395c736` | 63601664 | (a) pipelines + sonde | remplacée (→`-posix-2350`/`-walk-0030`) | oui : `created at load` + `sessionframes` | aucune |
| `precreate-walk-0030` | `b571bc27` | 63608832 | (a) pipelines | remplacée en `--probe` (→`precreate-walk-hist-0126`) | oui : `listed/created/missed/async/sync` (0 chaîne sonde hist) | mécanisme seul sans `--probe` ; en `--probe` préférer `-hist-0126` |
| `precreate-walk-hist-0126` | `e6714984` | 63621632 | (a) pipelines + hist | **prête** | oui : `listed/created/missed/async/sync` + `sessionframes`/`GOWA_FRAMES_HIST` (flux relu) | deux-boots `--probe` / fair ABBA (A=`frames-hist-2332`) |
| `presentmode-0012` | `fb2680f6` | 67834391 | (b) present FIFO | remplacée (→`presentmode-hist-0157`) | oui : `presentmode requested/got/images`, `present_wait_us p50/p95/max` (0 chaîne sonde hist) | aucune en `--probe` |
| `presentmode-hist-0157` | `1bc80a05` | 63594496 | (b) present FIFO + hist | **prête** | oui : `present_wait_us p50/p95/max` + `sessionframes`/`GOWA_FRAMES_HIST` (flux relu) ; EXE coquille réutilisé | fair ABBA `--probe` (A=`frames-hist-2332`) + déploiement EXE manuel `GROVE-EXE-REF`, captures t0/t30/t60 |
| `procprio-2117` | `0d3dcac1` | 63579136 | (e) prio processus | en réserve | indirect (trous) | fair ABBA (surveiller audio) |
| `putspin-2015` | `53f762bc` | 63579648 | (b) put FIFO | en réserve | partiel : fenêtre `fifo` idle + `gap_prod_to_draw` | fair ABBA |
| `ringbatch-2137` | `dfbdea2c` | 63579648 | (c) ring uploads | en réserve | oui : `ringbatch` emits/wrap | fair ABBA P2 |
| `ringsize-2144` | `106ab596` | 63578624 | (c) ring upload 128 Mo | en réserve | partiel : attentes fence/rings recréés | fair ABBA (risque mémoire) |
| `slowdraw-2324` | `2b39a882` | 63587328 | sonde draw lent | sonde | oui : `slowdraw:` top10 + p50/p95/p99/max | session sonde lenteurs |
| `statememo-2023` | `bec0359f` | 63579648 | (e) record état | officielle (S1) | oui : `statememo saved/emitted` | S1 fair ABBA |
| `spikestack1-0120` | `fc79fd09` | 63630336 | pile spike + hist | **prête** (v1 ; v2 en build) | oui : piles `precreate`/`finishgate`/`unifone`/`texmemo2` + `sessionframes`/`GOWA_FRAMES_HIST` (flux relu) | fair ABBA `--probe` (A=`frames-hist-2332`) ; préférer `spikestack2-*` quand livrée |
| `spikestack2-0157` | `79a6d0ef` | 63623680 | pile spike + hist (sans finishgate) | **prête** (flux relu 13/12 02:47 : md5/taille/JSON conformes, `pipecache:`/`unifone:`/`texmemo:`/`stack2:`/`sessionframes`/`GOWA_FRAMES_HIST` présents, `finishgate` 0) | oui : `pipecache-disk` + `unifone` + `texmemo2` + `stack2:` facteurs/cumuls + `sessionframes`/`GOWA_FRAMES_HIST` | BA `--probe frames-hist` budget 480 (A=`frames-hist-2332`) — plan `SPIKESTACK2-SESSION.md`, dry-run exit 0 |
| `sublock-2140` | `bab27c60` | 63579136 | (b) verrou 2 vb | en réserve (reportée) | indirect : vblanks/flip | aucune sauf requalification gigue/P3 |
| `submitbatch2-2126` | `8784aeb0` | 63579648 | (e) submit | en réserve | oui : submits/trame, `submit_span` | fair ABBA (P2 avant) |
| `texbatch-2050` | `ec613397` | 63580160 | (c) uploads file | officielle (S5) | partiel : `upload_bytes` inchangé, pics wtex | S5 fair ABBA (P2 avant) |
| `texbudget-2145` | `90351e58` | 63578624 | (c) budget tex | en réserve | partiel (compteurs base, pas de ligne dédiée) | fair ABBA si rouverte (préférer `-mech`) |
| `texbudget-mech-0044` | `b88769c3` | 63592960 | (c) budget tex | en réserve (famille réfutée) | oui : `texbudget-mech uploads/upload_bytes/evict/resident_mb` | mécanisme (c) si rouverte |
| `texmemo2-2134` | `a0e5b18b` | 63581184 | (e/c) bind tex | en réserve | oui : `texmemo saved/emitted` | fair ABBA P2 |
| `texprewarm-2305` | `e0e8a7f9` | 63581184 | (c) prewarm uploads | en réserve | oui : `preloaded/bytes/skipped` + log `texprewarm` | fair mécanisme (1 session) |
| `texthreads-1811` | `fdb55195` | 63621120 | (c) threads tex | inutilisable (win32, crash boot) | indirect (uploads/draw) | aucune |
| `texthreads-1919` | `c4aa47fc` | 63579136 | (c) threads tex | en réserve (posix, garde) | indirect | fair ABBA P2 |
| `timeres-2345` | `991bc91e` | 63579648 | timer réveil | officielle (mécanisme seul) | oui : `wake_err_us p50/p95/max` (0 chaîne sonde hist) | fair mécanisme timer sans `--probe` ; `timeres-hist-*` à livrer (branche `5c73182c` poussée, aucun paquet NAS) |
| `timers-2205` | `5b9533f0` | 63588352 | sonde postes | sonde | oui : `timers agg` médiane/p95 par poste | session sonde postes |
| `unifone-2206` | `7fef010b` | 63579136 | (e) uniform ring | en réserve (mesure via `-hist`) | oui : ligne `unifone:` reserves/directes | fair BA (préférer `unifone-hist-2332`) |
| `unifone-hist-2332` | `ab65a9a4` | 63593984 | (e) uniform + sonde | officielle | oui : `unifone:` + `hist_*` | UNIFONE-HIST BA `--probe` |
| `vblanksync-2316` | `22b220cd` | 68626474 | (b) sonde vblank | sonde | oui : GVBS1 (`nb_vb`, `attendu_vblank_us`) | session sonde #7 |
| `vslots2-2156` | `aaa60b32` | 63578624 | (e) vertex slots | en réserve ⚠ préflight absent du JSON | oui : ligne `vslots2` croissante | fair ABBA P2 après rejeu préflight |
| `vtxcache2-1839` | `57268e84`† | 64439808 | (e) vertex cache | inutilisable (sans JSON, déjà jugée neutre) | inconnu (pas de JSON) | aucune |
| `vtxoffload-1916` | `17e72927` | 63583232 | (e) vertex offload | remplacée (doublon `interleave-1720`) | oui : `vtx offload chunks/inline/stolen` | aucune |
| `warmwalk-0032` | `e217c832` | 63584256 | (a)+(c) préchauffe | en réserve | oui : `warmwalk frames/pipes/uploads/ms` | fair BA (préférer `-hist`) |
| `warmwalk-hist-0115` | `dd30cf5d` | 63597056 | (a)+(c) préchauffe + sonde | officielle | oui : `warmwalk:` + `hist_*` | ABBA `--probe` (A=`frames-hist-2332`) |
| `witness-1950` | `078a9bb5` | 63578112 | témoin | officielle (S0, B `--aa` figé) | n/a (bruit A/A) | S0 A/A |

† md5 de `PREFLIGHT-ABI.md` : `vtxcache2-1839` n'a **aucun JSON** sur le NAS.

⚠ Piège md5 : le runbook `docs/perf/MECHANISM-RUNBOOK.md` (copie moteur)
cite `CAND_MD5=13279135…` pour pipecache — c'est le **commit** `13279135`,
pas le md5. Le md5 JSON/NAS de `pipecache-disk-2350` est `57a253e2…`
(ci-dessus). Toujours relire le JSON NAS, jamais deviner.

## Doublons et fichiers sans JSON

- **Aucun md5 dupliqué** (67 JSON à md5 distincts) ; les égalités de taille
  (ex. 63578624 ×8) ne sont pas des doublons de contenu.
- **Même commit, même levier** : asyncpipe `698af0d8`
  (`async-20261212` = `asyncpipe-1931` = `asyncpipe-posix-2043`, tous
  remplacés par `asyncpipe-posix-2357`) ; ppuprio `e458dfb0`
  (`ppuprio-20261212` garde, `ppuprio-posix-2041` remplacée,
  `e458dfb0-2026-12-12` win32 inutilisable) ; pollless `9487ca86`
  (`pollless-2120` garde = `pollless-1927`) ; texthreads (`1919` posix garde
  = `1811` win32) ; vertex (`vtxoffload-1916` ≈ `interleave-1720`) ;
  precreate (`1711d`/`probe-2021` → `posix-2350`, `walk-0030` distinct) ;
  texbudget (`2145` levier, `mech-0044` levier+ligne) ; warmwalk
  (`0032`, `hist-0115`) ; unifone (`2206`, `hist-2332`) ; framebudget
  (`0014`, `wtex-0054`). Overlap à ne pas empiler : les mémos record
  (`statememo`/`bindmemo`/`constmemo`/`pipememo`/`texmemo2`).
- **Sans JSON** : `vtxcache2-1839.dll` (seule DLL sans JSON). Inversement
  `Grove-presentmode-0012.json` sans DLL : livré avec le `.exe` UWP du même
  nom (hors périmètre GTA).
- **Préflight absent du JSON** : `fifospin-2304`, `vslots2-2156` (à rejouer
  avant lancement) ; champ `commit` absent : `chunk1600-1812`,
  `pipecache-disk-2350`, `pipecache-nofs-0039`, `precreate-1711d`,
  `precreate-posix-2350` (traçabilité manquante, md5/taille présents).
- **Hors candidats** (10 autres fichiers) : `Grove-presentmode-0012.exe`, `fifoprio-outgta-0206.tgz`,
  `clearless-tree.tgz`, `guestprio-wgpu.tgz`, `guestprio-out-gta.tgz`,
  `pipememo-2128-wgpu_backend.cpp`, `pipememo-2128.diff`,
  `guestprio-2220-preflight.txt`, `ppuprio-posix-2041-preflight.txt`,
  `procprio-2117-preflight.txt`. Aucun fichier à 0 o.

## Ce qui est prêt à lancer

Gabarit fair (ABBA, `--dry-run` d'abord, session 0 valide) — remplacer
`<id>`/`<md5>`/`<taille>` par la ligne du tableau :

```sh
AA_NOISE_FILE=/root/Dev/ps3/xbox-proof/fair-session-aa/aa-noise.json \
FAIR_VPAD_FILE=/root/Dev/ps3/xbox-proof/vpad-frozen.txt \
B_MD5=<md5 complet JSON> B_SIZE=<taille> EXPECT_B_ID=<id> \
/root/Dev/ps3/xbox-proof/scripts/xbox-fair-ab-session.sh --require-aa --order ABBA \
  smb:_candidates/gta/<id>.dll <id>
```

Sessions prêtes (commandes exactes ; `--dry-run` d'abord partout) :

```sh
# S0 A/A témoin (obligatoire avant tout --require-aa) :
FAIR_VPAD_FILE=/root/Dev/ps3/xbox-proof/vpad-frozen.txt \
/root/Dev/ps3/xbox-proof/scripts/xbox-fair-ab-session.sh --aa --order ABBA \
  smb:_candidates/gta/witness-1950.dll aa

# #1 pipecache deux-boots (boot2 loaded>0 exigé ; md5 = JSON, pas 13279135) :
cd /root/Dev/ps3/moteur/ps3base2 && CAND_MD5=57a253e243ef03893e4bb89ae113efee \
CAND_SIZE=63619072 EXPECT_ID=pipecache-disk-2350 BUDGET=960 \
scripts/xbox-two-boot-session.sh --probe frames-hist \
  smb:_candidates/gta/pipecache-disk-2350.dll pipecache-2350

# Sonde framebudget, bras unique sans --probe (B sans sentinelle hist :
# lecture intra-bras framebudget-win, pas de Δ apparié) :
B_MD5=3f1aaa07d1573496eae1a34c2c133093 B_SIZE=64438272 EXPECT_B_ID=framebudget-0014 \
scripts/xbox-fair-ab-session.sh --order BA \
  smb:_candidates/gta/framebudget-0014.dll framebudget-probe

# finishgate-fix-0038 : REJETÉE — ne plus lancer (session 01:35–01:42 close,
# voir FINISHGATE-REJECTED.md). Commande historique, à titre d'archive :
# A_SRC=smb:_candidates/gta/frames-hist-2332.dll A_MD5=fbb1c43f067fded4ce823aa051a0584a \
# A_SIZE=63591936 EXPECT_A_ID=frames-hist-2332 \
# B_MD5=988f1ec267bfdf1e77a479de5449e7b6 B_SIZE=63595008 EXPECT_B_ID=finishgate-fix-0038 \
# scripts/xbox-fair-ab-session.sh --probe frames-hist --order BA \
#   smb:_candidates/gta/finishgate-fix-0038.dll finishgate-fix

# finishgate-live, une session en phases (seule -live livrée) :
LIVE_MD5=bf4298216749cd69ff129b7187c8892f LIVE_SIZE=63594496 EXPECT_ID=finishgate-live-0040 \
scripts/xbox-live-ab-session.sh --phases off:60,on:60,off:60,on:60 \
  smb:_candidates/gta/finishgate-live-0040.dll finishgate-live-0040

# unifone-hist BA --probe (fiche UNIFONE-HIST-SESSION, A=2332) :
cd /root/Dev/ps3/xbox-proof && A_SRC='smb:_candidates/gta/frames-hist-2332.dll' \
A_MD5=fbb1c43f067fded4ce823aa051a0584a A_SIZE=63591936 EXPECT_A_ID=frames-hist-2332 \
B_MD5=ab65a9a4cc88b046193827d8ca2c5d1c B_SIZE=63593984 EXPECT_B_ID=unifone-hist-2332 \
BUDGET=480 ./scripts/xbox-fair-ab-session.sh --probe frames-hist --order BA \
  'smb:_candidates/gta/unifone-hist-2332.dll' unifone-hist-2332

# warmwalk-hist ABBA --probe (A=2332, même gabarit) :
A_SRC=smb:_candidates/gta/frames-hist-2332.dll A_MD5=fbb1c43f067fded4ce823aa051a0584a \
A_SIZE=63591936 EXPECT_A_ID=frames-hist-2332 \
B_MD5=dd30cf5db06833dec4aa91491c720f13 B_SIZE=63597056 EXPECT_B_ID=warmwalk-hist-0115 \
scripts/xbox-fair-ab-session.sh --probe frames-hist --require-aa --order ABBA \
  smb:_candidates/gta/warmwalk-hist-0115.dll warmwalk-hist-0115

# precreate-walk, mécanisme seul sans --probe (B sans sonde : la version
# --probe de PRECREATE-WALK-SESSION échouera sur sessionframes armed) :
CAND_MD5=b571bc273bf19d933bf2c3afc8bc0619 CAND_SIZE=63608832 \
EXPECT_ID=precreate-walk-0030 BUDGET=960 \
scripts/xbox-two-boot-session.sh --no-purge \
  smb:_candidates/gta/precreate-walk-0030.dll precreate-walk-0030
```

Prêtes via le gabarit fair ci-dessus (md5/taille au tableau) :
`asyncpipe-posix-2357` (`180e6762…`/63585280, compteur async),
`timeres-2345` (`991bc91e…`/63579648, `wake_err_us`), `vblanksync-2316`
sonde (`22b220cd…`/68626474, GVBS1, sentinelle `sessionframes`),
S1 `statememo-2023`, S2 `pollless-2120`, S3 `clearless-2011`,
S4 `chunkbudget-2056`, S5 `texbatch-2050`, S6 `pollonce-2110`
(si S2 non rejetée) — détails `EXEC-PLAN.md`.

## Ce qui manque

- **Paquets `-live` absents** : `texmemo2-live`, `ringbatch-live`,
  `pollless-live`, `unifone-live`, `putspin-live` (seule `finishgate-live-0040`
  est livrée ; les autres sont gelées, ne pas lancer en Live A/B).
- **Combiné sonde+framebudget** : `framebudget-0014` (et `wtex-0054`) sans
  sentinelle `sessionframes`/`GOWA_FRAMES_HIST` → pas de session `--probe`
  appariée possible avant un rebuild combiné scellé.
- **Combinés hist** : `precreate-walk-0030` et `precreate-posix-2350` sans
  sonde portable → `--probe` impossible (mécanisme seul ; `-hist-0126` livrée
  pour walk). `presentmode-hist-0157` livrée et prête (voir tableau) ;
  `gridanchor-hist-0025` livrée mais **écartée** (`GRIDANCHOR-RESULT.md`).
- **JSON** : `vtxcache2-1839.json` absent ; préflights à rejouer
  (`fifospin-2304`, `vslots2-2156`) ; champ `commit` absent sur 5 JSON
  (voir §Doublons) ; commande du JSON `finishgate-fix-0038` encore en
  A=`frames-hist-2155` (corrigée ci-dessus en A=`frames-hist-2332`).
- **Prérequis session** : un `aa-noise.json` valide (session 0) est exigé par
  `--require-aa` ; sans lui, seules les sessions sans `--require-aa`
  (deux-boots, bras unique, live) sont lançables.

## Ce qui manque encore (relu 13/12 02:30)

- **`fifoprio` sans paquet** : seule trace NAS `fifoprio-outgta-0206.tgz` (10351300 o, arbre `out-gta/` seul, **aucune DLL**, aucun JSON). Branche `perf/fifoprio` `5c58350c` poussée sur origin — build + dépôt NAS restants (statut : **en build** côté code, **inutilisable** côté NAS tant qu'aucune DLL).
- **`chunksmall` en build** : branche `perf/chunksmall` `404da0f7` (corrections namespace 02:26–02:27) poussée sur `dev` uniquement (absente d'`origin` au relu) ; aucune DLL/JSON `chunksmall-*` sur le NAS — **en build**, ne pas lancer.
- **`spikestack2` livrée** : `spikestack2-0157` (`79a6d0ef…`/63623680 o) relue en flux le 13/12 — voir ligne du tableau et `SPIKESTACK2-SESSION.md` (préparation, aucun run). `spikestack1-0120` (`fc79fd09…`) reste livrée mais inclut le `finishgate` rejeté : ne plus lancer comme pile.
- **`timeres-hist-*`, `fifospin-hist-*`, `nopace-hist-*` sans paquet** : branches `5c73182c` / `54dfd82e` / `10569925` poussées sur origin, hist portable committé, mais **aucune DLL sur le NAS** au relu 02:30. En attendant, `timeres-2345`, `fifospin-2304` (⚠ préflight à rejouer) et `nopace-2342` restent lançables en mécanisme seul sans `--probe` ; `nopace-2342` est marquée remplacée ci-dessus dès que `nopace-hist-*` sera déposée.
- **Chaînes de sonde absentes (flux relu)** : `drawgroups-0152`, `lodcull-0145`, `timeres-2345`, `fifospin-2304`, `nopace-2342`, `presentmode-0012`, `gridanchor-0011` ne portent ni `sessionframes` ni `GOWA_FRAMES_HIST` (0 hit) → aucune session `--probe frames-hist` ; `presentmode-hist-0157`, `spikestack1-0120`, `framebudget-hist-0117`, `precreate-walk-hist-0126` les portent (×2/×3 en ASCII/UTF16) et sont prêtes (`gridanchor-hist-0025` les porte aussi mais est écartée ; `spikestack2-0157` relu en flux 13/12 : `sessionframes`×2 + `GOWA_FRAMES_HIST`×3).

**Fidélité (superviseur)** : runtime seulement, jamais le rendu ; retirer des draws (LOD/culling/fréquence) = étude seule sans accord de Maxime. Pile restante (image identique) : `pipecache` + coût CPU par draw (`DRAWS-MODEL` : insuffisant pour 100 % ≤33,4 ms).

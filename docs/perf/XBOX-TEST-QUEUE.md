# XBOX-TEST-QUEUE — file des variantes réellement armables (aucun run)

> **Un levier n'entre dans la file qu'après `xbox-nas-verify` ARMABLE ; md5 relu en flux = seule autorité ; le nom du fichier contient le build-id.**

`xbox-nas-verify.py` relu en flux SMB (`get … /dev/stdout`, aucune copie locale, aucun serveur HTTP, aucun run) le 13/12 ~08:14 CET, puis `ringmap-fix-0638` redéposé par `smbclient put` et relu depuis le NAS le 13/12 08:19-08:20 CET = **ARMABLE** (exit 0). Seules les DLL **ARMABLE** figurent dans la file ordonnée ; les absentes sont hors file, en bas. Une copie locale sous `/root/Dev/ps3/moteur/_candidates/gta/` hors share SMB ne vaut jamais dépôt. Verdict : Δgap apparié ±10 % IC95<0 **et** Δ≥3 vb<0 **et** Δ≥4 vb non dégradé (IC95) ; pixel `diff=0` exigé sur tout levier visuel.

## File ordonnée

| # | Variante | Build-id | md5 (flux relu) | Taille (o) | Ce qu'elle teste | Critère de verdict | Statut |
|---|---|---|---|---|---|---|---|
| 1 | frustumcull-guards | `frustumcull-guards-0723` | `74341685dc4152106e337a3716bcb62d` | 63597056 | Cull exact ON via sentinelle `frustumcull_on` (gardes viewport/flot/MV/topo, `why[11]`/`vpwhy[3]`) — **seul levier « nombre de draws »** | Manche ON : `skipped/tested` ≥25 % = bascule jalon, ≥10 % = levier, <10 % = abandon ; `us/tested`<1 µs ; preuve pixel 200 paires `diff=0` ; Δgap apparié ±10 % IC95<0, Δ≥3 vb<0, Δ≥4 vb non dégradé ; divergent = rejet | **Prête — décide du jalon** (ARMABLE SF+ GOWA+ ARM+ cpt 3/3) |
| 2 | spikestack3 | `spikestack3-0554` | `9ccd1043548d0f8531ce74cc7c1a6e49` | 63637504 | Pile `pipecache-disk` + `mirror-lite` + greffe `stageu-lite` (`_STAGEU` déjà dans mirror-lite) — **pile en gap** | Δgap apparié ±10 % IC95<0, Δ≥3 vb<0, Δ≥4 vb non dégradé, `stack3: pipecache=1 mirror=1 stageu=1`, pixel identique ; candidate jalon (2 sessions) | **Prête — ARMABLE** (SF+ GOWA+ ARM+ cpt 5/5) |
| 3 | mirror-lite | `mirror-lite-hist-0452` | `e9844786ee6b70f277859a64b62103d0` | 63610368 | Lots mirror-lite (`_BGKEY/_BE/_STAGEU/_PROBES/_DUMMY/_CLOCKS/_MISC/_COUNTERS`) — **seul acquis, à verrouiller** | 2e session ABBA : Δgap apparié ±10 % ≤−1,5 ms IC95<0, Δ≥3 vb apparié <0 pt, Δ≥4 vb non dégradé, pixel identique (1re session : −4,37 ms prouvés) | **Prête — confirmation** (ARMABLE SF+ GOWA+ ARM+ cpt 3/3) |
| 4 | spikestack5 | `spikestack5-0750` | `c55e3e94dce0c0160d4dd33c438b8d17` | 63642112 | `spikestack4` + frustumcull gardé (`1f0ebfc3`, ligne `stack5:`) — **après manche ON #1** | Seulement si #1 `skipped/tested` ≥10 % + preuve pixel 200 `diff=0` ; Δgap apparié ±10 % IC95<0, Δ≥3/Δ≥4 vb appariés, pixel `diff=0` | **Prête — ARMABLE, après #1** (SF+ GOWA+ ARM+ cpt 4/4) |
| 5a | ringmap-fix | `ringmap-fix-0638` | `89d1978fc249a6ee450e80888886cf65` | 63596032 | Ring mappé par segment frais + repli historique prouvé (`CopyDst`), correctif identite buffer-octets — **levier seul, avant mirrormap** | `mode=mapped`, `writes=mapped+fallback`, `fallback=0` en régime, `copy_saved_bytes=direct`, `remaps=segments`, Δgap apparié ±10 % IC95<0, Δ≥3/Δ≥4 vb, pixel `diff=0` (contre-épreuve `PS3BASE_RING_MAP=0`) | **Prête — ARMABLE** (SF+ GOWA+ ARM+ cpt 3/3 ; redéposée SMB 13/12 08:19 CET, md5 NAS relu) |
| 5a bis | mirrormap | `mirrormap-0714` | `04bca3f5a68be87d83f3bd3378d3bb77` | 63639040 | Pile `pipecache-disk` + `mirror-lite` + `ringmap-fix` (écriture directe prioritaire, repli `_STAGEU` unique) — **après son levier seul** | Après `ringmap-fix` seul prouvé : `writes=mapped+fallback`, `fallback=0` en régime, `ringmap=mapped`, `remaps=segments`, Δgap apparié ±10 % IC95<0, Δ≥3/Δ≥4 vb, pixel `diff=0` (+ contre-épreuve `PS3BASE_RING_MAP=0`) | **Prête — ARMABLE, conditionnée** (SF+ GOWA+ ARM+ cpt 8/8 ; dépend de #5a `ringmap-fix` seul) |
| 5b | stack-pdb | `stack-pdb-0721` | `76d20386d79659fe6357faaf2c68c666` | 63650304 | Pile `pipecache-disk` + `mirror-lite` + `drawbatch-fix` (ligne `stackpdb:`) — **après son levier seul** | Après `drawbatch-fix` seul sans crash : `merged>0` exigé, `DEVICE_LOST=0`, Δgap apparié ±10 % IC95<0, Δ≥3/Δ≥4 vb, pixel `diff=0` | **Prête — ARMABLE, conditionnée** (SF+ GOWA+ ARM+ cpt 5/5 ; redéposée, fiche corrigée) |
| 6 | smallcull16 | `smallcull16-0745` | `8c24f8ad3769e60a031ab01fddb2d865` | 63595008 | Cull des petits draws (seuil fixe 16), armée par **présence** de `smallcull_on` — **accord Maxime requis** (divergent attendu) | `mode=ON|OFF` vérifié au boot, `smallcull: tested=… skipped>0 skipped_us>0 threshold=16` ; `xbox-pixel-proof --min 200` doit dire `divergent` ; usage réel hors périmètre sans accord explicite de Maxime ; Δgap/Δ≥3/Δ≥4 appariés | **Prête — ARMABLE, accord Maxime** (SF+ GOWA+ ARM+ cpt 3/3) |
| 7a | winlite | `winlite-0651` | `41babff2462e7059e5eb7842fde6d753` | 63593984 | Relevé texture unique/unité, mips précalculés, `DrawInputs` sans memset | `reg_reads/units` ≈1,0 ON, Δgap apparié ±10 % IC95<0, Δ≥3/Δ≥4 vb, pixel identique obligatoire — après les autres (pixel lourd) | **Prête — ARMABLE** (SF+ GOWA+ ARM+ cpt 3/3) |
| 7b | residprobes | `residprobes-0641` | `d009d1c62c1ddd1d8dc681d3d2af6534` | 63592448 | Sondes résiduelles gatées (défaut OFF) | Mesure seule, `gated=off` par défaut ; relue ARMABLE par le même passage (SF+ GOWA+ ARM+ cpt 3/3) | **Prête — jamais en prod** |

## Hors file (armables, usage borné ou conditionnés)

| Variante | Build-id | md5 | Taille (o) | Rôle | Statut |
|---|---|---|---|---|---|
| spikestack4 | `spikestack4-0714` | `4d77c528be5009f549afc9408c9b894b` | 63641088 | `spikestack3` + frustumcull sentinelle (ancien, non gardé) | ARMABLE (cpt 1/1) — ne pas lancer avant manche ON #1 ≥10 % ; `spikestack5` le remplace |
| drawbatch-fix | `drawbatch-fix-0525` | `03e08663f5c976d2e0c74945a66a234a` | 63601664 | Fusion des draws (BG cache) — **levier seul de `stack-pdb`** | ARMABLE ; JSON NAS absent : compteurs non vérifiés |
| stageu-lite | `stageu-lite-0617` | `0ca4aab49a515acb8aa750b37dcfe8fb` | 63591936 | Lot `_STAGEU` seul — **sous-ensemble de mirror-lite, ne pas empiler** | ARMABLE, test isolé seulement |
| drawgroups-fix | `drawgroups-fix-0514` | `ec7ef90dc73bd67834dde3caf1802612` | 63593472 | Mesure draws par tranche de taille (corrigée) | ARMABLE, mesure seule |
| frustumcull (env) | `frustumcull-0515` | `2f2982911176caf9d75465edd9cd7da7` | 63596032 | Même cull, activation par env (pas de sentinelle) | ARMABLE — doublon de #1, ne pas empiler |
| presentmode-hist | `presentmode-hist-0157` | `1bc80a0597e25654285b469fcd786066` | 63594496 | Référence `BufferCount=2`, kill-switch de `presentq3` | ARMABLE — mesure seule |
| frames-hist-vb2 | `frames-hist-vb2-0838` | `bcd3b1aec8c8050fd6978519c431e589` | 63596032 | Histogramme portable + `GVBS1` exact (delta `g_vb_seq`, sans `round()`) — **bras A exact-vb, remplace `frames-hist-2332` quand les seuils ≥3/≥4 vb décident** | ARMABLE (SF+ GOWA+ ARM+ cpt 3/3) — mesure seule, voir `VARIANT-FRAMES-VB2.md` |

## Non armables (hors file, motifs relus)

| Candidat | Motif relu | Fiche précédente | Statut |
|---|---|---|---|
| `ringmap-fix-0638` | présent NAS depuis 13/12 08:19 CET (redépôt `smbclient put`, md5 NAS relu `89d1978f…`, 63 596 032 o) | « déposé » corrigé | **En file #5a** (levier seul, avant `mirrormap`) — voir file ordonnée |
| `slowdraw2-*` | Aucun build-id `slowdraw2-*` sur le NAS (`ls *slowdraw2*` négatif) ; seul `slowdraw-2324` présent, NON-ARMABLE (sentinelles SF/ARM/GOWA absentes, JSON `dll` vide) | « code seul, non livrée » | **Hors file** |
| `presentq3-*` | Aucun `presentq3-*` sur le NAS (`ls *presentq3*` négatif) ; `presentmode-hist-0157` ARMABLE est la référence, pas le levier | absent (réfuté, `PRESENT-REFUTATION`) | **Hors file — pas de créneau** |
| `pipepre-*` | Aucun `pipepre-*` sur le NAS (`ls *pipepre*` négatif) | absent (piste `UNEXPLORED-RECORD`) | **Hors file** |

## Obsolète

- `winline-0651` (copie locale, `41babff2462e7059e5eb7842fde6d753`) : même build que `winlite-0651`, mal nommé — **obsolète**, ne pas lancer.

## Interdites — ne jamais lancer

| Build-id | md5 | Taille (o) | Motif |
|---|---|---|---|
| `drawbatch-0329` | `352d46967cc4a4e7f22adf782fd23430` | 63601152 | Crash en session (manche B avortée avant le monde), `merged` non prouvé |
| `ringmap-0455` | `e99314bc1d2c78eddbc717971d1d309b` | 63594496 | Code corrompu (re-map impossible, repli invalide) |
| `ringmap-fix-0623` | artefact intermédiaire (absent du NAS) | — | Sans le rejeu d'identité buffer ; remplacé par `ringmap-fix-0638` |
| `frustumcull-sentinel-0555` | `2833144e6ba611cd5991b4d891470203` | 63596032 | **Remplacée par `frustumcull-guards-0723`** : ne lit jamais le viewport, accepte les VP à flot comme inconditionnels — un draw visible peut disparaître |

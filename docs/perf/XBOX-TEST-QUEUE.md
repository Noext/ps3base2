# XBOX-TEST-QUEUE — file des variantes prêtes (aucun run)

> **Règle : une variante = un seul changement vs `c36ba73b` ; le nom du fichier doit contenir le build-id exact ; md5 relu en flux = seule autorité.**

`xbox-nas-verify.py` relu en flux SMB (`smbclient get … /dev/stdout`, aucune copie locale, aucun serveur HTTP, aucun run) le 13/12 ~07:47 CET, puis correctif stack-pdb ~07:xx (`stack-pdb-0721` redéposé en flux NAS, md5+taille relus conformes, ARMABLE) sur les 10 DLL ci-dessous. **Écarts annoncés vs lus** : `spikestack4-0714` annoncé livré (md5 `4d77c528…`) est **absent du NAS** (copie locale `_candidates/gta/` seulement) — non armable tant qu'il n'est pas redéposé sur `xbox-dev` ; `stack-pdb-0721` (md5 `76d20386…`) était dans le même cas au premier dépôt (cache local de la machine de build confondu avec le NAS, aucun `smbclient put` exécuté) puis redéposé en flux NAS et relu conforme (md5+taille, ARMABLE) — voir #6b. `ringmap-fix-0638` toujours absent du NAS. Aucun autre écart : chaque md5/taille lu = md5 de fiche. Verdict : Δgap apparié ±10 % IC95<0 **et** Δ≥3 vb<0 **et** Δ≥4 vb non dégradé (IC95) ; pixel `diff=0` exigé sur tout levier visuel.

## File ordonnée

| # | Variante | Build-id | md5 (flux relu) | Taille (o) | Ce qu'elle teste | Critère de verdict | Statut |
|---|---|---|---|---|---|---|---|
| 1 | frustumcull-guards | `frustumcull-guards-0723` | `74341685dc4152106e337a3716bcb62d` | 63597056 | Cull exact ON via sentinelle `frustumcull_on` (gardes viewport/flot/MV/topo, `why[11]`/`vpwhy[3]`) | Manche ON : `skipped/tested` ≥25 % = bascule jalon, ≥10 % = levier, <10 % = abandon ; `us/tested`<1 µs ; preuve pixel 200 paires `diff=0` ; Δgap apparié ±10 % IC95<0, Δ≥3 vb<0, Δ≥4 vb non dégradé ; divergent = rejet | **Prête — décide du jalon** (ARMABLE SF+ GOWA+ ARM+ cpt 3/3 ; `-0555` remplacée) |
| 2 | mirror-lite | `mirror-lite-hist-0452` | `e9844786ee6b70f277859a64b62103d0` | 63610368 | Lots mirror-lite (`_BGKEY/_BE/_STAGEU/_PROBES/_DUMMY/_CLOCKS/_MISC/_COUNTERS`) | 2e session ABBA : Δgap apparié ±10 % ≤−1,5 ms IC95<0, Δ≥3 vb apparié <0 pt, Δ≥4 vb non dégradé, pixel identique (1re session : −4,37 ms prouvés) | **Prête — confirmation** (ARMABLE SF+ GOWA+ ARM+ cpt 3/3) |
| 3 | spikestack3 | `spikestack3-0554` | `9ccd1043548d0f8531ce74cc7c1a6e49` | 63637504 | Pile `pipecache-disk` + `mirror-lite` + greffe `stageu-lite` (`_STAGEU` déjà dans mirror-lite) | Δgap apparié ±10 % IC95<0, Δ≥3 vb<0, Δ≥4 vb non dégradé, `stack3: pipecache=1 mirror=1 stageu=1`, pixel identique ; candidate jalon (2 sessions) | **Prête — ARMABLE** (SF+ GOWA+ ARM+ cpt 5/5) |
| 4 | spikestack4 | `spikestack4-0714` | — (absente du NAS ; fiche `4d77c528be5009f549afc9408c9b894b`, copie locale seulement) | 63641088 (annoncée) | spikestack3 + frustumcull (ancien, non gardé) | Seulement si frustum vivant (`skipped` ≥10 % + preuve OK) ; Δgap apparié ±10 % IC95<0, Δ≥3/Δ≥4 vb, pixel `diff=0` | **Bloquée — annoncée livrée, absente du NAS** |
| 4bis | spikestack5 | — (code seul, non livrée) | — | — | spikestack4 + frustumcull gardé (`1f0ebfc3`, ligne `stack5:`) | Idem #4, après manche ON isolée de #1 | **Bloquée — branche `perf/spikestack5`, aucune DLL NAS** |
| 5a | ringmap-fix | `ringmap-fix-0638` | — (absente du NAS) | — (locale 63596032) | Rings mappés frais après Unmap, repli CopyDst prouvé | `mode=mapped`, `fallback=0`, `copy_saved_bytes=direct`, pixel identique, Δgap/Δ≥3/Δ≥4 appariés | **Bloquée — à déposer sur le NAS** |
| 5b | mirrormap | `mirrormap-0714` | `04bca3f5a68be87d83f3bd3378d3bb77` | 63639040 | Pile `pipecache-disk` + `mirror-lite` + `ringmap-fix` (écriture directe prioritaire, repli `_STAGEU` unique) | Après `ringmap-fix` seul prouvé : `writes=mapped+fallback`, `fallback=0` en régime, `ringmap=mapped`, `remaps=segments`, Δgap apparié ±10 % IC95<0, Δ≥3/Δ≥4 vb, pixel `diff=0` (+ contre-épreuve `PS3BASE_RING_MAP=0`) | **Prête — ARMABLE, après #5a seul** (SF+ GOWA+ ARM+ cpt 8/8) |
| 6a | drawbatch-fix | `drawbatch-fix-0525` | `03e08663f5c976d2e0c74945a66a234a` | 63601664 | Fusion des draws (BG cache) | Monde 20 s atteint, `merged>0`, `emitted>0`, pixel identique, Δgap/Δ≥3/Δ≥4 appariés | **Prête — ARMABLE** (SF+ GOWA+ ARM+ ; JSON NAS absent : compteurs non vérifiés) |
| 6b | stack-pdb | `stack-pdb-0721` | `76d20386d79659fe6357faaf2c68c666` | 63650304 | Pile `pipecache-disk` + `mirror-lite` + `drawbatch-fix` (ligne `stackpdb:`) | Après `drawbatch-fix` seul sans crash : `merged>0` exigé, `DEVICE_LOST=0`, Δgap apparié ±10 % IC95<0, Δ≥3/Δ≥4 vb, pixel `diff=0` | **Prête — ARMABLE, après #6a seul** (SF+ GOWA+ ARM+ cpt 5/5 ; premier dépôt local seulement, redéposé flux NAS et relu md5+taille conformes) |
| 7a | winlite | `winlite-0651` | `41babff2462e7059e5eb7842fde6d753` | 63593984 | Relevé texture unique/unité, mips précalculés, `DrawInputs` sans memset | `reg_reads/units` ≈1,0 ON, Δgap apparié ±10 % IC95<0, Δ≥3/Δ≥4 vb, pixel identique obligatoire — après les autres (pixel lourd) | **Prête — ARMABLE** (SF+ GOWA+ ARM+ cpt 3/3) |
| 7b | slowdraw2 | — (code seul, non livrée) | — | — | Sonde par draw opt-in (défaut OFF, seuil 3× médiane, max 20 lignes/img) | Mesure seule (`PS3BASE_SLOWDRAW` on) : lignes `slowdraw:` présentes, ≥300 img ; jamais un levier | **Bloquée — branche `perf/slowdraw2`, aucune DLL NAS** |
| 7c | residprobes | `residprobes-0641` | `d009d1c62c1ddd1d8dc681d3d2af6534` | 63592448 | Sondes résiduelles gatées (défaut OFF) | Mesure seule, `gated=off` par défaut | **Prête — jamais en prod** |

## Hors file (prêtes, usage borné)

| Variante | Build-id | md5 | Taille (o) | Rôle | Statut |
|---|---|---|---|---|---|
| stageu-lite | `stageu-lite-0617` | `0ca4aab49a515acb8aa750b37dcfe8fb` | 63591936 | Lot `_STAGEU` seul — **sous-ensemble de mirror-lite, ne pas empiler** | Prête, test isolé seulement |
| drawgroups-fix | `drawgroups-fix-0514` | `ec7ef90dc73bd67834dde3caf1802612` | 63593472 | Mesure draws par tranche de taille (corrigée) | Prête, mesure seule |
| frustumcull (env) | `frustumcull-0515` | `2f2982911176caf9d75465edd9cd7da7` | 63596032 | Même cull, activation par env (pas de sentinelle) | Doublon de #1, ne pas empiler |

## Obsolète

- `winline-0651` (copie locale, `41babff2462e7059e5eb7842fde6d753`) : même build que `winlite-0651`, mal nommé — **obsolète**, ne pas lancer.

## Interdites — ne jamais lancer

| Build-id | md5 | Taille (o) | Motif |
|---|---|---|---|
| `drawbatch-0329` | `352d46967cc4a4e7f22adf782fd23430` | 63601152 | Crash en session (manche B avortée avant le monde), `merged` non prouvé |
| `ringmap-0455` | `e99314bc1d2c78eddbc717971d1d309b` | 63594496 | Code corrompu (re-map impossible, repli invalide) |
| `ringmap-fix-0623` | artefact intermédiaire (absent du NAS) | — | Sans le rejeu d'identité buffer ; remplacé par `ringmap-fix-0638` |
| `frustumcull-sentinel-0555` | `2833144e6ba611cd5991b4d891470203` | 63596032 | **Remplacée par `frustumcull-guards-0723`** : ne lit jamais le viewport, accepte les VP à flot comme inconditionnels — un draw visible peut disparaître |

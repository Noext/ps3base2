# XBOX-TEST-QUEUE — file des variantes prêtes (aucun run)

> **Règle : une variante = un seul changement vs `c36ba73b` ; le nom du fichier doit contenir le build-id exact ; md5 relu en flux = seule autorité.**

Relu en flux SMB (`get … /dev/stdout | md5sum`, `wc -c`) le 13/12 ~07:10 CET, sans copie locale ni serveur HTTP. Toute DLL absente du NAS est marquée bloquée, jamais supposée livrée. Correction spikestack3 ~07:35 : première « livraison » = copie locale seulement (absente du partage, vérifié `xbox-nas-verify`/`smbclient ls`) ; redéposée sur `xbox-dev` et relue en flux (md5 `9ccd1043…`, ARMABLE).

## File ordonnée

| # | Variante | Build-id | md5 (flux relu) | Taille (o) | Ce qu'elle teste | Critère de verdict | Statut |
|---|---|---|---|---|---|---|---|
| 1 | frustumcull (sentinelle) | `frustumcull-sentinel-0555` | `2833144e6ba611cd5991b4d891470203` | 63596032 | Cull exact ON via sentinelle présence `frustumcull_on` | Manche ON : `skipped/tested` ≥25 % = bascule jalon, ≥10 % = levier, <10 % = abandon ; preuve pixel 200 paires OK ; divergent = rejet | **Prête — décide du jalon** |
| 2 | mirror-lite | `mirror-lite-hist-0452` | `e9844786ee6b70f277859a64b62103d0` | 63610368 | Lots mirror-lite (`_BGKEY/_BE/_STAGEU/_PROBES/_DUMMY/_CLOCKS/_MISC/_COUNTERS`) | 2e session ABBA : Δdraw IC95<0, % ≥3/≥4 vb ajustés @1000, pixel identique (1re session : −4,37 ms prouvés) | **Prête — confirmation** |
| 3 | spikestack3 | `spikestack3-0554` | `9ccd1043548d0f8531ce74cc7c1a6e49` | 63637504 | Pile `pipecache-disk` + `mirror-lite` + greffe `stageu-lite` (`_STAGEU` déjà dans mirror-lite) | % ≥3/≥4 vb ajustés @1000, Δ draw ms, Δ µs/draw, pixel identique ; candidate jalon | **Prête — relue flux NAS 07:35, ARMABLE** |
| 4 | spikestack4 | — (non livrée) | — | — | spikestack3 + frustumcull | Seulement si frustum vivant (`skipped` ≥10 % + preuve OK) | **Bloquée — absente du NAS** |
| 5 | ringmap-fix | `ringmap-fix-0638` | — (absente du NAS ; copie locale `_candidates/gta/` : `89d1978fc249a6ee450e80888886cf65`) | 63596032 (locale) | Rings mappés frais après Unmap, repli CopyDst prouvé | `mode=mapped`, `fallback=0`, `copy_saved_bytes=direct`, pixel identique, Δdraw<0 | **Bloquée — à déposer sur le NAS** |
| 6 | drawbatch-fix | `drawbatch-fix-0525` | `03e08663f5c976d2e0c74945a66a234a` | 63601664 | Fusion des draws (BG cache) | Monde 20 s atteint, `merged>0`, `emitted>0`, pixel identique | **Prête** (JSON NAS absent : DLL seule) |
| 7 | winlite | `winlite-0651` | `41babff2462e7059e5eb7842fde6d753` | 63593984 | Relevé texture unique/unité, mips précalculés, `DrawInputs` sans memset | `reg_reads/units` ≈1,0 ON, Δdraw ≤−0,3 ms IC95<0, pixel identique obligatoire — après les autres (pixel lourd) | **Prête** (déposée 07:10, pendant l'inventaire) |

## Hors file (prêtes, usage borné)

| Variante | Build-id | md5 (flux relu) | Taille (o) | Rôle | Statut |
|---|---|---|---|---|---|
| stageu-lite | `stageu-lite-0617` | `0ca4aab49a515acb8aa750b37dcfe8fb` | 63591936 | Lot `_STAGEU` seul — **sous-ensemble de mirror-lite, ne pas empiler** | Prête, test isolé seulement |
| drawgroups-fix | `drawgroups-fix-0514` | `ec7ef90dc73bd67834dde3caf1802612` | 63593472 | Mesure draws par tranche de taille (corrigée) | Prête, mesure seule |
| frustumcull (env) | `frustumcull-0515` | `2f2982911176caf9d75465edd9cd7da7` | 63596032 | Même cull, activation par env (pas de sentinelle) | Doublon de #1, ne pas empiler |
| residprobes | `residprobes-0641` | `d009d1c62c1ddd1d8dc681d3d2af6534` | 63592448 | Sondes résiduelles gatées (défaut OFF) | Prête à mesurer, **jamais en prod** |

## Obsolète

- `winline-0651` (copie locale, `41babff2462e7059e5eb7842fde6d753`) : même build que `winlite-0651`, mal nommé — **obsolète**, ne pas lancer.

## Interdites — ne jamais lancer

| Build-id | md5 | Taille (o) | Motif |
|---|---|---|---|
| `drawbatch-0329` | `352d46967cc4a4e7f22adf782fd23430` | 63601152 | Crash en session (manche B avortée avant le monde), `merged` non prouvé |
| `ringmap-0455` | `e99314bc1d2c78eddbc717971d1d309b` | 63594496 | Code corrompu (re-map impossible, repli invalide) |
| `ringmap-fix-0623` | artefact intermédiaire (absent du NAS) | — | Sans le rejeu d'identité buffer ; remplacé par `ringmap-fix-0638` |

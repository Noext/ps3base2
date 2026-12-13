# XBOX-TEST-QUEUE — file des variantes armables (aucun run)

> **RÈGLE DURE — un build-id = un run, `gta_walk` seulement, aucune boucle automatique, un seul run en file à la fois. Jamais deux DLL du même nom ; un build-id déjà consommé ne se relance pas. `gta_drive` est INTERDIT.**

Relevé en flux SMB (`smbclient -Tc - | tar -xOf - | md5sum`, aucune copie locale, aucun serveur HTTP, aucun run) le 13/12/2026 17:55–18:45 CET sur `//192.168.100.100/xbox-dev/_candidates/gta` (140 DLL au dernier `ls` à 18:42). Tailles recoupées au `ls` SMB. `xbox-nas-verify.py` le 13/12 18:00 sur `frustumcull-guards-0723`, `residprobes-0641`, `slowdraw2-0649` : **PRÊT**, exit 0 (`SF+ GOWA+ ARM+ cpt 3/3`). Le même outil sur `storefast2-2045` donne `NON-ARMABLE` (sentinelles de sonde absentes) : c'est un **levier**, comme `opt3-2100` — md5 et taille conformes, armement à vérifier sur pièce.

**Déposés pendant le relevé, non évalués : `fncount-2130`, `opt3b-2200`, `ppuprof-1903`** (apparus au `ls` de 18:42, hors périmètre de cette file). md5 non relu, statut inconnu : **ne pas soumettre** avant `python3 scripts/xbox-nas-verify.py <id>` et décision explicite.

## PRÊTES — ≥2 exigées, md5 relus au 13/12 18:00–18:45

| build-id | md5 relu (flux) | taille (o) | ce que ça teste | statut |
|---|---|---|---|---|
| `frustumcull-guards-0723` | `74341685dc4152106e337a3716bcb62d` | 63597056 | Cull exact ON par sentinelle `frustumcull_on` (gardes viewport/flot/MV/topo, `why[11]`/`vpwhy[3]`) — seul levier « nombre de draws » | **PRÊTE** — 1 run, décide du jalon |
| `residprobes-0641` | `d009d1c62c1ddd1d8dc681d3d2af6534` | 63592448 | Sondes résidus gatées OFF par défaut (`PS3BASE_RESID_PROBES=1` restaure l'historique), compteurs `residprobes:` | **PRÊTE** — 1 run de mesure |
| `slowdraw2-0649` | `f4913be67bedb762d2f34d532757743d` | 63601152 | Top des draws lents par image (`slowdraw:` draw_us, rank, topo, vcount, upload) | **PRÊTE** — 1 run de mesure |
| `storefast2-2045` | `9b932bae69d10feb3391f68b1db5f27c` | 63580160 | `rsv::store_range` rapide + `mark_line` par CAS (`GOWA_RSV_FAST=0` restaure) — corrige le gel `storefast-1810` | **PRÊTE** — levier, 1 run : d'abord `flips>2000`, puis p50/spikes ; `mark_cas_fail` non nul est normal |

`storefast2-2045` a été **déposé le 13/12 18:42** (`.dll` + `.json`), puis relu en flux : md5 `9b932bae69d10feb3391f68b1db5f27c`, taille 63580160 — **conformes au JSON**. Anomalie antérieure notée : absent du NAS à 18:03, aucune trace du md5 dans les dépôts/docs. `xbox-nas-verify.py` : `NON-ARMABLE` pour sentinelles absentes (levier, pas sonde), md5/taille conformes.

## EN COURS DE RUN — ne pas relancer

| build-id | md5 relu (flux) | taille (o) | ce que ça teste | statut |
|---|---|---|---|---|
| `opt3-2100` | `e55c432469319e4d91207449fc3eb92f` | 66201600 | UN changement : compilation `-O3` du runtime et du code PPU (+ `-fno-semantic-interposition -fno-plt`) | **EN COURS DE RUN** — soumis, en file ; même image, 3–8 % CPU PPU en moins |
| `ppuprof-1902` | `35d1f05ab990c148c3c4628b127214d3` | 62198272 | PURE MESURE, cible corrigée : sampler armé sur `MainThread` seulement ; top30 + pairs à 60 s | **EN COURS DE RUN** — soumis, en file ; attendant `ppuprof: samples= >10000`, `top=` non vide |

## ARCHIVE — ne pas rejouer

| build-id | md5 relu | taille (o) | ce que ça teste | statut |
|---|---|---|---|---|
| `storefast-1810` | `4f216c3dbb7f1d15d1a3898125646125` | 63605359 | `rsv` sans verrou de groupe si page sans waiter (`GOWA_RSV_FAST=0` coupe) | **ARCHIVE — gel, `flips=1`** ; correctif CAS = `storefast2` |
| `schedfix-1930` | `b2ce8388572f53db76d4401e17212476` | 67831984 | Épinglage MainThread c0@3, FIFO c1@5, host c2, audio c3 | **ARCHIVE — spikes 11,9 %**, pas de gain |
| `fps30-1740` | `db460af9ca6fb1df5a4373c60f08fb0f` | 63578112 | Limiteur `fps_limit=30` (`GOWA_FPS_UNLOCK=30`) | **ARCHIVE — inerte** : attente ajoutée, aucun gain |
| `lwmux-wake1-1800` | `161c799cede74a3d375f91fa5f906c50` | 63580672 | `release()` réveille l'élu (`notify_one`), kill-switch `PS3BASE_LWMUX_WAKEONE=0` | **ARCHIVE — aucun gain** |
| `ppuprof-1900` | `2901ab5a9449ce9645d95d05bf9c9838` | 62198784 | Sampler PPU sur `main_thread` (mauvais thread) | **ARCHIVE — mauvaise cible** |
| `ppuprof-1901` | `54dea87323fca32c247e5fdf4e2e4ab7` | 62198784 | Sampler sur `MainThread`, top30 + pairs, `cpu_main` 10 s | **ARCHIVE — mauvaise cible** (remplacé par 1902) |
| `stallprobe2b-170` | `e4d2bb86772fb5dc6418cffc81547927` | 63586304 | Sonde stall + CPU réel par thread (`cpu=[Nom:ms]`) | **ARCHIVE — consommé** (run seq 218, 14:35) |

## INTERDITES — ne jamais lancer

**`gta_drive` (scénario) : INTERDITE** — hors périmètre, un run = `gta_walk` uniquement.

| famille / build-id | motif | statut |
|---|---|---|
| `smallcull-0502`, `smallcull16-0745` | Famille `smallcull*` : divergent attendu, aucun accord | **INTERDITE** |
| famille **mirror** : `mirror-lite-hist-0452`, `mirror-vb2-0902`, `mirrorfrustum-0835`, `mirrorpipepre-0822`, `mirrorwin-0816`, `mirrormap-0714`, `mirrorvb2-*`, `stageu-lite-0617` | Aucun gain à l'œil (juge final) | **INTERDITE** |
| famille **pipe** : `pipecache-disk-2350`, `pipecache-nofs-0039`, `pipecache-prod-0658`, `pipepre-0820`, `pipewarm-1320`, `pipememo-2128`, `asyncpipe-*` | Aucun gain à l'œil | **INTERDITE** |
| `spikestack1`…`spikestack5`, `stack-pdb-0721` | Piles de micro-leviers mirror/pipe | **INTERDITE** |
| `runframes-1310` | NON-ARMABLE relue (aucune sentinelle) | **INTERDITE** |
| `drawbatch-0329` | Crash en session, `merged` non prouvé | **INTERDITE** |
| `ringmap-0455` | Code corrompu (re-map impossible ; `ringmap-fix-0638` seul prérequis) | **INTERDITE** |
| `frustumcull-sentinel-0555` | Ne lit pas le viewport, un draw visible peut disparaître | **INTERDITE** |

## PROCHAINE ACTION

1. Lire `opt3-2100` (le plus récent, md5 `e55c…`) puis `ppuprof-1902` (md5 `35d1…`) dans le journal du run en file.
2. Si le profil est valide (`ppuprof: samples= >10000`, `top=` non vide, `cpu_main` non nul), nommer le top 30 avec `python3 scripts/xbox-fn-map.py` (les lignes `ppuprof:` sont acceptées en entrée).
3. Ne rien soumettre tant que la file n'est pas vide ; un seul run à la fois.

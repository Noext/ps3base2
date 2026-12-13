# XBOX-TEST-QUEUE — file des variantes armables (aucun run)

> **RÈGLE DURE — un build-id = un run. `gta_walk` seulement. Aucune boucle automatique. Ne jamais soumettre deux DLL du même nom. Un build-id déjà consommé ne se relance pas. `gta_drive` est INTERDIT.**

Relevé en flux SMB (`smbclient get … /dev/stdout`, aucune copie locale, aucun serveur HTTP, aucun run) le 13/12/2026 16:40–16:55 CET. md5 recalculés sur les octets lus, tailles recoupées au `ls` SMB. `xbox-nas-verify.py` sur les 3 PRÊTES : **ARMABLE**, exit 0 (`SF+ GOWA+ ARM+ cpt`). Les builds annoncées `usleepprobe2-1610`, `stallprobe3-1630`, `storefast-1810` ne sont **pas encore sur le partage** à cette heure : sans md5 relu, elles ne peuvent pas être PRÊTES (voir À VENIR).

## PRÊTES — ≥2 exigées, md5 relus

| build-id | md5 relu (flux) | taille (o) | ce que ça teste | statut |
|---|---|---|---|---|
| `frustumcull-guards-0723` | `74341685dc4152106e337a3716bcb62d` | 63597056 | Cull exact ON par sentinelle `frustumcull_on` (gardes viewport/flot/MV/topo, `why[11]`/`vpwhy[3]`) — **seul levier « nombre de draws »** | **PRÊTE** — 1 run, décide du jalon |
| `residprobes-0641` | `d009d1c62c1ddd1d8dc681d3d2af6534` | 63592448 | Sondes résidus gatées OFF par défaut (`PS3BASE_RESID_PROBES=1` restaure l'historique), compteurs `residprobes:` | **PRÊTE** — 1 run de mesure (pas un levier) |
| `slowdraw2-0649` | `f4913be67bedb762d2f34d532757743d` | 63601152 | Top des draws lents par image (`slowdraw:` draw_us, rank, topo, vcount, upload) | **PRÊTE** — 1 run de mesure (pas un levier) |

## EN COURS DE RUN — ne pas relancer

| build-id | md5 relu (flux) | taille (o) | ce que ça teste | statut |
|---|---|---|---|---|
| `lwmux-wake1-1800` | `161c799cede74a3d375f91fa5f906c50` | 63580672 | Un seul attendeur réveillé (`notify_one`) au lieu de tous ; kill-switch `PS3BASE_LWMUX_WAKEONE=0`, compteurs `lwmux:` | **EN COURS DE RUN** — run unique déjà engagé, **ne pas resoumettre** ; vérif stricte : sentinelles `sessionframes` absentes (levier, pas sonde) |

## À VENIR — lancement interdit avant dépôt + ARMABLE relue

| build-id | md5 relu | taille (o) | ce que ça teste | statut |
|---|---|---|---|---|
| `lwmuxprof-1830` | — (absente) | — | Profil + wake-one réunis | **À VENIR** |
| `usleepprobe2-1610` | — (absente du NAS à 16:55) | — | Durée réellement honorée des `sys_timer_usleep` | **NON DÉPOSÉE** — pas PRÊTE sans md5 relu |
| `stallprobe3-1630` | — (absente du NAS à 16:55) | — | Sonde stall v3, tranche A (PPU lent) vs B (privé de CPU) | **NON DÉPOSÉE** — pas PRÊTE sans md5 relu |
| `storefast-1810` | — (absente) | — | `rsv` sans verrou de groupe si page sans waiter (`GOWA_RSV_FAST=0` coupe) | **NON DÉPOSÉE (si présente)** — pas PRÊTE sans md5 relu |

Dès qu'un de ces dépôts apparaît : `python3 scripts/xbox-nas-verify.py <id>` ; deux ARMABLE suffisent à rouvrir la file. Ne jamais promouvoir sur la foi du JSON seul.

## ARCHIVE (obsolète) — ne pas rejouer

| build-id | md5 relu | taille (o) | ce que ça teste | statut |
|---|---|---|---|---|
| `fps30-1740` | `db460af9ca6fb1df5a4373c60f08fb0f` | 63578112 | Limiteur `fps_limit=30` (`GOWA_FPS_UNLOCK=30`) | **ARCHIVE — ne pas rejouer** : mode 30 = attente ajoutée, aucun gain |
| `stallprobe2b-170` | `e4d2bb86772fb5dc6418cffc81547927` | 63586304 | Sonde stall + CPU réel par thread (`cpu=[Nom:ms]`) | **ARCHIVE — consommé** (run seq 218, 14:35) |
| `stallprobe2-1530` | `9dda5a84d0f34f477921308a7303d8f8` | 63581696 | Sonde stall v2 (`gap_ms`, `rsx_silence_ms`, `unblocked_by`) | **ARCHIVE — consommé** (seq 214) + NON-ARMABLE relue |
| `frames-hist-vb2-0838` | `bcd3b1aec8c8050fd6978519c431e589` | 63596032 | Histogramme portable + `GVBS1` exact | **ARCHIVE — consommé** (seq 189/196) |
| `methodprof-1325` | `f93e81a2acf7fc106572f781d24b5c1c` | 63600640 | Coût par méthode FIFO, top 20 toutes les 5 s | **ARCHIVE — consommé** (seq 210) |

## INTERDITES — ne jamais lancer

**`gta_drive` (scénario) : INTERDITE** — hors périmètre, un run = `gta_walk` uniquement.

| famille / build-id | motif | statut |
|---|---|---|
| `smallcull-0502`, `smallcull16-0745` | Famille `smallcull*` : divergent attendu, aucun accord | **INTERDITE** |
| `mirror-lite-hist-0452`, `mirror-vb2-0902`, `mirrorfrustum-0835`, `mirrorpipepre-0822`, `mirrorwin-0816`, `mirrormap-0714`, `stageu-lite-0617` | Famille mirror : aucun gain à l'œil (juge final) | **INTERDITE** |
| `pipecache-disk-2350`, `pipecache-nofs-0039`, `pipecache-prod-0658`, `pipepre-0820`, `pipewarm-1320`, `pipememo-2128` | Famille pipe : aucun gain à l'œil | **INTERDITE** |
| `spikestack1`…`spikestack5`, `stack-pdb-0721` | Piles de micro-leviers mirror/pipe | **INTERDITE** |
| `runframes-1310` | NON-ARMABLE relue (aucune sentinelle) | **INTERDITE** |
| `drawbatch-0329` | Crash en session, `merged` non prouvé | **INTERDITE** |
| `ringmap-0455` | Code corrompu (re-map impossible ; `ringmap-fix-0638` seul prérequis) | **INTERDITE** |
| `frustumcull-sentinel-0555` | Ne lit pas le viewport, un draw visible peut disparaître | **INTERDITE** |

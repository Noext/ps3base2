# XBOX-TEST-QUEUE — file des variantes armables (aucun run)

> **RÈGLE DURE : un build-id = un run. `gta_walk` uniquement. Jamais de doublon (un build-id déjà consommé ne se relance pas). Aucune boucle automatique. `gta_drive` est INTERDIT.**

Relevé en flux SMB (`smbclient get … /dev/stdout`, aucune copie locale, aucun serveur HTTP, aucun run) le 13/12/2026 ~14:59 CET. `xbox-nas-verify.py` sur les 6 candidates demandées : 5 ARMABLE, 1 refusée (`runframes-1310`). La file ordonnée ne contient que des DLL **ARMABLE** ; le contrôle complet du document sort **exit 0**. `stallprobe2-1530` a été déposée pendant le relevé (14:59:47) mais reste hors file : ARMABLE refusée. Verdict d'un levier : Δgap apparié ±10 % IC95<0 **et** Δ≥3 vb<0 **et** Δ≥4 vb non dégradé (IC95) ; pixel `diff=0` exigé sur tout levier visuel. Inventaire des 126 DLL : `NAS-INVENTORY.md`.

## File ordonnée — un run par build-id

| build-id | md5 relu (flux) | taille (o) | ce que ça teste | statut |
|---|---|---|---|---|
| `frustumcull-guards-0723` | `74341685dc4152106e337a3716bcb62d` | 63597056 | Cull exact ON par sentinelle `frustumcull_on` (gardes viewport/flot/MV/topo, `why[11]`/`vpwhy[3]`) — **seul levier « nombre de draws »** | **PRÊTE** — 1 run, décide du jalon |
| `frames-hist-vb2-0838` | `bcd3b1aec8c8050fd6978519c431e589` | 63596032 | Histogramme portable + `GVBS1` exact (delta `g_vb_seq`, sans `round()`) — **bras A de mesure exact-vb** | **PRÊTE** — 1 run, mesure seule (pas un levier) |
| `methodprof-1325` | `f93e81a2acf7fc106572f781d24b5c1c` | 63600640 | Coût par méthode FIFO, top 20 toutes les 5 s, actif par défaut (`PS3BASE_METHODPROF=0` coupe) | **PRÊTE** — 1 run de profilage, jamais un verdict perf |

## À venir — lancement interdit avant armement ARMABLE

| build-id | md5 relu | taille (o) | ce que ça teste | statut |
|---|---|---|---|---|
| `stallprobe2-1530` | `9dda5a84d0f34f477921308a7303d8f8` | 63581696 | Sonde stall : `gap_ms`, `rsx_silence_ms`, threads PPU, `unblocked_by` (7 champs `STALLPROBE-ACCEPT`) | **À VENIR** — déposée 14:59:47 mais **NON-ARMABLE relue** (sentinelles `sessionframes`/`armed`/`GOWA_FRAMES_HIST` absentes) ; recompiler avec armement avant tout run |

## Interdites — ne jamais lancer

**`gta_drive` (scénario) : INTERDITE** — hors périmètre, un run = `gta_walk` uniquement.

| build-id | md5 relu | taille (o) | motif | statut |
|---|---|---|---|---|
| `smallcull-0502` | `74bc60a6d4e26822c0b495fe09cd1691` | 63594496 | Famille `smallcull*` : divergent attendu, aucun accord | **INTERDITE** |
| `smallcull16-0745` | `8c24f8ad3769e60a031ab01fddb2d865` | 63595008 | Famille `smallcull*` : divergent attendu, aucun accord | **INTERDITE** |
| `mirror-lite-hist-0452` | `e9844786ee6b70f277859a64b62103d0` | 63610368 | ARMABLE mais famille mirror : **aucun gain à l'œil** | **INTERDITE** |
| `mirror-vb2-0902` | `c65006824d3d798625c5666285bfbba4` | 63613440 | Famille mirror : aucun gain à l'œil | **INTERDITE** |
| `mirrorfrustum-0835` | `ba671bc6b71bd10ddec10ad1a5bd3f2c` | 63621120 | Famille mirror : aucun gain à l'œil | **INTERDITE** |
| `mirrorpipepre-0822` | `ad032ad00d9ed74716d2d99605ae881e` | 63610880 | Famille mirror/pipe : aucun gain à l'œil | **INTERDITE** |
| `mirrorwin-0816` | `d5edb8732c834d89cd95e23a1dc72a93` | 63612928 | Famille mirror : aucun gain à l'œil | **INTERDITE** |
| `pipecache-disk-2350` | `57a253e243ef03893e4bb89ae113efee` | 63619072 | Famille pipe : aucun gain à l'œil | **INTERDITE** |
| `pipecache-nofs-0039` | `baecc3a10a59397af2037cfe236fa51f` | 63619584 | Famille pipe : aucun gain à l'œil | **INTERDITE** |
| `pipecache-prod-0658` | `8ebeba26278f4356a641a6956686ceda` | 63623168 | Famille pipe : aucun gain à l'œil | **INTERDITE** |
| `pipepre-0820` | `20c718081f67d9d4fb2571c6db98f6c5` | 63592960 | Famille pipe : aucun gain à l'œil | **INTERDITE** |
| `pipewarm-1320` | `3f67e5ec3429885de9301b95fbc2d267` | 63628399 | ARMABLE mais famille pipe : **aucun gain à l'œil** | **INTERDITE** |
| `pipememo-2128` | `ed57b31b54e0617f416d258ea97b872f` | 63579648 | Famille pipe : aucun gain à l'œil | **INTERDITE** |
| `stageu-lite-0617` | `0ca4aab49a515acb8aa750b37dcfe8fb` | 63591936 | Sous-lot `_STAGEU` de mirror-lite : même famille | **INTERDITE** |
| `spikestack1-0120` | `fc79fd090a7eeec0b8069e802d70ce52` | 63630336 | Pile de micro-leviers mirror/pipe | **INTERDITE** |
| `spikestack2-0157` | `79a6d0ef9001af0d72d4828cca865ba4` | 63623680 | Pile de micro-leviers mirror/pipe | **INTERDITE** |
| `spikestack3-0554` | `9ccd1043548d0f8531ce74cc7c1a6e49` | 63637504 | Pile de micro-leviers mirror/pipe | **INTERDITE** |
| `spikestack4-0714` | `4d77c528be5009f549afc9408c9b894b` | 63641088 | Pile de micro-leviers mirror/pipe | **INTERDITE** |
| `spikestack5-0750` | `c55e3e94dce0c0160d4dd33c438b8d17` | 63642112 | Pile de micro-leviers mirror/pipe | **INTERDITE** |
| `stack-pdb-0721` | `76d20386d79659fe6357faaf2c68c666` | 63650304 | Pile de micro-leviers mirror/pipe | **INTERDITE** |
| `mirrormap-0714` | `04bca3f5a68be87d83f3bd3378d3bb77` | 63639040 | Pile mirror-lite + pipecache-disk | **INTERDITE** |
| `runframes-1310` | `3336baa84ab7c3888d38b92611f82cd7` | 63579136 | **NON-ARMABLE relu** : aucune sentinelle (`sessionframes`, `armed`, `GOWA_FRAMES_HIST` absents) | **INTERDITE** |
| `drawbatch-0329` | `352d46967cc4a4e7f22adf782fd23430` | 63601152 | Crash en session, `merged` non prouvé | **INTERDITE** |
| `ringmap-0455` | `e99314bc1d2c78eddbc717971d1d309b` | 63594496 | Code corrompu (re-map impossible) | **INTERDITE** |
| `frustumcull-sentinel-0555` | `2833144e6ba611cd5991b4d891470203` | 63596032 | Ne lit pas le viewport : un draw visible peut disparaître ; remplacée par `frustumcull-guards-0723` | **INTERDITE** |

## Hors file — non revérifiées ce passage

`ringmap-fix-0638`, `drawbatch-fix-0525`, `drawgroups-fix-0514`, `frustumcull-0515`, `presentmode-hist-0157`, `winlite-0651`, `residprobes-0641` : présentes au NAS mais **pas de statut PRÊTE sans md5 relu** dans ce passage. `ringmap-fix-0638` seul reste le prérequis de `mirrormap` (elle-même interdite).

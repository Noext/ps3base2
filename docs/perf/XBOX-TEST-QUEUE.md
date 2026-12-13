# XBOX-TEST-QUEUE — état à 19 h 45 (aucun run)

> **un build-id = un run ; `gta_walk` seulement ; aucune boucle automatique ; monde atteint + device_lost=0 avant toute lecture.**

Relevé en flux SMB le 13/12/2026 19:45–19:51 CET sur `//192.168.100.100/xbox-dev/_candidates/gta` (`xbox-nas-verify.py`, `smbclient get … /dev/stdout`) : aucune copie locale, aucun serveur HTTP, aucun run, aucune console. **8/8 présentes**, md5 recalculés sur les octets lus et **conformes au JSON compagnon** pour les 8, tailles recoupées au `ls` SMB. Vérif stricte : 8/8 `NON-ARMABLE` faute de sentinelle `sessionframes` — ce sont des leviers ou des mesures, pas des sondes ; l'intégrité ne repose donc que sur le md5 et la taille.

## EN FILE

| build-id | md5 relu | taille (o) | déposé | ce que ça teste / statut |
|---|---|---|---|---|
| `opt3b-2200` | `61564186d1f182e6a361cdc1fe158785` | 66 201 600 | 18:38 | Idem `opt3-2100` (-O3), build neuf pour la 2ᵉ session — **EN FILE, position 2, priorité 2** ; peut confirmer la médiane, **ne peut pas valider** : pics ≥60 ms inchangés |
| `storefast2-2045` | `9b932bae69d10feb3391f68b1db5f27c` | 63 580 160 | 18:42 | `rsv::store_range` rapide, `mark_line` par CAS (`GOWA_RSV_FAST=0` restaure) ; le gel de `storefast-1810` n'est plus constructible — **EN FILE** (position non fournie) |
| `ppureg2-2400` | `13fa13365c3258ce5be34e77f40a87f6` | 71 956 480 | 19:26 | GPR en variables locales (81,5 % des accès) + correctifs d'audit (appel terminal rend sa valeur, trap sous accolades, reload) — **EN FILE** (position non fournie) |

## PRÊTE NON SOUMISE

| build-id | md5 relu | taille (o) | déposé | ce que ça teste / statut |
|---|---|---|---|---|
| `stackos-2500` | `f0b1d198253bdb6d1ce92620397f1e93` | 66 203 648 | 19:40 | **PILE** -O3 + chemin mémoire rapide CAS — **ne lancer qu'après confirmation de ses composants** (`opt3b-2200`, `storefast2-2045`) |
| `censuson2-2330` | `001a0fcdb80b2f97554020a97c829bbb` | 63 602 799 | 19:22 | Mesure : census CPU par thread hôte (10 s, seuil 0,5 %), sans session/frames — **PRÊTE, non soumise** |
| `ppuprof-1903` | `ca89c8afe03a9f3f666cb1c22ac10679` | 62 223 471 | 18:41 | Mesure : `emit` passe par `LOG_INFO`, top30/pairs visibles — **PRÊTE, non soumise** |
| `fncount-2130` | `1aff5ffa18dd128aaa6c6dfcc62a86fe` | 64 999 424 | 18:29 | Mesure plan B : compteurs par fonction, paires appelant→appelé — **PRÊTE, non soumise** |

## MESURÉE

| build-id | md5 relu | taille (o) | résultat |
|---|---|---|---|
| `opt3-2100` | `e55c432469319e4d91207449fc3eb92f` | 66 201 600 | -O3 runtime + PPU : **mesurée (médiane), pics inchangés, non validée** — p50 42,6 → 39,1 ms (≈3,5 ms, 8 %), ≥50 ms 48 → 21/min, **≥60 ms 11 → 11/min**, images identiques ; ne se relance pas tel quel (build-id consommé) |

## INTERDITES — ne jamais lancer

**`gta_drive` : INTERDITE** (hors périmètre). Aucun run, aucun md5 relu ce soir.

| build-id | motif | statut |
|---|---|---|
| `storefast-1810` | Gel (`flips=1`) | **INTERDITE** |
| `schedfix-1930` | Dégradé (pics 11,9 %), aucun gain | **INTERDITE** |
| `fps30-1740` | Inerte (attente ajoutée) | **INTERDITE** |
| `lwmux-wake1-1800` | Neutre, aucun gain | **INTERDITE** |
| `ppuprof-1900`, `ppuprof-1901` | Mauvaise cible (mauvais thread) | **INTERDITE** |
| `ppuprof-1902` | Cible corrigée mais déjà consommée ; remplacée par `ppuprof-1903` | **INTERDITE** |
| `ppureg-2300` | Annulé : défauts d'audit, remplacé par `ppureg2-2400` | **INTERDITE** |

Familles closes (verdict à l'œil, aucun gain) : **mirror** (`mirror-lite-hist-0452`, `mirror-vb2-0902`, `mirrorfrustum-0835`, `mirrorpipepre-0822`, `mirrorwin-0816`, `mirrormap-0714`, `mirrorvb2-*`, `stageu-lite-0617`) ; **pipe** (`pipecache-disk-2350`, `pipecache-nofs-0039`, `pipecache-prod-0658`, `pipepre-0820`, `pipewarm-1320`, `pipememo-2128`, `asyncpipe-*`) ; `smallcull-0502`, `smallcull16-0745` ; `spikestack1`…`spikestack5`, `stack-pdb-0721` ; plus `runframes-1310` (aucune sentinelle), `drawbatch-0329` (crash, `merged` non prouvé), `ringmap-0455` (code corrompu), `frustumcull-sentinel-0555` (ne lit pas le viewport) — **INTERDITES**.

## BLOQUÉ

La file forge est **saturée par LEGO** : **4 runs de priorité 2 devant**, à **~1 h/itération**. Aucune soumission possible depuis 19 h 45 ; `opt3b-2200` attend en position 2. On ne double pas la file et on ne resoumet aucun build-id consommé.

## PROCHAINE ACTION

Attendre la libération d'un créneau, puis lire le run d'`opt3b-2200` (médiane seule ; aucun verdict de validation possible tant que les pics ≥60 ms ne baissent pas) — rien d'autre en parallèle.

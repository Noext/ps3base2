# XBOX-TEST-QUEUE — état à 20 h 52 (aucun run)

> **un build-id = un run ; `gta_walk` seulement ; aucune boucle automatique ; monde atteint + device_lost=0 avant toute lecture.**

Relevé en flux SMB le 13/12/2026 19:45–19:51 CET sur `//192.168.100.100/xbox-dev/_candidates/gta` (`xbox-nas-verify.py`, `smbclient get … /dev/stdout`) : aucune copie locale, aucun serveur HTTP, aucun run, aucune console. **8/8 présentes**, md5 recalculés sur les octets lus et **conformes au JSON compagnon** pour les 8, tailles recoupées au `ls` SMB. Vérif stricte : 8/8 `NON-ARMABLE` faute de sentinelle `sessionframes` — ce sont des leviers ou des mesures, pas des sondes ; l'intégrité ne repose donc que sur le md5 et la taille.

## EN FILE

**Vide — aucun run en cours.** `ppureg2-2400` est passé en MESURÉE (`PPUREG2-RESULT`).

## EN PRÉPARATION

| build-id | md5 relu | taille (o) | déposé | ce que ça teste / statut |
|---|---|---|---|---|
| `frameprobe-2900` | — | — | — | Sonde de frame : où part le temps des images ≥50 ms (51 frames : 30 ms hors draw/present/fence en médiane, 82 ms au pire) — **EN PRÉPARATION**, build non déposé |

## PRÊTE NON SOUMISE

| build-id | md5 relu | taille (o) | déposé | ce que ça teste / statut |
|---|---|---|---|---|
| `stackop-2600` | — | — | — | **PILE** -O3 + travail par instruction (GPR en locaux), **hors mémoire** — **PRÊTE, non soumise** : mesure l'additivité `-O3` × GPR (non supposée), seul cumul image identique encore vivant |
| `censuson2-2330` | `001a0fcdb80b2f97554020a97c829bbb` | 63 602 799 | 19:22 | Mesure : census CPU par thread hôte (10 s, seuil 0,5 %), sans session/frames — **PRÊTE, non soumise** |
| `ppuprof-1903` | `ca89c8afe03a9f3f666cb1c22ac10679` | 62 223 471 | 18:41 | Mesure : `emit` passe par `LOG_INFO`, top30/pairs visibles — **PRÊTE, non soumise** |
| `fncount-2130` | `1aff5ffa18dd128aaa6c6dfcc62a86fe` | 64 999 424 | 18:29 | Mesure plan B : compteurs par fonction, paires appelant→appelé — **PRÊTE, non soumise** |

## MESURÉE

| build-id | md5 relu | taille (o) | résultat |
|---|---|---|---|
| `storefast2-2045` | `9b932bae69d10feb3391f68b1db5f27c` | 63 580 160 | **REJETÉ — régression médiane et pics** : run #266, monde atteint, pas de gel ; n=3 561, 19,8 fps, p50 **49,9 ms**, p95 58,5, p99 70,2, ≤33,4 ms 0 %, ≥50 ms **587/min**, ≥60 ms **41/min**, max 129 ms — réf. base p50 42,6 / 48 / 11, `opt3b` 39,1 / 21 / 11 (`STOREFAST2-RESULT`) |
| `opt3-2100` | `e55c432469319e4d91207449fc3eb92f` | 66 201 600 | -O3 runtime + PPU : **mesurée (médiane), pics inchangés, non validée** — p50 42,6 → 39,1 ms (≈3,5 ms, 8 %), ≥50 ms 48 → 21/min, **≥60 ms 11 → 11/min**, images identiques ; ne se relance pas tel quel (build-id consommé) |
| `opt3b-2200` | `61564186d1f182e6a361cdc1fe158785` | 66 201 600 | Idem `opt3-2100` (-O3), seconde session : **p50 39,1 ms ; ≥50 ms 21/min ; ≥60 ms 11/min** — confirme la médiane, **ne valide pas** les pics |
| `ppureg2-2400` | `13fa13365c3258ce5be34e77f40a87f6` | 71 956 480 | **MESURÉE — médiane seule, pics inchangés, non validée** : run `run-1797186373614386284-374516` (#266), `gta_walk` 480 s, monde rendu, `device_lost=0`, **0 `[ppu] trap`** ; n=4 597, **25,5 fps**, p50 **38,7 ms** (base 42,6, gain ≈3,9 ms), p95 45,0, p99 54,6, ≤33,4 ms 3,7 %, ≥50 ms 22,7/min (base 48), **≥60 ms 9,3/min (base 11, bruit)**, max 107,5 ; atteint `opt3b` sans `-O3` ⇒ additivité non acquise (`PPUREG2-RESULT`) |

## INTERDITES — ne jamais lancer

**`gta_drive` : INTERDITE** (hors périmètre). Aucun run, aucun md5 relu ce soir.

| build-id | motif | statut |
|---|---|---|
| `storefast-1810` | Gel (`flips=1`) | **INTERDITE** |
| `storefast2-2045` | **Régression** : p50 49,9 ms (base 42,6 / 39,1), pics ≥50/≥60 ms 587/41 par min (48/21 et 11/11) | **INTERDITE** |
| `stackos-2500` | **Condamnée par construction** : O3 + chemin mémoire rapide clos (régressif) | **INTERDITE — ne jamais soumettre** |
| `stack3-2700` | **Condamnée par construction** : O3 + GPR + chemin mémoire clos | **INTERDITE — ne jamais soumettre** |
| `schedfix-1930` | Dégradé (pics 11,9 %), aucun gain | **INTERDITE** |
| `fps30-1740` | Inerte (attente ajoutée) | **INTERDITE** |
| `lwmux-wake1-1800` | Neutre, aucun gain | **INTERDITE** |
| `ppuprof-1900`, `ppuprof-1901` | Mauvaise cible (mauvais thread) | **INTERDITE** |
| `ppuprof-1902` | Cible corrigée mais déjà consommée ; remplacée par `ppuprof-1903` | **INTERDITE** |
| `ppureg-2300` | Annulé : défauts d'audit, remplacé par `ppureg2-2400` | **INTERDITE** |

Familles closes (verdict à l'œil, aucun gain) : **mirror** (`mirror-lite-hist-0452`, `mirror-vb2-0902`, `mirrorfrustum-0835`, `mirrorpipepre-0822`, `mirrorwin-0816`, `mirrormap-0714`, `mirrorvb2-*`, `stageu-lite-0617`) ; **pipe** (`pipecache-disk-2350`, `pipecache-nofs-0039`, `pipecache-prod-0658`, `pipepre-0820`, `pipewarm-1320`, `pipememo-2128`, `asyncpipe-*`) ; `smallcull-0502`, `smallcull16-0745` ; `spikestack1`…`spikestack5`, `stack-pdb-0721` ; plus `runframes-1310` (aucune sentinelle), `drawbatch-0329` (crash, `merged` non prouvé), `ringmap-0455` (code corrompu), `frustumcull-sentinel-0555` (ne lit pas le viewport) — **INTERDITES**.

## BLOQUÉ

La file forge est **saturée par LEGO** : **4 runs de priorité 2 devant**, à **~1 h/itération**. Aucune soumission possible depuis 19 h 45 ; **aucun run en cours** — `stackop-2600` est prête non soumise, `frameprobe-2900` en préparation. On ne double pas la file et on ne resoumet aucun build-id consommé.

## PROCHAINE ACTION

Soumettre **`stackop-2600`** dès que la file se libère : c'est la pile `-O3` + GPR, et son seul intérêt est de dire si les deux leviers s'ajoutent (`ppureg2` sans `-O3` atteint déjà `opt3b`). Puis `frameprobe-2900` pour les pics : sur #266, les 51 frames ≥50 ms portent **30 ms hors draw/present/fence en médiane (82 ms au pire)** quand la frame médiane du run n'en porte que ≈13 ms — burst du thread principal, pas écart de rendu. `stackos-2500` et `stack3-2700` ne seront **jamais** soumises (chemin mémoire clos).

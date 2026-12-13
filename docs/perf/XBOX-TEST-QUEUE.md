# XBOX-TEST-QUEUE — état à 21 h 25 (13/12, aucun run)

> **Objectif en cours : OBJECTIF-PICS (`VERDICT-JOURNAL`)** — sur un `gta_walk` de 3 minutes mesurées : **zéro image ≥60 ms**, **< 5 images ≥50 ms/min**, médiane **≤39 ms avec `-O3`** non dégradée, **bande rouge de l'OSD vide**. Validation = variante **et** base (intervalles `wgpu: submit(frame): enter`, 180 dernières s) **et** capture de fin de run.

**Règles** : forge seul touche la console ; **un build-id = un run** ; **au plus 3 runs en file** ; builds par l'atelier `ps3-build-gta` / `ps3-build-lego` (le code lifté y est figé : `ppureg` n'y passe pas) ; rien sur `winvm` ni `harbor` ; fidélité PS3 (aucune modification du rendu ni du comportement du jeu, rien de spécifique à un jeu dans le runtime, RPCS3 en documentation seulement) ; sous-agents sans Mistral ; rien de lourd sur noext. `gta_walk` seulement ; monde atteint + `device_lost=0` avant toute lecture.

## EN FILE (2/3 — **au plus 3 runs en file**, jamais plus)

| build-id | run-id | priorité | statut |
|---|---|---|---|
| `audiooff` (`gta-ea91273a5e32-e3b0c4`, md5 `995096be…`) | — | 1 | **EN FILE** — audio-off **seul** : diagnostic/plafond, jamais livré |
| base vanilla (`gta-76ae94483762-e3b0c4`, md5 `340b677f…`) | — | 1 | **EN FILE** — **base contemporaine** : sans elle aucun des points #270/#271 n'est lisible |

`hostprio-3000` (#270) a été **retiré de la file** : non interprétable (voir CLOSES).

## EN PRÉPARATION

| build-id | ce que ça teste / statut |
|---|---|
| `audiofast` | **levier fidèle** : pas d'`AUTOCONVERTPCM` quand le mix est déjà 48 kHz f32 stéréo, 1024 frames après préremplissage ; mêmes échantillons, grille 5,333 ms intacte, gain attendu 3–5 ms — **EN PRÉPARATION** (`AUDIO-COST`) |
| `plafond` | **diagnostic** : audio-off + `-O3` + priorité hôte ; sert **uniquement** de plafond, ne se livre jamais — **EN PRÉPARATION** (`PLAFOND`) |
| `fphost` | **sonde** : où partent les 30–82 ms hors draw/present/fence/sommeil, côté thread hôte — **EN PRÉPARATION** |
| `hostenc` | **EN PRÉPARATION** |


## EN BUILD (3)

| build-id | ce que ça teste / statut |
|---|---|
| `logbuf-3100` | **Journal bufferisé** : le journal tourne à ~216 lignes/s ; il est un coût candidat des trous sans ligne — **EN BUILD** (atelier) |
| `encperf-3050` | **1 submit/flush par image** : cadre l'encodeur entre deux bornes mesurables — **EN BUILD**, axe médiane ⇒ second plan |
| `frameprobe2-3200` | **Sonde de frame non perturbante** : remplace `frameprobe-2900`, qui a fait **90/min ≥60 ms contre 11 sans** ; la sonde doit d'abord **ne plus créer de pics** avant de mesurer où partent les 30–82 ms hors draw/present/fence/sommeil — **EN BUILD** |

## PRÊTES NON SOUMISES

| build-id | md5 relu | taille (o) | déposé | ce que ça teste / statut |
|---|---|---|---|---|
| `stackop-2600` | — | — | — | **PILE** `-O3` + GPR en variables locales (hors mémoire) ; tranche l'additivité `-O3` × GPR — **PRÊTE, non soumise**, **second plan (médiane)** |
| `censuson2-2330` | `001a0fcdb80b2f97554020a97c829bbb` | 63 602 799 | 19:22 | Mesure : census CPU par thread hôte (10 s, seuil 0,5 %), sans session/frames — **PRÊTE, non soumise** |
| `ppuprof-1903` | `ca89c8afe03a9f3f666cb1c22ac10679` | 62 223 471 | 18:41 | Mesure : `emit` par `LOG_INFO`, armement `MainThread` seul, top30/pairs — **PRÊTE, non soumise**, **GO vérifié** |

`fncount-2130` (`1aff5ffa18dd128aaa6c6dfcc62a86fe`, 64 999 424, 18:29) reste prête hors leviers, non prioritaire.

## MESURÉES — second plan (références A/B, pas des cibles)

| build-id | md5 relu | taille (o) | résultat |
|---|---|---|---|
| `ppureg2-2400` | `13fa13365c3258ce5be34e77f40a87f6` | 71 956 480 | run `run-1797186373614386284-374516` : 25,5 img/s, p50 **38,7 ms**, ≥50 ms 22,7/min, **≥60 ms 9,3/min (bruit)**, max 107,5 ; 0 trap, monde rendu (`PPUREG2-RESULT`) |
| `opt3b-2200` | `61564186d1f182e6a361cdc1fe158785` | 66 201 600 | `-O3` runtime + PPU : p50 **39,1 ms**, ≥50 ms 21/min, **≥60 ms 11/min**, images identiques — c'est la référence « ≤39 ms » de l'objectif |

## CLOSES

| build-id | motif |
|---|---|
| `hostprio` (`-3000`, #270) | **Non interprétable** : audio-off + priorité dans le même build ; 37,5 ms ne peut pas être attribué à la priorité (priorité seule 47,1 ; priorité + `-O3` 40,5 ; base vanilla en cours) |
| `storefast` (`-1810`) | Gel (`flips=1`), monde jamais atteint |
| `storefast2` (`-2045`) | Régression : p50 49,9 ms, ≥50/≥60 ms 587/41 par min (base 48/21 et 11/11) |
| `stackos` (`-2500`) | Condamnée par construction : `-O3` + chemin mémoire clos |
| `stack3` (`-2700`) | Condamnée par construction : `-O3` + GPR + chemin mémoire clos |
| `schedfix` (`-1930`) | Dégradé (11,9 % d'images ≥50 ms), aucun gain |
| `fps30` (`-1740`) | Inerte (porte `PS3BASE_GAME_HOOKS` fermée), attente ajoutée |
| `lwmux-wake1` (`-1800`) | Neutre, aucun gain (pas de tempête de réveils) |
| `ppureg-2300` | Annulé : défauts d'audit, remplacé par `ppureg2-2400` |

**INTERDITES** : `gta_drive` (hors périmètre) ; familles closes mirror/pipe (`mirror-*`, `pipecache-*`, `mirrorlite-*`, `stageu-lite-*`, `winlite-*`, `pipepre-*`, `mirrormap-*`, `spikestack*`, `stack-pdb-*`) ; `smallcull-*`, `frustumcull-sentinel-0555` ; `drawbatch-0329`, `ringmap-0455`, `runframes-1310` ; `ppuprof-1900/1901/1902`. Aucun build-id consommé ne se resoumet.

## PROCHAINE ACTION

1. `audiooff` **seul** et la **base vanilla contemporaine** : sans ce couple apparié, aucun chiffre #270/#271 n'est interprétable (`FIDELITY-NOTE`).
2. Puis `audiofast` (levier fidèle) ; `plafond` reste un diagnostic, jamais une livraison.
3. Ne pas dépasser **3 runs en file** ; un build-id = un run ; toute lecture exige la base **et** la variante, 180 dernières secondes, plus la capture OSD de fin de run.

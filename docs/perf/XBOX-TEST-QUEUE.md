# XBOX-TEST-QUEUE — état à 22 h 30 (13/12, aucun run lancé par cet auteur)

> **Objectif en cours : OBJECTIF-PICS (`VERDICT-JOURNAL`)** — sur un `gta_walk` de 3 minutes mesurées : **zéro image ≥60 ms**, **< 5 images ≥50 ms/min**, médiane **≤39 ms avec `-O3`** non dégradée, **bande rouge de l'OSD vide**. Validation = variante **et** base (intervalles `wgpu: submit(frame): enter`, 180 dernières s) **et** capture de fin de run.

**Règles** : forge seul touche la console ; **un build-id = un run** ; **au plus 3 runs en file** ; builds par l'atelier `ps3-build-gta` / `ps3-build-lego` (le code lifté y est figé : `ppureg` n'y passe pas) ; rien sur `winvm` ni `harbor` ; fidélité PS3 (aucune modification du rendu ni du comportement du jeu, rien de spécifique à un jeu dans le runtime, RPCS3 en documentation seulement) ; sous-agents sans Mistral ; rien de lourd sur noext. `gta_walk` seulement ; monde atteint + `device_lost=0` avant toute lecture.

## EN FILE (3/3 — **au plus 3 runs en file**, jamais plus)

| build-id | run-id | priorité | statut |
|---|---|---|---|
| `audiofast` | — | 1 | **EN FILE** — levier **fidèle** : pas d'`AUTOCONVERTPCM` quand le mix est déjà 48 kHz f32 stéréo, 1024 frames après préremplissage ⇒ **47 écritures/s**, son conservé, grille 5,333 ms intacte ; gain attendu 3–5 ms (`AUDIO-COST`) |
| `audioprio` | — | 2 | **EN FILE** — thread `cellAudio` en `BELOW_NORMAL` après `placement::apply` (`GOWA_AUDIO_PRIO=0` coupe), son identique, seule la classe d'ordonnancement change |
| `stackop` | — | 3 | **EN FILE** — second plan (médiane) : pile `-O3` + GPR en variables locales, tranche l'additivité `-O3` × GPR ; déjà **prête non soumise** |

## PRÊTES NON SOUMISES

| build-id | md5 relu | taille (o) | déposé | ce que ça teste / statut |
|---|---|---|---|---|
| `plafond` (`gta-ef06a5dd16b0`) | `348436d15d394081aba055c716f8306d` | 66 201 600 | 22:10 | **diagnostic** : audio-off + `-O3` + priorité hôte (`ef06a5dd` = `ea91273a` + `523aa5cf` + `37655d71`) ; sert **uniquement** de plafond, ne se livre **jamais** |
| `fphost` | — | — | — | **sonde** : où partent les 30–82 ms hors draw/present/fence/sommeil, côté thread hôte (ne doit pas créer de pics) |
| `hostenc` | — | — | — | **prête** : mesure côté encodeur (état inchangé depuis 21 h 25) |
| `nothrottle` | — | — | — | **prête** : `SetProcessInformation(ProcessPowerThrottling)`, muet + `IGNORE_TIMER_RESOLUTION` ; image identique, critère 0–2 image ≥60 ms/min |

## EN BUILD (état de 21 h 25, non revu depuis)

| build-id | ce que ça teste / statut |
|---|---|
| `logbuf-3100` | journal bufferisé (~216 lignes/s) — **EN BUILD** |
| `encperf-3050` | 1 submit/flush par image — **EN BUILD**, second plan |
| `frameprobe2-3200` | sonde de frame non perturbante (remplace `frameprobe-2900`, 90/min ≥60 ms) — **EN BUILD** |

## MESURÉES CE SOIR (méthode commune, 180 dernières s, `scripts/xbox-verdict.py`)

| run | build | p50 | ≥50/min | ≥60/min | max | OSD FPS/AVG |
|---|---|---:|---:|---:|---:|---|
| #271 | `hostprio` seul (`gta-523aa5cf79d6`) | 47,1 | 312,7 | 17,3 | 135,3 | 22/46 |
| — | `hostprio` + `-O3` (`gta-37655d71d5e4`) | 40,5 | 26,0 | 9,0 | 124,6 | 27/39 |
| — | base vanilla `76ae9448` (`gta-76ae94483762`) | 41,4 | 78,0 | 29,3 | 110,3 | 27/38 |
| — | `audiooff` seul (`gta-ea91273a5e32`) | 40,6 | 29,3 | 6,0 | 80,5 | 24/40 |
| #270 | `audiooff` + priorité (local, non interprétable) | 37,5 | 13,7 | 5,3 | 174,9 | 25/39 |

Lecture : `audiooff`/base est le seul couple **apparié, un changement** (`ea91273a` contre `76ae9448`) ; `audiooff` fait 29,3 / 6,0 contre 78,0 / 29,3 et p50 40,6 contre 41,4 ⇒ le son porte l'essentiel de la queue. `hostprio` seul **dégrade** (312,7 ≥50/min) ; `hostprio` + `-O3` = deux changements contre la base ⇒ **non interprétable**. Aucun ne passe le critère. Base dégradée ce soir (≥60/min 11 l'après-midi, 29,3) : tout doit être apparié dans le créneau (`JOURNAL-13DEC-SOIR`).

## CLOSES

| build-id | motif |
|---|---|
| `hostprio-3000` (`-3000`, #270) | **Non interprétable** : audio-off + priorité dans le même build ; 37,5 ms n'est attribuable à aucun des deux |
| `hostprio` (`523aa5cf`, #271) | **Close-négative** : priorité seule, p50 47,1, ≥50 ms 312,7/min contre 78,0 en base appariée ; aucun gain, la queue empire |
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

1. `audiofast` (levier fidèle, son conservé) contre la **base vanilla du même créneau** : seul couple apparié qui teste une vraie livraison.
2. Puis `audioprio` ; `stackop` en second plan. `plafond` reste un diagnostic, `audiooff` ne se livre **jamais**.
3. Ne pas dépasser **3 runs en file** ; un build-id = un run ; toute lecture exige la base **et** la variante, 180 dernières secondes, plus la capture OSD de fin de run.

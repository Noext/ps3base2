# XBOX-TEST-QUEUE — état à minuit (13/12 23 h 55, aucun run lancé par cet auteur)

> **Objectif : OBJECTIF-PICS (`VERDICT-JOURNAL`)** — sur un `gta_walk` de 3 minutes mesurées :
> p50 ≤ 39 ms, **< 5 images ≥ 50 ms/min**, **zéro ≥ 60 ms**, `device_lost=0`, bande rouge vide.
> Validation = variante **et** base dans le même créneau (intervalles `wgpu: submit(frame): enter`,
> 180 dernières s), plus la capture de fin de run.

**Règles** : forge seul touche la console ; **un build-id = un run** ; **au plus 3 runs en file** ;
builds par l'atelier `ps3-build-gta` (code lifté figé) ; rien sur `winvm` ni `harbor` ; fidélité PS3
(aucune modification du rendu ni du comportement du jeu) ; `gta_walk` seulement ; monde atteint +
`device_lost=0` avant toute lecture.

## LEVIERS À IMAGE IDENTIQUE — deux mesurés, deux en file/build

| levier | ce qu'il change | preuve | gain attendu | état |
|---|---|---|---:|---|
| `drawfast` | un seul `wgpuQueueSubmit` par image (au lieu de 3) | audité sûr, sha256 des images identiques | ≈7 ms | **MESURÉ 22:09** `gta-5f88d226` : 42,6 / 29,3 / 5,0 — queue coupée, p50 non |
| `ffifast` | −1 appel FFI par draw (4,14 → 3,14) | sha256 des images identiques | ≈3 ms | **MESURÉ 22:23** `gta-ff21b89e` : 44,9 / 286,0 / 25,3, pic 742,8 (pipeline) |
| `memmove` HLE | `f_00643824` → memmove hôte, 623 sites | 6,7 % du PPU = 2,7 ms/frame | 2,7 ms | **EN FILE** n°4, `gta-2dc2ca3f` (22:51) |
| `ringfast` | anneau RAGE : un `st32` BE par mot, miroir `+668` supprimé | 5,5 %, 5 stores/mot, 97 cy/store | −1,4 ms | **EN BUILD / staged** : `gta-1d820cf7`, `gta-a0af9756` (+ préfixe journal) |

`stackppu`, `stackfull`, `drawffi` : annoncés en préparation, **aucun build-id au dépôt ni place
en file** à cette heure.

## FILE RÉELLE (`/api/runs?limit=30`, 23 h 55)

| place | run | build | état |
|---:|---|---|---|
| 1 | `lego` freefix | `lego-cd349b985bb6` | queued 22:42 |
| 2 | `stackop` réplique 1 | `gta-40f2084188d6` | queued 22:42 |
| 3 | `lego` capture0c | `lego-b302cc772423` | queued 22:42 |
| 4 | `memmove` HLE | `gta-2dc2ca3fef68` | queued 22:51 |
| — | base B | `gta-f882bc03603b` | **running** depuis 22:49:54 |

Deux `gta` en file (plafond 3) ; la console est occupée par `lego`, donc l'ordre réel n'est pas
celui des places.

Ces quatre leviers ne changent ni les draws, ni les shaders, ni les textures : seule la
traduction change. Ils visent 3 à 7 ms chacun ; aucun n'est mesuré à cette heure.

## PRÉPARATION

| build-id | état | ce que c'est |
|---|---|---|
| `waitfast` (`gta-142bc3da091d`, md5 `3bbac528ec9976a5dad9bbf0a3936170`, 74 670 080 o) | staged 23:07 | **diagnostic**, gain attendu **nul** : les boucles de `f_0001b000` lisent un drapeau écrit seulement au teardown ; le coût réel est `cellSync2SemaphoreAcquire`, la part `usleep(1100)` plafonne à 1,8 ms (`WAITFAST`) |
| `stackop-2600` + 3 répliques | prêt, **mesuré seul 38,3 ms** | `-O3` + GPR en locaux ; plan ABAB base/repl1/base/repl2/base/repl3 (`STACKOP-REPL`, `BASE-REPL`) |
| `plafond` (`gta-ef06a5dd16b0`) | staged 22:10 | borne haute : audio-off + `-O3` + priorité ; **diagnostic, jamais livrable** |
| `fphost` | prêt | sonde : les 30–82 ms hors draw/present/fence/sommeil |
| `hostenc` | prêt | mesure côté encodeur (état inchangé depuis 21 h 25) |

## À ÉVALUER

`nothrottle` — prêt, ni close ni en file : `SetProcessInformation(ProcessPowerThrottling)` muet +
`IGNORE_TIMER_RESOLUTION`, image identique ; critère **0–2 image ≥ 60 ms/min**. À trancher après
les quatre leviers, pas avant.

## CLOSES

| build-id | motif |
|---|---|
| `audiofast2` (`f8838a4ea608`) | **REJETÉ** : p50 42,1, ≥50 152,7/min, ≥60 89,7/min — le `Pacer` saute des blocs |
| `audiofast` (`047ee618`) | p50 43,0, ≥50 49, ≥60 14,7 ; 64 ms de latence, remplacé par `audiofast2` puis rejeté avec lui |
| `audioprio` | p50 43,3, ≥50 84, ≥60 12 : la classe d'ordonnancement ne rend rien |
| `audiooff` (`ea91273a`) | 40,6 / 29,3 / 6,0 : **non fidèle** (son coupé), ne se livre jamais ; reste le seul à montrer que l'audio porte la queue |
| `hostprio` (`523aa5cf`, #271) | **close-négative** : p50 47,1, ≥50 312,7/min contre 78,0 en base appariée |
| `hostprio-3000` (#270) | **non interprétable** : audio-off + priorité dans le même build (37,5 / 13,7 / 5,3) |
| `mirrorlite-*` et famille mirror/pipe | **famille close** au verdict à l'œil (`FAMILY-MIRROR-CLOSED`), 0 ms compté |
| `storefast` (`-1810`) / `storefast2` (`-2045`) | gel (`flips=1`) / régression p50 49,9, pics 587/41 par min |
| `stackos` (`-2500`), `stack3` (`-2700`) | condamnées par construction (chemin mémoire clos) |
| `schedfix`, `fps30`, `lwmux-wake1`, `ppureg-2300` | dégradé / inerte / neutre / annulé |

**INTERDITES** : `gta_drive` ; `mirror-*`, `pipecache-*`, `mirrorlite-*`, `stageu-lite-*`, `winlite-*`,
`pipepre-*`, `mirrormap-*`, `spikestack*`, `stack-pdb-*` ; `smallcull-*`, `frustumcull-sentinel-0555` ;
`drawbatch-0329`, `ringmap-0455`, `runframes-1310` ; `ppuprof-1900/1901/1902`. Un build-id consommé
ne se resoumet pas.

## MESURÉES CE SOIR (même créneau, 180 s, `scripts/xbox-verdict.py`)

| run | build | p50 | ≥50/min | ≥60/min | max | note |
|---|---|---:|---:|---:|---:|---|
| — | `stackop-2600` | **38,3** | 19 | 10 | 312,2 | seul p50 ≤ 39 |
| — | base vanilla `76ae9448` | 41,4 | 78,0 | 29,3 | 110,3 | référence |
| — | base A `d2bac1f3` | 43,7 | 380,5 | 249,4 | 161,7 | 22:36, chevauche deux `lego` abandonnés |
| — | base B `f882bc03` | en cours | — | — | — | démarrée 22:49:54 |
| — | `drawfast` `5f88d226` | 42,6 | 29,3 | 5,0 | 102,4 | queue coupée, p50 non |
| — | `ffifast` `ff21b89e` | 44,9 | 286,0 | 25,3 | 742,8 | pic = compilation de pipeline |
| — | `audiooff` seul | 40,6 | 29,3 | 6,0 | 80,5 | non fidèle |
| — | `audiofast` | 43,0 | 49 | 14,7 | 120,8 | latence 64 ms |
| — | `audiofast2` | 42,1 | 152,7 | 89,7 | 115,0 | rejeté |
| — | `audioprio` | 43,3 | 84 | 12 | 105,1 | ne passe pas |
| #271 | `hostprio` seul | 47,1 | 312,7 | 17,3 | 135,3 | négatif |
| #270 | audio-off + priorité | 37,5 | 13,7 | 5,3 | 174,9 | non interprétable |

Lecture : **aucun run ne passe**. `stackop` est le meilleur fidèle (p50 38,3, ≥50 19, ≥60 10) ;
`audiooff` montre que le son porte la queue, mais ne se livre pas ; `drawfast` coupe la classe
60–80 (≥60 5,0 contre 29,3 en base) sans toucher la médiane (42,6 contre 41,4), et le run base A
de 22:36 est le plus chargé de la soirée (380,5 ≥50/min). Bruit : p50 ±3,6 ms et ≥50/min
34–226 sur un même build ⇒ 9–16 runs/bras pour trancher 3 ms, ≥ 3 ABAB pour un ordre de grandeur.

## RÉPLIQUES DISPONIBLES

| rôle | build-id | md5 `.text` |
|---|---|---|
| base A | `gta-d2bac1f32b5f-e3b0c4` | `90ae4461f8838ccd05839817f5b4b3d0` |
| base B | `gta-f882bc03603b-e3b0c4` | `90ae4461f8838ccd05839817f5b4b3d0` |
| stackop | `stackop-2600` | `30e25b7bbcde5d8e042d2fbd56813c8d` |
| stackop repl1 | `gta-40f2084188d6-e3b0c4` | `45f1004158477ceca9b77cc2382123e3` |
| stackop repl2 | `gta-7a8206902f6f-e3b0c4` | `45f1004158477ceca9b77cc2382123e3` |
| stackop repl3 | `gta-24e55e60f3a0-e3b0c4` | `45f1004158477ceca9b77cc2382123e3` |

Les trois répliques `stackop` sont identiques entre elles ; contre `stackop-2600`, 4 octets
(déplacements RIP vers `.rdata` décalé de 11 octets, id plus long). Ne jamais réutiliser le build
vanilla de 21:03 (`gta-76ae94483762`) : son `.text` diffère (arbre régénéré après coup).

## PROCHAINE ACTION

1. Attendre base B (running) et `memmove` (file n°4) ; `drawfast` et `ffifast` sont mesurés une
   fois chacun, non appariés : rien n'est tranché.
2. ABAB apparié dans un seul créneau : base A, variante, base B — 3 runs/bras minimum, `memmove`
   puis `ringfast` (staged) ; `stackop` repl1 en file n°2.
3. `stackppu`, `stackfull`, `drawffi` : pas de build-id, rien à soumettre ; `waitfast` reste un
   diagnostic du drapeau (gain nul) ; `nothrottle` après les leviers.

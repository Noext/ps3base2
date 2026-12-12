# Budget d'image Xbox et liste des spikes — journaux Xbox uniquement

Sources : `bindlayout-session/A/ps3base.log` (c36ba73b) et `B/ps3base.log`
(bindlayout-clean), 12/12 17:15–17:20, fenêtre de marche 94,0–151,3 s (A) et
94,5–149,6 s (B), 1 440 / 1 380 flips, 1 048,6 / 1 090,6 draws/flip.
Aucun chiffre Linux, VM ou Harbor n'entre dans ce document.

## 1. Budget d'une image moyenne (A, c36ba73b) — 39,78 ms, 25,14 fps

| poste (par image) | ms | % | source Xbox |
|---|---:|---:|---|
| **Renderer draw** | **21,98** | **55,2** | `rsx: renderer per frame: draw …` |
| — **record** (wgpu draw/mirror) | **15,48** | **38,9** | `rsx:   phases: … record` |
| — textures+ubo (dont bind 3,18) | 3,83 | 9,6 | `phases` |
| — vertices | 1,77 | 4,4 | `phases` |
| — programs | 0,46 | 1,2 | `phases` |
| — indices | 0,19 | 0,5 | `phases` |
| — misc + pipeline | 0,04 | 0,1 | `phases` |
| présent | 0,00 | 0,0 | `renderer per frame: present 0.00` |
| frame complete | 0,04 | 0,1 | idem |
| **attente (frame − draw − présent)** | **17,76** | **44,6** | 39,78 − 21,98 − 0,04 |
| **somme** | **39,78** | **100** | 1000 / 25,14 |

Vblanks/flip mesurés : **2,38** (médiane des fenêtres 5 s : 2,31–2,52).
FIFO busy : **69,6 %** (27,7 ms) — le thread qui consomme le flux RSX est
occupé 27,7 ms, dont 22,0 de draw ; le reste est idle en attente de commandes.

Threads (dumps `status: ppu`, 49/48 instantanés sur la marche) :
`RenderQueue` **71 % bloqué en usleep 141** (28 % running), `main_thread`
97 % usleep, `audiops3` 85 %, `StreamThread` 95 %, `MainThread` 83 %
running, `file`/`textdb` 97–100 % running (mais peu d'activité utile).
Les threads PPU **attendent** pendant que le renderer travaille : ils ne sont
pas le chemin.

Comparaison B (bindlayout-clean) : draw 22,52 ms, **record 14,05**,
**vertices 3,68** (+1,9), textures+ubo 3,94 ; frame 39,91 ms. Le gain de
record (−1,4 ms) est reperdu en vertices (+1,9) — même total.

**Réserve de méthode** : B n'est pas « c36ba73b + bindlayout ». A = `c36ba73b`
(base `76ae9448`, sans vtxcache) ; B = `bindlayout-clean` sur `base76`
(`0db9c388`, avec vtxcache). L'écart `vertices` (+1,9 ms) est la signature
vtxcache de base76, pas bindlayout (cf. `XBOX-BEFORE-ANOMALY.md`). La colonne
B sert donc à montrer où va le temps, pas à attribuer un gain à bindlayout.

## 2. Liste des spikes (images ≥ 50 ms = 3 vblanks ou plus)

Fenêtre de marche : **41 spikes en A (2,8 % des images), 37 en B (2,7 %)**.
Tous les spikes ne se ressemblent pas : deux familles.

### Famille 1 — explosion du draw/record, avec compilation de shader

| t (s) | gap | draw | wait | uploads | cause visible |
|---|---:|---:|---:|---:|---|
| A 100,56 | 112,0 | **103,8** | 8,2 | 1 (0,30 Mo) | `wgpu: shader dumped` dans ±1,5 s |
| A 99,12 | 96,4 | **86,7** | 9,7 | 2 | `shader dumped` |
| A 98,53 | 70,5 | 55,3 | 15,2 | 20 (0,70 Mo) | `shader dumped` + uploads |
| A 96,37 | 71,2 | 63,1 | 8,1 | 0 | record 19,6 (max) |
| B 102,27 | 162,1 | **158,4** | 3,7 | 3 (0,10 Mo) | `shader dumped` |
| B 98,76 | 108,4 | **102,0** | 6,4 | 1 (0,30 Mo) | `shader dumped` (98,68) |
| B 124,37 | 103,6 | 96,4 | 7,2 | 2 | `shader dumped` |
| B 104,33 | 94,8 | 86,2 | 8,6 | 0 | `shader dumped` |

Signature : `draw` explose (86–158 ms), `record` monte (12–19 ms de moyenne,
pics non isolés), `uploads>0`, et une ligne `wgpu: shader dumped:
shader_<hash>.spv` tombe dans la seconde. Ce sont des **compilations de
shader/pipelines en cours de jeu**, pas du streaming de textures.

### Famille 2 — attente pure (le renderer finit, l'image attend)

| t (s) | gap | draw | wait | contexte |
|---|---:|---:|---:|---|
| A 107,88 | 86,1 | 22,1 | **64,0** | draw normal, attente 64 ms |
| A 128,33 | 75,5 | 23,1 | **52,4** | attente |
| A 95,81 | 68,3 | 23,4 | **44,9** | début de marche |
| A 130,64 | 79,0 | 35,0 | **44,0** | attente |
| A 94,16 | 82,1 | 43,7 | 38,4 | record 19,6 |
| B 113,25 | 79,9 | 24,7 | **55,2** | attente |
| B 134,45 | 64,6 | 23,5 | **41,1** | attente |
| B 94,98 | 75,8 | 51,6 | 24,2 | uploads 1,30 Mo |

Signature : `draw` reste à 22–25 ms, mais `wait` (gap − draw) saute à
40–64 ms : le renderer a fini, c'est **le flip/GPU/attente qui bloque**.
Aucune création de shader ni upload associé dans la majorité de ces cas.

### Répartition temporelle

Les deux familles se concentrent au **début de la fenêtre de marche**
(94–108 s = 20 premières secondes après l'injection `ly-`), puis
s'espacent (113–134 s), avec une queue à 149 s en B. Le régime « calme »
(108–113 s, 135–148 s) n'a presque aucun spike.

## 3. Ce qui manque pour conclure (et ce que la Xbox peut dire)

- Les logs ne donnent le détail par image que pour les spikes ≥ 50 ms ; les
  images entre 33,4 et 50 ms ne sont pas listées.
- Le temps GPU n'est pas horodaté ; `wait` mélange attente de vblank,
  présentation et exécution GPU.
- La famille 2 (attente) n'a pas de poste identifié : il faut une sonde
  par image qui enregistre `gap`, `draw`, `record`, `uploads`, créations de
  shader et l'état du thread FIFO au moment du flip.

## 4. Conséquence pour l'objectif (100 % à 2 vb, max ≤ 33,4 ms)

Aujourd'hui : médiane 39,78 ms (**+6,4 ms** au-dessus de 33,4), et 41/37
spikes ≥ 50 ms. Deux chantiers distincts, dans cet ordre :

1. **Supprimer les spikes** : les plus gros sont des compilations de shader
   en jeu (famille 1) et des attentes de flip (famille 2). Tant qu'elles
   existent, « zéro image à 3 vb » est impossible.
2. **Descendre la médiane de 6,4 ms** : le seul poste assez gros est
   `record` (15,48 ms, 38,9 %), suivi de textures+ubo (3,83) et vertices
   (1,77). Le renderer doit passer de 22,0 à ~15,6 ms.

Prochaine étape imposée : une **session Xbox courte** (≤10 min, verrou,
restauration c36ba73b, superviseur prévenu) avec une sonde par image
(gap/draw/record/uploads/shader/FIFO) pour (a) compter toutes les images
>33,4 ms et les classer, (b) confirmer la cause des familles 1 et 2.

## 5. Histogramme par image (session sonde du 12/12 17:56, c36ba73b + instrumentation)

`frames.bin` récupéré (5 451 images, 80 o/rec, `GFRM1`), fenêtres :
marche 92–148 s (1 207 images), conduite 150–209 s (1 469 images).
**Réserve** : la sonde logue une ligne `slowframe` par image ≥33 ms
(1 183 lignes sur la marche) et le monde mesuré est plus lourd que la
référence 17:15 (même run : sonde vblank 2,6–3,1 vb contre 2,38) — les
absolus ne sont donc pas comparables au budget §1 ; seule la structure
l'est.

| fenêtre | gap méd. | gap p99 | draw méd. | draw p99 | ≤33,4 | 33,4–50 | ≥50 |
|---|---:|---:|---:|---:|---:|---:|---:|
| marche 92–148 s | 46,1 | 65,6 | 27,2 | 38,5 | **2,4 %** | 72,5 % | **25,1 %** |
| conduite 150–209 s | 39,5 | 58,0 | 26,1 | 40,7 | **5,7 %** | 91,6 % | **2,7 %** |

Dans la bande 33,4–50 ms, **le draw domine dans 94 % (marche) et 99 %
(conduite) des images** : sur cette session, le temps d'image est
draw-bound, pas attente-bound. `record` médian = 19,7 / 18,8 ms.
La cible `draw p99 < 27 ms` est loin (38,5 / 40,7).

**Défauts de la sonde à corriger avant la session de référence** :
`GOWA_SLOW_FRAME_MS` doit être 0 (pas de log par image) et le CSV timeline
doit être `fflush` (il est absent : 0 o, écriture bufferisée perdue à
l'arrêt). `frames.bin` suffit pour l'histogramme ; le CSV est nécessaire
pour production/flip.

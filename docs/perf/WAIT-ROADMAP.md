# WAIT-ROADMAP — ≥4 vb en marche (26,8 %) : discriminateurs ordonnés

**Objectif (Maxime, non reformulé)** : **≥3 vb ≈ 0 en marche** (aujourd'hui **56,0 %** = 29,2 % à 3 vb + 26,8 % à ≥4 vb). Ce roadmap vise le **jalon intermédiaire autorisé : 0 image ≥4 vb** — un jalon, jamais l'objectif atteint (à 0 ≥4 vb, les 3 vb restent des spikes visibles). Reporting : chaque verdict donne les deux chiffres, `% ≥3 vb` et `% ≥4 vb`, avec la fenêtre et le n.

Prémisse `STALL-TIMING` (`ly-`, n=1 187) : 37,0 % à 2 vb, 29,2 % à
3 vb (draw), **26,8 % à ≥4 vb** — soit 56,0 % à ≥3 vb ; sur les ≥4 vb, draw/submit/top1 =
ceux des 3 vb : image prête, tick manqué. Prédiction falsifiable =
les deux chiffres `% ≥3 vb` et `% ≥4 vb` (fenêtre et n), jamais le fps.

| Test | Teste | Prédiction si vraie | Si échec |
|---|---|---|---|
| `fifoprio` (absent) | Famine du thread FIFO (`TIME_CRITICAL`) | `prio=15 set=ok` **et** ≥4 vb ↓ | `set=ok` sans effet = FIFO disculpé ; surveiller l'audio |
| `presentmode-hist-0157` | Swapchain/`present` (file fence→présentation) | `present_wait_us` ↓ **et** ≥4 vb ↓ | ↓ sans effet = swapchain disculpée |
| `fifoprobe` (à créer) | Déscheduling du thread FIFO pendant le stall | déschedule corrélé aux ≥4 vb | absent aux stalls = thread innocenté |

## Ordre (une session ≈8 min)

1. `gridanchor-hist-0025` **écarté** (session 02:24–02:31,
   `rejete`/`neutre`, outil INVALIDE : grille déjà précise <1 ms,
   resyncs pendant les stalls ; `GRIDANCHOR-RESULT.md`).
2. `nopace-hist-0124` **rejeté** (session 03:02–03:08,
   `NOPACE-RESULT.md`) : `waits=0` confirmé, ≥3 vb 24,2 %→61,3 %
   (Δ +37,1 pts [33,6 ; 40,4], z=19,7), ≥4 vb 1,7 %→2,5 %. La grille
   n'est pas la cause — elle aligne sur 2 vb, la supprimer dégrade.
   La famille attente-precision est disculpée : grille déjà précise
   (`gridanchor` <1 ms) + `nopace` pire ⇒ `timeres`/`fifospin` sans
   objet, ne pas les courir. Priorité au corps du `draw`/`record`.
3. `timeres-hist`/`fifospin-hist` : **sans objet** (`nopace` rejeté
   disculpe la famille précision ; `fifospin` en outre inopérant par
   construction, `FIFOSPIN-NOOP.md`). Ne pas courir.
4. Reste possible côté attente, non testé : `fifoprio` (réveil du
   thread FIFO ; paquet absent, sonde hist à porter) et
   `presentmode-hist-0157` (swapchain). Puis `fifoprobe`
   (déscheduling du thread) si les précédents échouent.

## Instrumentation obligatoire

Aucun test ne compte sans `frames.bin` GFRM1 de sa manche :
**max, p99.9, distribution des vb**, paire A contemporaine. Sans
`frames.bin` : session invalide. `fifoprio` sans patch hist ne
compte donc pas. Chaque verdict donne les deux chiffres, `% ≥3 vb` et
`% ≥4 vb`, avec la fenêtre et le n : ce roadmap vise le jalon 0 ≥4 vb,
jamais l objectif final (≥3 vb ≈ 0).

## Si aucun discriminateur ne bouge

Le chaînon non mesuré est la **complétion GPU/`present`** :
session sonde `gpustamp-2212` (`gpu_ms`/`gpu_done_ns`/`gpu_submit`).
Si `gpu_done` suit le tick manqué, la file est dans la
swapchain/fence. Si `gpustamp` est propre : trace par paquet du
thread FIFO (`put`→lecture→flip corrélé aux ≥4 vb) et
`vblanksync-2316` (GVBS1 : le tick vblank est-il émis à l'heure ?).
Ne pas rouvrir l'arbre `wait` avant ces deux mesures. Et garder la fin en vue : l'objectif final ≥3 vb ≈ 0 exigera de couper le corps du `draw` (24,6 ms dont 17,7 de `record`) — **`RECORD-BREAKDOWN` est la priorité**, ce roadmap n'est que le jalon ≥4 vb.

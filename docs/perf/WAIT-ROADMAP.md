# WAIT-ROADMAP — ≥4 vb en marche (26,8 %) : discriminateurs ordonnés

Prémisse `STALL-TIMING` (`ly-`, n=1 187) : 37,0 % à 2 vb, 29,2 % à
3 vb (draw), **26,8 % à ≥4 vb** ; sur les ≥4 vb, draw/submit/top1 =
ceux des 3 vb : image prête, tick manqué. Prédiction falsifiable =
distribution des vb, jamais le fps.

| Test | Teste | Prédiction si vraie | Si échec |
|---|---|---|---|
| `fifoprio` (absent) | Famine du thread FIFO (`TIME_CRITICAL`) | `prio=15 set=ok` **et** ≥4 vb ↓ | `set=ok` sans effet = FIFO disculpé ; surveiller l'audio |
| `presentmode-hist-0157` | Swapchain/`present` (file fence→présentation) | `present_wait_us` ↓ **et** ≥4 vb ↓ | ↓ sans effet = swapchain disculpée |
| `fifoprobe` (à créer) | Déscheduling du thread FIFO pendant le stall | déschedule corrélé aux ≥4 vb | absent aux stalls = thread innocenté |

## Ordre (une session ≈8 min)

1. `gridanchor-hist-0025` **écarté** (session 02:24–02:31,
   `rejete`/`neutre`, outil INVALIDE : grille déjà précise <1 ms,
   resyncs pendant les stalls ; `GRIDANCHOR-RESULT.md`).
2. `nopace-hist` : **test de famille** — succès ⇒ `timeres`/
   `fifospin` inutiles (plus de grille ; reste le verdict
   captures/tearing) ; échec net ⇒ les trois tests de précision
   d'attente sont disculpés sans être courus. Seul cas où ils
   restent utiles : `nopace` prouvé mais inadoptable.
3. `timeres-hist` (chemin gouvernant fps-unlock). `fifospin-hist`
   **écarté** : inopérant par construction — la branche fps-unlock
   (`sleep_until_ns(next_flip)`) sort avant le bloc spin `pending_flip` ;
   71 fenêtres `spins=0 sleeps=0` en session 0214 (`FIFOSPIN-NOOP.md`).
   Recâblage dans la branche fps-unlock seulement si `nopace` échoue.
4. `fifoprio` : paquet absent, sonde hist à porter ; cousin de
   `fifospin`. Puis `presentmode-hist-0157` (swapchain) et
   `fifoprobe` (déscheduling du thread) si les précédents échouent.

## Instrumentation obligatoire

Aucun test ne compte sans `frames.bin` GFRM1 de sa manche :
**max, p99.9, distribution des vb**, paire A contemporaine. Sans
`frames.bin` : session invalide. `fifoprio` sans patch hist ne
compte donc pas.

## Si aucun discriminateur ne bouge

Le chaînon non mesuré est la **complétion GPU/`present`** :
session sonde `gpustamp-2212` (`gpu_ms`/`gpu_done_ns`/`gpu_submit`).
Si `gpu_done` suit le tick manqué, la file est dans la
swapchain/fence. Si `gpustamp` est propre : trace par paquet du
thread FIFO (`put`→lecture→flip corrélé aux ≥4 vb) et
`vblanksync-2316` (GVBS1 : le tick vblank est-il émis à l'heure ?).
Ne pas rouvrir l'arbre `wait` avant ces deux mesures.

# WAIT-ROADMAP — ≥4 vb en marche (26,8 %) : discriminateurs ordonnés

Prémisse `STALL-TIMING` (`ly-`, n=1 187) : 37,0 % à 2 vb, 29,2 % à
3 vb (draw), **26,8 % à ≥4 vb** ; sur les ≥4 vb, draw/submit/top1 =
ceux des 3 vb : image prête, tick manqué. Prédiction falsifiable =
distribution des vb, jamais le fps.

| Test | Teste | Prédiction si vraie | Si échec |
|---|---|---|---|
| `gridanchor-hist-0025` | Dérive de grille (ré-ancrage `now+P` à chaque retard) | `err_us` p95/max ↓ vs ±3 ms **et** ≥4 vb ↓ | `err_us` ↓ sans effet = dérive disculpée ; inchangé = période tronquée |
| `nopace-hist` | L'attente de grille 59,94 Hz au flip | `waits=0` **et** ≥4 vb ↓ fort | `waits=0`, ≥4 vb persistants = grille disculpée (prod FIFO ou fence/present) |
| `timeres-hist` | Résolution timer Win32 au réveil | `wake_err_us` p95/max ↓ **et** ≥4 vb ↓ | ↓ sans effet = résolution disculpée ; inchangé = déjà forcée |
| `fifospin-hist` | Réveil d'ordonnancement près échéance (spin <1 ms sur `pending_flip`) | `spins>0`, `sleeps`→0, ≥4 vb ↓ | `spins≈0` = `pending_flip` non armé sous `GOWA_FPS_UNLOCK=1` ; spins sans effet = réveil disculpé |
| `fifoprio` (absent) | Famine du thread FIFO (`TIME_CRITICAL`) | `prio=15 set=ok` **et** ≥4 vb ↓ | `set=ok` sans effet = FIFO disculpé ; surveiller l'audio |

## Ordre (une session ≈8 min)

1. `gridanchor-hist-0025` (en cours, coût payé) : tranche
   dérive-vs-réveil.
2. `nopace-hist` : **test de famille** — succès ⇒ `timeres`/
   `fifospin` inutiles (plus de grille ; reste le verdict
   captures/tearing) ; échec net ⇒ les trois tests de précision
   d'attente sont disculpés sans être courus. Seul cas où ils
   restent utiles : `nopace` prouvé mais inadoptable.
3. `timeres-hist` (chemin gouvernant fps-unlock), puis
   `fifospin-hist` (`pending_flip` seulement).
4. `fifoprio` en dernier : paquet absent, sonde hist à porter ;
   cousin de `fifospin`, seulement si `nopace` échoue.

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

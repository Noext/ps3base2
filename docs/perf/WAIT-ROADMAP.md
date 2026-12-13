# WAIT-ROADMAP — ≥4 vb en marche (26,8 %) : discriminateurs ordonnés

Prémisse `STALL-TIMING` (fenêtre `ly-`, n=1 187) : 37,0 % à 2 vb,
29,2 % à 3 vb (draw), **26,8 % à ≥4 vb (attente)** ; sur les ≥4 vb,
draw/submit/top1 = ceux des 3 vb : l'image est prête, le tick est
manqué. Chaque test ci-dessous vise une cause du tick manqué, avec
prédiction falsifiable sur la distribution des vb, pas sur le fps.

| Test | Teste | Prédiction si l'hypothèse est vraie | Si la prédiction échoue |
|---|---|---|---|
| `gridanchor-hist-0025` (en cours) | Dérive de grille : échéance ré-ancrée sur `now+P` à chaque retard (limiteur fps-unlock + tick vblank) | `err_us` p95/max ↓ vs ±3 ms **et** ≥4 vb ↓ | `err_us` ↓ sans effet sur ≥4 vb = grille disculpée (réveil précis, tick manqué ailleurs) ; `err_us` inchangé = mécanisme inefficace (période tronquée/`deadline_ns` `thread_local`) |
| `nopace-hist` (build) | L'attente même de la grille 59,94 Hz au flip | `waits=0` **et** ≥4 vb disparaissent/chutent fortement | `waits=0` mais ≥4 vb persistent = la grille n'est pas le tick raté ; cause en amont (prod FIFO) ou en aval (fence GPU/present) |
| `timeres-hist` | Résolution des timers Win32 au réveil (`timeBeginPeriod(1)` non tenue par le processus) | `wake_err_us` p95/max ↓ vs ±3 ms **et** ≥4 vb ↓ | `wake_err_us` ↓ sans effet = résolution disculpée ; inchangé = période déjà forcée |
| `fifospin-hist` | Coût de réveil d'ordonnancement près de l'échéance (dormir vs spin borné <1 ms sur `pending_flip`) | `spins>0`, `sleeps` près échéance →0, ≥4 vb ↓ | `spins≈0` = `pending_flip` jamais armé sous `GOWA_FPS_UNLOCK=1` (chemin non gouvernant sur Xbox) ; spins élevés sans effet = réveil disculpé |
| `fifoprio` (paquet absent) | Famine du thread FIFO (`TIME_CRITICAL` 15 vs `HIGHEST` 2 de la base) | `prio=15 set=ok` **et** ≥4 vb ↓, `idle` FIFO ↓ | `set=ok` sans effet = thread FIFO disculpé ; voir aussi l'audio (priorité extrême) |

## Ordre (une session ≈8 min chacune)

1. **`gridanchor-hist-0025`** : en cours, il se termine (coût déjà
   payé) ; son `err_us` tranche dérive-vs-réveil pour la suite.
2. **`nopace-hist`** : le discriminateur de famille. Succès ⇒
   `gridanchor`/`timeres`/`fifospin` deviennent inutiles (plus de
   grille à attendre ; reste le verdict fidélité captures/tearing).
   Échec net (`waits=0`, ≥4 vb inchangés) ⇒ même conclusion dans
   l'autre sens : les trois tests de précision d'attente sont
   disculpés sans être courus. Seul cas où ils restent utiles :
   `nopace` prouvé mais inadoptable (captures divergentes, build
   invalide) — alors chercher la précision qui garde le pacing.
3. **`timeres-hist`**, puis **`fifospin-hist`** : `timeres` d'abord
   car il agit sur le chemin gouvernant (`sleep_until_ns` du
   fps-unlock) ; `fifospin` ne vise que `pending_flip`.
4. **`fifoprio`** en dernier : paquet absent, patch hist à porter
   en plus ; cousin de `fifospin` (ordonnancement), à ne courir
   que si `nopace` échoue (prod FIFO encore suspecte).

## Instrumentation obligatoire

Aucun test ne compte sans `frames.bin` GFRM1 de sa manche :
**max, p99.9, distribution des vb (parts 2/3/≥4 vb)** rapportées,
paire A contemporaine. Sans `frames.bin` : session invalide
(quantiles `n/a`, seul le compteur propre du levier parle).
`fifoprio` en l'état (pas de patch hist) ne compte donc pas :
porter la sonde d'abord.

## Si aucun discriminateur ne bouge

La prémisse « image prête » a été mesurée côté CPU (`framebudget`) ;
le chaînon non instrumenté est la **complétion GPU/`present`**.
Prochaine sonde : `gpustamp-2212` (`gpu_ms`/`gpu_done_ns`/
`gpu_submit`) en session sonde — si `gpu_done` suit le tick manqué,
la file est dans la swapchain/fence, pas dans l'attente. Si
`gpustamp` est propre aussi, changer de méthode : trace par paquet
du thread FIFO (horodatage `put`→lecture→flip corrélé aux ≥4 vb)
et `vblanksync-2316` (GVBS1 : le tick vblank lui-même est-il émis
à l'heure ?). Ne pas rouvrir l'arbre `wait` avant ces deux mesures.

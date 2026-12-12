# PACING-GRID — grille `next_flip` (unlock, Xbox A/B)

## Règle

`rsx.cpp:252-263`, `GOWA_FPS_UNLOCK=1` (`fps_unlock.cpp:51-57`) : cible =
refresh guest (`170-176`, 59,94 Hz, T=16,683 ms), `time_scale=1` ici.
`next_flip` statique, init 0. Si `now < next_flip` : `sleep_until_ns(next_flip)`,
puis `flip_done`. Avance : `next_flip += T`. Retard ≥ T : aucun sleep,
reset `next_flip = now + T`. Même règle côté guest : `pace()` (`fps_unlock.cpp:107-122`).

## Simulation (Python, règle transcrite)

Arrivées monde 39,8 ms (σ 2,5, spikes 5 %) → médiane 40,0, σ 5,7,
sleep>0 : 0/3000. Menus 16,68 ms → médiane 16,68, sleep majoritaire.
La grille ne freine qu'en avance ; en retard elle se réarme à `now+T`,
donc l'intervalle = travail réel, jamais ramené à k·T (33,4/50,0).
39,8 = 2,38·T par le travail (draw 22,0 + production ~12 + divers 5,7),
pas par la grille — d'où un intervalle continu.

## Logs Xbox

`bindlayout-session/A|B/ps3base.log` : ligne 2 `GOWA_FPS_UNLOCK=1`,
`GOWA_TURBO=1` (échelle 1, `ppu_ops.cpp:72`), T exacte. Monde : sonde
~126 flips/5 s ⇒ 39,7 ms, `vblanks/flip=2,38`. `fifo 5s packets` :
flip 11,2 %/7,2 % ⇒ 4,46/2,87 ms = dx du paquet (`rsx.cpp:776,844-847`,
`present` 0,00 ms loggé), pas le sleep, non instrumenté : la règle
prédit ~0 en monde, les arrivées y dépassent toujours T.

## Leviers / risque

Cible 30 Hz : médiane inchangée (simu 40,1), sleep ~0 — le monde est
déjà derrière. Unlock total : inchangé en monde, perd le plafond
menus (timestep non compensé en `follow_refresh`) ; tearing évité,
FIFO Vulkan (`presenter.cpp:239-240`, immédiat seulement si cible >60,5).
Seul levier efficace : lisser la production (`put` en avance) ou
réduire le draw — déplace la médiane vers 33,4 seulement si
`production ≤ draw`. Pas de dérive cumulative : le reset absorbe le retard.

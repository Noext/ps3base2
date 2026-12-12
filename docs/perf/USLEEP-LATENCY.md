# Latence `host::sleep_us` — mesure Linux/VM, proto spin ≤200 µs

Banc autonome (source commune, A/B entrelacé 3 rounds, épinglé) liant le vrai
`hostsleep.cpp` de `perf/base76` et du proto `perf/usleep-lowlat`
(`PS3BASE_SLEEP_SPIN_US`, défaut 200, `0`=off). Linux 14:07 UTC, load
4.03/4.97/6.63 (bac partagé). VM RYZEN9-VM, Win 26300, 8 vCPU, aucun `ps3base`.

| demandé | Linux base | Linux proto | VM base | VM proto |
|---|---|---|---|---|
| 30 µs | méd 30 µs | 30 µs | 30 µs | 30 µs |
| 130 µs | 130, p90 137 µs | 130, p90 130 µs | **0, p90 539 µs** | **130, p90 130 µs** |
| 1000–16100 µs | conforme ±1 % | idem | 1015 µs → 16033 µs | idem |

**Diff.** Linux : médiane inchangée, ~7675 app/s des deux côtés, p99
170→131 µs, mais CPU 2 %→99 %. VM : à 130 µs la base absorbe la deadline
(médiane 0 µs, p90 539 µs, ~7300 app/s) ; le proto rend 130 µs net
(~7670 app/s). Poll 130 µs (flag +5 ms) : overshoot médian VM 64→16 µs,
max 8 ms→130 µs.

**Gain borné Xbox.** Le poll RenderQueue ne gagne que la latence de réveil
(≤ ~1 ms/trame), **pas les 34,7 ms**. Risque : burn CPU 100 % du thread qui
spinne (starvation RSX/audio déjà mesurée ailleurs) ; plafond 200 µs puis
timer, `yield` après 8 tours `pause`. Recommandation : A/B Xbox court
(200 vs 0, 2 min, fps + CPU RenderQueue) avant tout merge.

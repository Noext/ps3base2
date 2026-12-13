# PPUREG2-RESULT — `ppureg2-2400` : **mesuré, non validé**

**Run.** `run-1797186373614386284-374516` (#266), `gta_walk` 480 s, `device_lost=0`, monde rendu, **0 ligne `[ppu] trap`** : l'audit est confirmé. GPR en variables locales (81,5 % des accès).

**Méthode.** Intervalles entre `wgpu: submit(frame): enter`, 180 dernières secondes.

| Build | n | fps | p50 | p95 | p99 | ≤33,4 ms | ≥50 ms/min | ≥60 ms/min | max |
|---|---|---|---|---|---|---|---|---|---|
| base `lwmux-wake1` | — | 23,3 | 42,6 | — | — | — | 48 | 11 | — |
| `opt3b-2200` (`-O3`) | — | 25,3 | 39,1 | 45,2 | 54,0 | 3,0 % | 21 | 11 | — |
| **`ppureg2-2400`** | 4 597 | **25,5** | **38,7** | 45,0 | 54,6 | 3,7 % | 22,7 | **9,3** | 107,5 |

**Lecture.** Médiane : **42,6 → 38,7 ms, gain ≈3,9 ms**. Pics : ≥60 ms **9,3/min** contre 11/min en base — le bruit, donc **inchangés**. Règle (OSD meilleur **et** pics en baisse) : **mesuré, non validé**. Forge : 26,03 fps / 60 s.

**Les pics.** Sur 51 `slowframe` ≥50 ms (ligne non échantillonnée) : médiane gap **56,0 ms**, draw 25,7, present 0,0, fence 0,0 ⇒ **30 ms hors draw/present/fence** ; pire 107,8 ms, draw 25,6 ⇒ **82 ms**. La frame médiane du run (38,7 ms) a le même draw ⇒ le travail hors rendu passe de **≈13 ms à 30–82 ms**. Les pics sont un **burst de travail du thread principal**, pas un écart de rendu : problème **distinct** de `-O3`, mémoire, GPR ; `frameprobe-2900` (`logic_ms`, `submit_ms`, `fence_ms`, `cpu_ms`) doit nommer lequel.

**Question ouverte.** `ppureg2` **sans `-O3`** atteint `opt3b` **avec `-O3`** : probablement le même travail mémoire économisé, donc empilement non additif. `stackop-2600` doit être **mesuré** — pas supposé.

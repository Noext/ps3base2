# Pics ≥50 ms : rafales aléatoires, pas de timer

**Verdict.** Aucune période 0,5–30 s : rafales de 1–3 images, écarts sans loi fixe.

**Méthode.** `wgpu: submit(frame): enter` : 266 (`ppureg2-2400`, 10 369 images, 402,8 s,
tronqué) + 5 runs GTA. Régime établi `t ≥ 110 s`. Test : Rayleigh 0,5–30 s contre un nul de
Poisson inhomogène (lissage 6 s, 80 tirages).

**Résultat.** maxR toujours sous le p95 du nul. Seul « hit », T = 29,7 s (266 entier) : un
épisode 87–108 s (186/398 pics, fin du streaming), artefact absent en régime établi. Contrôle : elle voit `presentdiag` 1,02 s, `rsx: flip` 2,3 s,
`live objects` 0,18 s ; aucun ne coïncide avec les pics (flip → 6 %, 7 % attendu).

**Forme.** 61 % des écarts < 0,25 s, cv 2,16, P(pic|pic) = 1,2–6× la base. Le travail ne bouge
pas : `chunk` 0,03 ms/draw sur image lente comme normale ; `slowframe` : draw 49–56 % du
trou, ~50 % inexpliqué *avant* le draw.

**Prochaine mesure** (une ligne) : dans `slowframe`, `pre` = entrée d'image → premier
draw et `wake` = réveil du thread invité. `pre` domine → ordonnancement hôte ; draw
domine → travail.

| run | images | ≥50 ms | /s | P(n\|n) | cv écart | maxR<T | nul p95 | verdict |
|---|---:|---:|---:|---:|---:|---:|---:|---|
| 266 `ppureg2-2400` | 7359 | 152 | 0,52 | 5,1 | 1,26 | 0,197 @5,2 s | 0,257 | non |
| 259 `opt3b-2200` | 7610 | 106 | 0,36 | 6,1 | 0,93 | 0,280 @3,5 s | 0,298 | non |
| 245 `opt3-2100` | 7057 | 111 | 0,38 | 3,4 | 1,01 | 0,284 @2,8 s | 0,287 | non |
| 247 `ppuprof-1902` | 6387 | 799 | 2,75 | 2,7 | 1,94 | 0,095 @8,4 s | 0,101 | non |
| 241 `ppuprof-1901` | 5917 | 785 | 2,89 | 1,2 | 1,44 | 0,081 @2,4 s | 0,104 | non |
| 239 `schedfix-1930` | 6583 | 1032 | 3,54 | 1,8 | 1,78 | 0,065 @0,9 s | 0,089 | non |

266 : 398 ≥50 ms, 154 ≥60 ms.

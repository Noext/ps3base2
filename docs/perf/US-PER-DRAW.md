# µs/draw incrémental (`xbox-us-per-draw.py`, durable `ps3base2/scripts/` + `xbox-proof/scripts/`)

```sh
python3 scripts/xbox-us-per-draw.py SESSION [--json] [--draws-per-image F]
python3 scripts/xbox-us-per-draw.py DIR_A DIR_B   # ou --arms DIR_A DIR_B
```

Lecture seule, aucun run. Par manche (un log, jamais concaténés) : `mirrorlite:` (`avg` cumulatif /5000 draws), `stageulite:` (sans µs : rapportés, jamais convertis), `drawprof2:` (`before`/`mirror` /1200 draws), `drawprof` (ms/fenêtre → µs), tout `us_per_draw`/`avg`/`before…us`/`mirror…us` avec `draws=`.

Seul l’`avg`/cumulatif compte : Δ(cumul×draws)/Δdraws. Le `p50` (médiane de 64) est « NON FIABLE » : refus de conclure sur `p50` seul.

Par bras : µs/draw pondéré draws (IC95 blocs L=3), σ, draws, cumul final ; Δ B−A + IC95 par série commune ; requis pour 0,5 et 1 µs/draw (80 %, α 5 %, σ poolée × DEFF). `fen. courte` si σ≫moyenne. Exits 0/3/2.

Testé 7/7 synthétique (baisse conclue, piège p50 inversé → non concluant, multi-formats, absents→n/a, poolée) + réelle `fair-session-mirror-lite-hist-0452` : B `mirrorlite` 15,5, Δ `mirror` −4,0 µs IC incluant 0 → non concluant.

# XBOX-VERDICT — la seule sortie qui fait foi

`python3 scripts/xbox-verdict.py <run_id>` télécharge `ps3base.log` et la
dernière `shot-*.png` (plus grand indice), puis rend trois lignes :

- **MESURE** — intervalles `wgpu: submit(frame): enter`, 180 dernières secondes
  (`--window`) : n, fps, p50, p95, p99, %≤33,4 ms, ≥50/min, ≥60/min, max.
- **OSD** — tesseract sur la capture : FPS, MIN, AVG, MAX (virgule ou point)
  et pixels de la bande rouge (`R>150` et `R>G+B`), largeur et aire.
- **VERDICT** — `OK` seulement si `≥60/min == 0`, `≥50/min < 5`, `p50 ≤ 39 ms`
  et bande rouge vide (< 500 px ; `hostprio-3000` = 21 564 px non vide ;
  `SPIKE: NONE YET` = 0 px, cas seulement synthétique — voir
  `VALIDATION-TABLE`).

Options : `--json`, `--selftest`, `--log`/`--shot` (fichiers locaux),
`--log-dir`, `--shot-dir`, `--band-min-px`, `--forge-url`.

**Seule cette sortie fait foi pour un run** : ni les compteurs forge, ni un
histogramme cumulé ne la remplacent.

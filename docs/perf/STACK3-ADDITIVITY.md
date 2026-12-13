# STACK3-ADDITIVITY — interactions `spikestack3` (analyse, 0 run)

`pipecache` pré-crée les pipelines persistés au chargement (`pipecache_disk_precreate_at_load`, `wgpu_backend.cpp:1771`) via `pipeline_for` inchangé : en jeu, memo/`g.pipelines.find` (l.1972) hit, plus de `CreateRenderPipeline` (~139 ms) en partie. Δdraw −1,48 ms (`record` 104 %, `RECORD-DELTA`), Δgap −1,83 ms. Rare et massif, non par-draw.

`mirror-lite` allège le draw courant : clé BG hachée+memo (`bg_cache_find`, l.221), `_STAGEU` sans zero-fill (flush 4,27→2,52 µs/draw, stageu-lite déjà inclus), sondes gatées. Δ −4,6 µs/draw, Δdraw −4,37 ms. Aucun lot ne touche `PipeKey`/`g.pipelines`.

Recouvrement attendu : nul. Même phase `record`, sous-coûts disjoints — créations vs clé/stageu/bind par draw. Correction de métrique : −1,83 est un Δgap, −4,37 un Δdraw. Pile attendue : Δdraw ≈ −5,9 ms (−5…−6,5), Δgap ≈ −6,3 ms. Sous-additivité >20 % improbable hors bruit.

Protocole : ABBA pile vs base, fenêtre `ly-`, charge appariée, `xbox-record-delta.py`. Comparer Δdraw pile à la somme des solos (−5,85 ms) ; écart >20 % → interaction documentée par phase. Garde-fous : `pipecache: loaded>0` (boots B), `hash_hit_pct` ≈99 %.

| Levier | Δdraw solo | Pile |
|---|---:|---|
| `pipecache` | −1,48 ms | intacte |
| `mirror-lite` | −4,37 ms | intacte |
| Pile | −5,85 ms | −5…−6,5 ms |

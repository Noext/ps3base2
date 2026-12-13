# STAGEU-OVERLAP — `stageu-lite` ⊂ `mirror-lite` (aucun run)

Base commune `76ae9448`. `mirror-lite` `bdc566d7` (`9221d290`) et
`stageu-lite` `1a7e9b80`+`adf7a413` (`192f9b8a`) partagent la même
implémentation `_STAGEU`, identique au caractère près (nom de switch et
compteurs `sul_*` exclus) : tampon manuel sans zero-fill, double voie
avec repli, `ring_reserve(size,0)`, binding exact (`e732ac37`).

Seule divergence : la clé de cache. `stageu-lite` ajoute les 4 tailles au
`string/map` historique ; `mirror-lite` ne le fait que sous `_BGKEY`
(défaut mesuré : 99 % de hits). Équivalent au défaut près ; `_BGKEY=0`
serait faux. Aucun mécanisme propre à `stageu-lite`.

Logs `fair-session-mirror-lite-hist-0452` (`stageu_us` = flush seul,
≥800 draws/img) : A 4,27 µs/draw → B 2,52, Δ −1,75 µs/draw, dans le
−4,6 µs/draw total. **Ne pas ajouter `stageu-lite` à la pile.** Reste,
si attribution : ablation `_STAGEU` seul. Aucune preuve pixel ici.

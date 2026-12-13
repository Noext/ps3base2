# MIRROR-ISOLATION-TOOL — ablation H0→H4 mirror-lite

`scripts/xbox-mirror-isolation.py MANCHE... [--json]` (ou `--combo BITS=PATH`,
session `H0..H4`) : lit les lignes `mirrorlite:`, µs/draw incrémental par
fenêtre de 5000 draws (même reconstruction que `xbox-mirror-verify.py`), Δ vs
tout OFF (`0000`), contribution de chaque lot `_BGKEY/_BE/_STAGEU/_PROBES`
(pas additif H0→H4, IC95 bootstrap blocs), cohérence compteurs :
`hash_hit_pct`/`memo_hits` (`_BGKEY`), `candidates/draws` (`_PROBES`),
`memo_hits` témoin (`_BE`), résiduel (`_STAGEU`). Σ contributions vs total
H0→H4 ; alone/drop-one divergents = interaction signalée. Verdict par lot :
`transfère` / `partiel` / `nul` / `n/a` — compteurs absents : `n/a`, jamais
estimé. Exits : 0 cohérent, 3 partiel/interaction, 2 `n/a`.
Tests : `test_xbox_mirror_isolation.py`.

# PIPELINE-TIMING — quand les pipelines se créent en marche (analyse, aucun run)

Corpus `SPIKE-MARGIN` (`aaeb0550`) : 9 `ps3base.log`
`xbox-proof/sessions/**`, `t_inj` = dernière ligne `vpad file: ly- at …`,
marche `ly-→fin` (572 s). Seuil `SLOWCREATE` = 40 ms (code,
`wgpu_backend.cpp:931`), compteur `pipelines (created)` échantillonné ~0,18 s.

| Événement | t depuis `t_inj` | Durée | Spike ≥50 ms associé |
|---|---|---|---|
| `SLOWCREATE` en marche | **0/153** (tous ≤46 s avant `t_inj`) | pipeline méd. 139 ms, max 754 ms (boot) | — |
| `shader dumped` en marche | **76**, 1er à +1,7…+2,6 s/fichier | non mesurée (sous `SLOWCREATE`) | 76/76 (±1,5 s) |
| Sauts `created` en marche | **133** sauts, +189 pipelines (6–11/fichier en fenêtre `+5,2…+62,2 s`) | non mesurée | 132/133 (±1,5 s) |
| Rafale `dumped`+sauts | +1,7…+4,6 s : 52/76 dumps, 64/133 sauts | non mesurée | oui |
| Queue |
…[contenu tronqué 890 chars]
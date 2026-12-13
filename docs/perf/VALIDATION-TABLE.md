# VALIDATION-TABLE — application du protocole aux runs déjà mesurés

Critère (`VALIDATION-PROTOCOL`) : `≥60/min == 0`, `≥50/min < 5`, `p50 ≤ 39 ms`,
bande rouge < 500 px — sur la variante **et** la base, capture de fin de run.

| run | p50 (ms) | ≥50/min | ≥60/min | bande (px) | VALIDÉ | raison (3 mots) |
|---|---:|---:|---:|---:|---|---|
| `hostprio-3000` | 37,5 | 13,7 | 5,3 | 21 564 | **non** | pics + bande |
| `ppureg2-2400` | 38,7 | 22,7 | 9,3 | 22 032 | **non** | pics + bande |
| base `lwmux-wake1` | 42,6 | 48 | 11 | 21 924\* | **non** | aucun critère |
| `opt3b-2200` | 39,1 | 21 | 11 | — | **non** | p50 et capture |

\* Le tableau du superviseur portait « — ». Une capture locale
`lwmux-wake1-shot10.png` (provenance non consignée dans `BILAN-13DEC`) mesure
21 924 px, non vide ; ce n'est pas l'artefact forge du run. Absente ou non, le
run reste KO sur p50 et les deux taux.

**Lecture.** Aucun run ne passe : les quatre sont KO sur les pics (et la bande
pour trois). `hostprio-3000` et `ppureg2-2400` tiennent p50 ≤ 39 ms ;
`opt3b-2200` le dépasse de 0,1 ms (39,1) et n'a pas de capture.

## La bande rouge discrimine-t-elle ?

Non, pas en l'état. Les neuf captures réelles 1920×1080 de fin de run
(`hostprio`, `ppureg2`, `lwmux`, `mirror-1034` ×2, `old-frames`, `old-mirror`,
`oldA`, `oldB`) donnent 21 564–22 140 px : la ligne SPIKE est rouge **dès qu'un
intervalle > 50 ms a eu lieu une fois dans le run**, et `g_spike` n'est jamais
remis à vide (`overlay.cpp`). Les 468 px d'écart entre `hostprio` (21 564) et
`ppureg2` (22 032) sont la longueur du texte, pas la gravité des pics.

Il n'existe **aucune capture réelle sans pic** : les images à 0 px sont soit
sans panneau (écran noir/jaune, RDR), soit de niveau < 3 (`ringfix`), soit le
PNG synthétique du `--selftest`. La doc `XBOX-VERDICT` annonçait « capture sans
ligne SPIKE = 0 px » : c'est le cas synthétique, pas un run.

**Calibration à produire.** Un run de 3 min dont **aucun** intervalle ne dépasse
50 ms depuis la première image (monde déjà chargé, niveau 3) : l'OSD affiche
`SPIKE: NONE YET` en blanc et la bande doit mesurer 0 px. Si un tel run est
impossible sur `gta_walk`, remplacer le critère par un comptage sur le log
(`≥50/min`) et retirer la bande du verdict.

# SMALL-LEVERS-DECISION — `winlite` / `residprobes`

Docs-only, aucun run. Gains estimés (`UNEXPLORED-RECORD`) : `winlite`
0,3–0,9 ms (ON par défaut, kill-switch `PS3BASE_WINLITE=0`),
`residprobes` 0,15–0,3 ms (sondes OFF par défaut,
`PS3BASE_RESID_PROBES=1` restaure l'historique).

**Coût.** Tout levier <2 ms exige un fair-ABBA de 960 s. À 1–2
créneaux/h, les deux leviers = 2 sessions ≈ 1–2 h de créneaux pour
0,45–1,2 ms cumulés (avant chevauchement dans `record`). Même prix :
`frustumcull` (1–2 ms nets, décisif pour les 9–16 ms du jalon) ou la
validation de la pile `spikestack3` (−6,3 ms prouvés). Priorité : pile
puis `frustumcull` ; `MICRO-STACK` compte déjà 0 pour les deux.

**`residprobes` : jamais par défaut.** Sondes OFF = ligne `drawprof2
before/mirror` absente (accumulateur à 0, jamais émise). C'est la série
qui a prouvé `mirror-lite` (−4,5 ms, même session) et qui nourrit
`xbox-record-delta` ; `counters:` survit, l'attribution before/mirror
non. Session dédiée seulement ; écarté de la production.

**`winlite` : après `frustumcull`, si créneau libre.** Risque pixel
réel — le motif a magentaïsé en 0.8.207 (corrigé au bloc, non prouvé en
session). 0,3–0,9 ms ne justifie pas de devancer `frustumcull` ; exiger
pile validée qui tourne + preuve pixel ≥200 paires.

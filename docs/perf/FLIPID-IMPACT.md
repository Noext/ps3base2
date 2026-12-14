# FLIPID — gravité mesurée avant correction

**Verdict : latent, pas actif. Cosmétique sur GTA ; grave pour un titre qui
flippe sans mot `GCM_QUEUE`.**

Sur 7 runs pré-correctif (~207 000 flips), `presentdiag` (1 relevé/s) montre
les **deux** surfaces présentées, 0x6c0000 et 0xa44000, à parts égales. Écart
0x384000 (1280x720x4), la paire du jeu : une trame sur deux n'était pas perdue.

La preuve « buffer 0 » du journal est un artefact : `rsx: flip` n'imprime que
si `flips % 60 == 1`. Soixante est pair, donc on ne lit qu'une parité — et un
seul buffer. Toutes les lignes relevées sont impaires.

Débit : 24,4 à 29,9 flips/s, comme l'OSD ; l'OSD compte les flips, pas les
images distinctes, il ne verrait pas une trame en retard.

Risque résiduel : l'id venait de `head+0x14`, que seul `GCM_QUEUE` (0xE944)
remplit. Sans lui, repli silencieux sur 0 — et le journal dirait toujours
« buffer 0 ».

**Contrôle capture :** deux captures consécutives (cadence trame, pas 30 s)
identiques au pixel = figée, bug grave ; différentes = saine. Journal :
`presentdiag: match off=` doit citer les deux offsets.

| run | durée | flips | lignes « flip » | parité | 0x6c0000 | 0xa44000 |
|---|---|---|---|---|---|---|
| 1797196032… | 401 s | 10021 | 168 | impaires | 201 | 180 |
| 1797199095… | 401 s | 9781 | 164 | impaires | 176 | 203 |
| 1797215599… | 400 s | 10141 | 170 | impaires | 213 | 167 |
| 1797215185… | 243 s | 7261 | 122 | impaires | 133 | 97 |
| 1797215598… | 400 s | 10681 | 179 | impaires | 191 | 189 |
| 1797213371… | 381 s | 9601 | 161 | impaires | 173 | 187 |
| 1797213414… | 400 s | 11461 | 192 | impaires | 162 | 219 |

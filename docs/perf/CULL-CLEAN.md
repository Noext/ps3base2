# CULL-CLEAN — cull 25 % sans instrumentation (HORS FIDÉLITÉ)

Build `stackop` exact (`76ae9448` + `-O3` + ppureg `a24b18c2` + code PPU
régénéré) plus `PS3BASE_CULL_FRACTION` cuit à **25**. Par rapport à
`gta-2118a1502fdd` il a **en moins** `hist-portable` (`frametimeline.cpp`,
`sessionframes`) et la ligne `cull:` par image. À la place : un compteur
agrégé toutes les 5 s (`cull 5s: images=N skipped=…`), soit ~1 ligne/5 s au
lieu de 25/s. Le seul écart restant avec `stackop` est donc le culling.

**Protocole** : 3 runs `cull` (bande 712–862) + 3 runs `stackop`
(bande 950–1150), entrelacés, `xbox-abab.py`, p50 par bande.

**Lecture** : si ce build est **plus rapide** que `stackop`, l'expérience
précédente était un artefact d'instrumentation ; s'il est **encore plus
lent**, le culling lui-même nuit et le modèle est réfuté.

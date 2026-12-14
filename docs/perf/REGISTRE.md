# REGISTRE — leviers, 14/12

> **Corrigé le 14/12 — voir `CANON.md`.** La référence « 40,1 ms » ci-dessous est le **p50 bande** (brut 41,4) ; ne pas la citer comme p50 brut.

`scripts/xbox-verdict.py`, commit `a9c133c5` : `gta_walk`, 180 s, bande
`draws/image` 950–1 150 **par image**, rétention ≥ 20 %, 1 run/build-id.
Référence vanilla `76ae9448` : **p50 bande 40,1 ms** (p50 brut 41,4), 28,9 / 7,1 par minute. Pics lus sur
le run complet (1–10 événements en bande). Image identique **prouvée** seulement
par sha256 (`drawfast`, `ffifast`, `SSBO2`) ou octets (`memmove`, `ringfast`). 40 builds,
31 leviers, 8 sans run.

**Fin de nuit 14/12 (03 h).** `SSBO2` est sain : p50 **40,9 brut / 39,8 en bande**,
**20,2 µs/draw**, identique à la base — alors que les appels par draw passent de
**5,013 à 3,016 sans aucun effet**. `ringmap` est rejeté (`NAVIGATION_KO`, 5 245
erreurs wgpu). `cull 25 %` est rejeté : **+3,9 ms** contre `stackop`. **Le coût par
draw est interne au backend, pas dans nos appels FFI** ; `F = 0,9 ms + 0,99 ×
sommeils/trame` (quantum 1 000 µs) décrivait la médiane **et** les pics — c'était
une tautologie, réfutée depuis par `fifofast` et `fifoevent`.

**Derniers runs 14/12 (04 h).** Les deux bras FIFO armables sont mesurés et
**tombés** (le troisième, `fifospin`, ne l'est pas).
`fifofast` (`gta-7a675f445a89`, quantum 200 µs, ligne `rsx: fifo: idle_us=200`
présente) est **nul** : famine **9,0 ms contre 6,1** pour `stackop`, sommeils
**185 → 998/s**, queue en bande 4,3/1,7 — dans la distribution de `stackop`
(4,5/2,2). `fifoevent` (`gta-a52f2ba08c6b`, futex après `mprotect`) est **pire** :
p50 bande **38,4**, ≥ 50 ms **54,6/min**, ≥ 60 ms **6,9/min**. **`F` était une
tautologie : les sommeils mesurent l'attente, ils ne la causent pas — le FIFO
attend parce que le PPU produit en retard.** `chunk200` est un **faux gain**
(brut 34,2 mais 856 draws/image ; bande 37,1 = +0,5 contre `stackop`).
`bindless3b` **échoue** : `Binding index 40 is greater than the maximum number 40`.

## Tableau 1 — les 34 builds `done`, par heure

| seq | build-id | md5 | contenu | p50 | %img | p50 bande | ≥50/≥60 | ms/400 | statut |
|---:|---|---|---|---:|---:|---:|---:|---:|---|
| 194 | `runframes-1215` | bde6f8827dc4 | série par image propre au run | 41,2 | 51,3 | 39,8 | 24,0/9,3 | 7,8 | réutilisable |
| 196 | `frames-hist-vb2-0838` | bcd3b1aec8c8 | base `gta_walk`, prototype vb2 | 41,6 | 33,3 | 39,9 | 81,7/14,3 | 8,1 | réutilisable |
| 198 | `runframes-1310` | 3336baa84ab7 | série par image active par défaut | 43,7 | 42,0 | 41,3 | 56,0/11,0 | 7,6 | réutilisable |
| 210 | `methodprof-1325` | f93e81a2acf7 | profilage des méthodes FIFO | 41,0 | 50,4 | 39,8 | 54,7/16,3 | 8,2 | réutilisable |
| 211 | `pipewarm-1320` | 3f67e5ec3429 | pré-création des pipelines hors FIFO | 41,9 | 19,2 | 38,7 | 37,3/15,3 | 7,5 | non interprétable |
| 214 | `stallprobe2-1530` | 9dda5a84d0f3 | sonde des spikes > 50 ms | 43,4 | 40,5 | 41,2 | 70,3/15,3 | 7,8 | réutilisable |
| 218 | `stallprobe2b-170` | e4d2bb86772f | CPU réel par thread et par image | 43,4 | 36,0 | 41,0 | 73,7/13,0 | 7,8 | réutilisable |
| 223 | `fps30-1740` | db460af9ca6f | limiteur 30 fps (garde non posée) | 43,0 | 44,4 | 40,2 | 232,0/26,3 | 7,3 | mesuré (inerte) |
| 225 | `lwmux-wake1-1800` | 161c799cede7 | `release` réveille l'élu | 42,4 | 41,7 | 40,1 | 47,0/11,0 | 8,0 | réutilisable |
| 234 | `ppuprof-1900` | 2901ab5a9449 | profil 1 ms MainThread | 47,0 | 21,3 | 41,3 | 359,1/24,3 | 7,7 | non interprétable |
| 239 | `schedfix-1930` | b2ce8388572f | MainThread c0@3, FIFO c1@5 réappliqués | 43,6 | 27,9 | 40,8 | 215,4/99,7 | 7,7 | mesuré (négatif) |
| 241 | `ppuprof-1901` | 54dea87323fc | sampler MainThread, top30 nommé | 46,2 | 45,7 | 44,3 | 210,0/15,7 | 8,0 | non interprétable |
| 245 | `opt3-2100` | e55c43246931 | `-O3` runtime + PPU, session 1 | 40,7 | 66,9 | 40,0 | 19,0/9,3 | 7,9 | mesuré |
| 247 | `ppuprof-1902` | 35d1f05ab990 | sampler strictement MainThread | 45,7 | 32,7 | 43,0 | 213,0/14,3 | 7,8 | non interprétable |
| 259 | `opt3b-2200` | 61564186d1f1 | `-O3`, session 2, build-id neuf | 39,2 | 54,5 | 37,7 | 22,3/11,3 | 7,75 | mesuré |
| 266 | `storefast2-2045` | 9b932bae69d1 | store_range rapide + CAS (gel corrigé) | 49,9 | 35,7 | 46,8 | 587,7/41,0 | 8,6 | mesuré (négatif) |
| 269 | `ppureg2-2400` | 13fa13365c32 | GPR en variables locales | 38,7 | 71,7 | 37,9 | 22,7/9,3 | 8,4 | mesuré |
| 282 | `frameprobe-2900` | f614f23ab680 | phases par image ≥ 50 ms (sonde) | 42,0 | 33,6 | 39,9 | 169,0/90,0 | 7,3 | non interprétable |
| 288 | `hostprio-3000` | 51280ba27c00 | prio hôte HIGHEST, 24 threads | 37,5 | 37,0 | 38,8 | 13,7/5,3 | 11,1 | mesuré |
| 296 | `gta-523aa5cf79d6` | 67d620652700 | priorité hôte seule (#271) | 47,1 | 5,9 | 41,4 | 312,7/17,3 | 7,3 | non interprétable |
| 297 | `gta-37655d71d5e4` | 8c9717fd327e | priorité hôte + `-O3` (2 changements) | 40,5 | 48,2 | 38,8 | 26,0/9,0 | 7,7 | non interprétable |
| 302 | `gta-76ae94483762` | 340b677fdda4 | **base vanilla, référence** | 41,4 | 49,2 | 40,1 | 28,9/7,1 | 8,0 | réutilisable |
| 303 | `gta-ea91273a5e32` | 995096bef26a | audio coupé (`audiooff`) | 40,6 | 68,2 | 39,7 | 29,3/6,0 | 8,6 | non fidèle |
| 308 | `gta-047ee618a52d` | a487a4a2f48f | `audiofast` (groupage, 23 écritures/s) | 43,0 | 53,1 | 41,4 | 49,0/14,7 | 8,2 | mesuré |
| 309 | `gta-1f2a1d7bde4b` | ee99301e2734 | `audioprio` (thread audio BELOW_NORMAL) | 43,3 | 35,1 | 40,6 | 84,0/12,0 | 7,8 | mesuré |
| 310 | `stackop-2600` | c931f57307cd | **`-O3` + GPR (pile)** | 38,3 | 47,1 | **36,6** | 19,0/10,0 | 7,5 | mesuré |
| 313 | `ppuprof-1903` | ca89c8afe03a | profil 1 ms, top30 | 39,3 | 57,8 | 39,8 | 17,3/9,7 | 9,3 | mesuré (sonde) |
| 316 | `gta-f8838a4ea608` | 1bfd6f679da2 | `audiofast2` (47 écritures/s, avance 21 ms) | 42,1 | 40,7 | 40,3 | 152,7/89,7 | 7,5 | mesuré (négatif) |
| 318 | `gta-5f88d226c0ad` | 064fe4d34a71 | `drawfast` (1 submit/image) | 42,6 | 28,5 | 40,7 | 29,3/5,0 | 8,0 | mesuré |
| 321 | `gta-ff21b89e533a` | 0c46de69b9eb | `ffifast` (4,14 → 3,14 FFI/draw) | 44,9 | 19,6 | 38,4 | 286,0/25,3 | 7,3 | non interprétable |
| 323 | `gta-d2bac1f32b5f` | ffc67969eb66 | base A, chevauchée par deux `lego` | 43,7 | 34,3 | 39,5 | 380,5/249,4 | 7,2 | non interprétable |
| 324 | `gta-f882bc03603b` | ccdee11a6f34 | base B (contenu 1 460 draws/image) | 48,9 | 11,4 | 42,2 | 520,8/56,0 | 7,0 | non interprétable |
| 327 | `gta-40f2084188d6` | 7ff37301fc8b | `stackop` réplique 1 (commit vide) | 43,4 | 19,8 | 38,3 | 123,3/13,3 | 7,1 | non interprétable |
| 329 | `gta-2dc2ca3fef68` | 16203588bcd5 | `memmove` HLE de `0x00643824` | 42,0 | 35,0 | 39,5 | 52,3/8,3 | 7,9 | mesuré |

## Tableau 1 bis — builds mesurés de fin de nuit

| run | build-id | md5 | contenu | p50 brut | p50 bande | ≥50/≥60 | µs/draw | statut |
|---|---|---|---:|---:|---:|---:|---:|---|
| `run-1797213371091717808` | `gta-fee718836a35` | 8c8695251c94 | `SSBO2` : blocs dans le flux du ring, 1 `QueueWriteBuffer`/image | 40,9 | **39,8** | 16,7/7,0 (bande 4,9/1,2) | **20,2** | **mesuré, sain, nul** |
| `run-1797212336472005732` | `gta-32b4cd731ec9` | a2bdb4106eff | `ringmap` : ring mappé écrit pendant son usage GPU | — | — | — | — | **rejeté** : `NAVIGATION_KO`, 5 245 erreurs de validation wgpu, vblank max 2 368 ms, arrêt à 1 021 flips |
| #342 `run-1797209352173669904` | `gta-2118a1502fdd` | 5558f7af | `cull 25 %` aval (renderer), bande 712–862 | n.d. | 41,4 | 31,6 excès | — | **rejeté** : +3,9 ms, famine +7,1 ms |
| `run-1797215598846294149` | `gta-7a675f445a89` | 02e6844e | `fifofast` : quantum FIFO **200 µs** cuit, `idle_us=200` au démarrage | n.d. | 37,3 | 4,3 / 1,7 (bande) | — | **mesuré, nul** : famine **9,0** contre 6,1, sommeils **185 → 998/s**, queue dans celle de `stackop` (4,5 / 2,2) |
| `run-1797215599324947854` | `gta-a52f2ba08c6b` | 0f148e59a315 | `fifoevent` : réveil sur futex après `mprotect` | 40,1 | **38,4** | **54,6 / 6,9** (bande ; brut 86,7 / 29,3) | — | **mesuré, pire** : le double de la base sur ≥ 50 ms ; mécanisme audité sûr mais deux `mprotect` + défaut de page par transition |
| #348 `run-1797213414326447889` | `gta-cf17638d7ce6` | n.d. | `chunk200` : découpe en chunks de 200 draws | **34,2** | 37,1 | — | — | **faux gain** : 856 draws/image contre 1 100 (−12 %), +0,5 contre `stackop` en bande ; OSD 30 fps |


`SSBO2` : `write_bytes` 15,2 ≤ 29,95 Mo, `ssbo_rewrite_after_record=0`, sha256
identiques (PPM, octets, flux). Le passage **5,013 → 3,016 appels/draw** ne
change pas les 20,2 µs/draw : **le nombre d'appels FFI ne prédit pas le coût**.

## Tableau 2 — les 31 leviers, groupés

| levier | build (seq) | n | p50 bande | Δ / 40,1 | queue ≥50/≥60 | ms/400 | fidélité | confiance |
|---|---|---:|---:|---:|---|---:|---|---|
| `-O3` | `opt3` (245), `opt3b` (259) | 2 | 40,0 / 37,7 | −0,1 / −2,4 | 19–22 / 9–11 | 7,9 / 7,8 | non prouvée | indicatif |
| GPR | `ppureg2` (269) | 1 | 37,9 | −2,2 | 22,7 / 9,3 | 8,4 | non prouvée (0 trap) | indicatif |
| `stackop` | `stackop-2600` (310), repl1 (327) | 2 | **36,6** / 38,3 ‡ | **−3,5** | 19,0 / 10,0 | 7,5 | non prouvée, `.text` répliques identique | indicatif |
| `memmove` | `2dc2ca3f` (329) | 1 | 39,5 | −0,6 | 52,3 / 8,3 | 7,9 | **prouvée** hors console | nul |
| `ringfast` | — | 0 | — | — | — | — | prouvée hors console (10 000 cas) | non interprétable |
| `drawfast` | `5f88d226` (318) | 1 | 40,7 | +0,6 | 29,3 / 5,0 | 8,0 | **prouvée** (sha256) | nul sur p50, démontré sur la queue |
| `ffifast` | `ff21b89e` (321) | 1 | 38,4 ‡ | −1,7 | 286,0 / 25,3 | 7,3 | **prouvée** (sha256) | non interprétable (19,6 %) |
| `hostprio` | `hostprio-3000` (288), `523aa5cf` (296) | 2 | 38,8 / 41,4 ‡ | −1,3 | 13,7–312,7 / 5,3–17,3 | 11,1 / 7,3 | non prouvée, rendu intact | non interprétable (2 runs opposés) |
| `audiooff` | `ea91273a` (303) | 1 | 39,7 | −0,4 | 29,3 / 6,0 | 8,6 | **modifiée : son coupé** | démontré, non fidèle |
| `audiofast` | `047ee618` (308) | 1 | 41,4 | +1,3 | 49,0 / 14,7 | 8,2 | modifiée (calendrier audio) | nul |
| `audiofast2` | `f8838a4e` (316) | 1 | 40,3 | +0,2 | 152,7 / 89,7 | 7,5 | modifiée (`Pacer` saute des blocs) | démontré négatif |
| `audioprio` | `1f2a1d7b` (309) | 1 | 40,6 | +0,5 | 84,0 / 12,0 | 7,8 | non prouvée, audio intact | nul |
| `mirrorlite` | — | 0 | — | 0 | — | — | non prouvée (verdict à l'œil) | nul |
| `nothrottle` | — | 0 | — | — | — | — | — | non interprétable (aucun run) |
| `waitfast` | — | 0 | — | plafond 1,8 | — | — | image attendue identique | non interprétable (aucun run) |
| `plafond` | = `stackop` (310) | 1 | 36,6 | −3,5 | 19,0 / 10,0 | 7,5 | héritée | démontré |
| `censuson2` | — | 0 | — | — | — | — | — | non interprétable (aucun run) |
| `ppuprof` | 1900/1901/1902/1903 (234/241/247/313) | 4 | 41,3–44,3 | +0,3 à +4,2 | 17–359 / 9,7–24,3 | 7,7–9,3 | non prouvée (sonde) | non interprétable |
| `frameprobe` | `2900` (282) | 1 | 39,9 | −0,2 | 169,0 / 90,0 | 7,3 | non prouvée (sonde) | non interprétable |
| `storefast2` | `2045` (266) | 1 | 46,8 | +6,7 | 587,7 / 41,0 | 8,6 | non prouvée, rendu intact | démontré négatif |
| `schedfix` | `1930` (239) | 1 | 40,8 | +0,7 | 215,4 / 99,7 | 7,7 | non prouvée, rendu intact | démontré négatif |
| `fps30` | `1740` (223) | 1 | 40,2 | +0,1 | 232,0 / 26,3 | 7,3 | inerte (garde non posée) | nul |
| `lwmux` | `wake1` (225) | 1 | 40,1 | 0 | 47,0 / 11,0 | 8,0 | non prouvée, rendu intact | nul |
| `SSBO2` | `fee71883` | 1 | **39,8** | −0,3 | 16,7 / 7,0 (bande 4,9 / 1,2) | **20,2 µs/draw** | **prouvée** (sha256) | nul : 3,016 appels/draw contre 5,013, coût identique |
| `ringmap` | `32b4cd73` | 0 | — | — | — | — | non prouvée (échec) | **rejeté** : `NAVIGATION_KO`, 5 245 erreurs wgpu |
| `cull25` (aval) | `2118a150` (342) | 1 | 41,4 | **+3,9** | 266/1 062 retirés, famine +7,1 | — | non fidèle | **rejeté** : aggrave |
| `chunk200` | `cf17638d` (348) | 1 | 37,1 (brut 34,2) | −3,0 brut / **+0,5 bande** | — | — | rejeu : PPM et flux identiques | **faux gain** : 856 draws/image (−12 %) ; `chunk800` aucun run |
| `bindless3b` | — | 0 | — | — | — | — | preuve mock (900/900 draws) | **échec** : `Binding index 40 is greater than the maximum number 40`, retombée sur un bind group par draw ; paquets de 32 en évaluation |
| `fifofast` (200 µs) | `7a675f44` | 1 | 37,3 | −2,8 | 4,3 / 1,7 | — | quantum cuit, **appliqué** (`idle_us=200`) | **nul** : famine 9,0 contre 6,1, sommeils 185 → 998/s |
| `fifospin` | `d0a2f66a` | 0 | — | préd. −4 | — | — | spin 120 µs + sommeil 200 µs | **en build**, non armable |
| `fifoevent` | `a52f2ba0` | 1 | 38,4 | −1,7 | **54,6 / 6,9** | — | audité sûr (réveil 4–5 µs, 0 perte) | **pire** : queue deux fois la base ; deux `mprotect` + défaut de page par transition |

‡ rétention < 20 % : indicatif.

**Le coût par draw est interne au backend, pas dans nos appels.** `SSBO2`
(3,016 appels/draw) rend exactement le coût de la base (5,013) : 20,2 µs/draw.
`ffifast` (4,14 → 3,14) n'avait rien donné non plus. Le seul coût d'appel
jamais observé, `SSBO` #339 à 158 µs/draw, venait d'une **seconde écriture par
draw** (bug de fenêtre d'arène), pas du nombre d'appels ; corrigé, il disparaît.

**Cull fermé.** Aval : +3,9 ms, 266 draws retirés sur 1 062, mais le PPU émet
toujours 1 060 et le renderer n'en consomme que 790 — la famine monte de 7,1 ms
et la trame avec. Côté invité : **impossible**, 0 import `cellGcmSetDraw*` sur
116, libgcm inliné, l'invité écrit l'anneau lui-même.

**`F` n'est pas un plancher, c'est une identité.** `F = 0,9 ms + 0,99 ×
sommeils/trame` (r = 1,00, 302 fenêtres), quantum `GOWA_FIFO_IDLE_US = 1 000 µs` :
les trames ≥ 60 ms portent **30–39 ms de famine ≈ 36 sommeils**. La régression est
**tautologique** — elle relie des sommeils à une attente qui *est* faite de
sommeils — et sa conséquence est testée, deux fois : `fifofast` (200 µs) monte la
famine à **9,0** et les sommeils de **185 à 998/s** sans bouger la queue ;
`fifoevent` réveille en 4–5 µs et **aggrave la queue** (54,6 ≥ 50/min contre 4,5).
**Le FIFO attend parce que le PPU produit en retard** ; le sommeil n'est pas le
levier.

**Meilleur fidèle :** `stackop` 36,6 ms, sur 2 runs (36,6 / 38,3).
**Épuisé :** la voie instruction, 3,5 ms pris sur 4,6 ; la voie appels/copies, nulle (`SSBO2`).
**Ouvert :** rien sur le sommeil FIFO — `fifofast` et `fifoevent` sont mesurés,
nul et pire ; `fifospin` n'est pas armable et ne vise que la même mécanique.
Reste ouvert : le pipeline à deux trames (recouvrement), ou la cible.
**Hors d'atteinte par les draws :** −5,8 à −11,4 ms pour le critère (< 5 ≥ 50/min) ;
le cull est mort des deux côtés (aval +3,9 ms, invité impossible).

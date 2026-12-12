# Xbox — où partent les 44 ms d'une image de GTA

Source : journaux console `run2-ref/ps3base.log` (référence `c36ba73b`) et
`run-base76/ps3base.log` (combinaison), fenêtre de marche de 60 s
(112,8–169,8 s pour la référence, 86,5–148,5 s pour base76). Chiffres vérifiés
ligne à ligne (horodatages cités dans l'audit) ; aucune optimisation n'est
proposée ici, seul le découpage mesuré.

> **Correctif mesure `before` — voir `BEFORE-BREAKDOWN.md` (commit
> `49927c2f`).** `before` n'est pas mesuré dans le backend wgpu mais dans
> `rsx_renderer.cpp::draw()` (`_rd_t0` l.3543 → `_rd_t1` l.4928). Répartition
> référence : textures+ubo 3,80 µs/draw dont `bind_texture` ×16 = **3,19**,
> vertices **1,73**, Σ p0..p5 = 6,21. Les « 6 » / « 9 µs/draw » des tableaux
> ci-dessous sont les lectures cumulées tronquées `[6,7)` / `[9,10)` depuis
> draw 0 (warmup inclus), pas des mesures exactes ; en régime, Σ passe de
> 6,21 (réf.) à 7,71 (base76), soit +1,50. **La cible du `before` est le bind
> de textures (3,19), pas `vtxcache`** (timers mesurés : copy 0,88, decode
> 0,03, hash 0,000 µs/draw — inférieurs au +1,65 de vertices ; `find`/LRU non
> timer, attribution non prouvée).

## Référence `c36ba73b` — 26,37 fps, 37,9 ms/image

| étage | mesure | part |
|---|---|---|
| Thread RSX **occupé** (FIFO busy 79,7 %, médiane fenêtre n=11) | **30,2 ms** | 80 % |
| dont `draw()` complet | **23,7 ms** médian (moy. 23,6 ; 20,9–25,7, n=25) | 61 % |
| dont `before mirror` | 6 µs/draw × ~1 041 (moy. slowframe) = **6,2 ms** | 16 % |
| dont **mirror wgpu** | 16–18 µs/draw, méd. 17 (réf) × ~1 041 = **16,7–18,7 ms** | **44–49 %** |
| dont autres traitements RSX | ~6,5 ms (30,2 − 23,7) | 17 % |
| Thread RSX **inactif** (idle 20,3 %) | **7,7 ms** (attente de travail/flip) | 20 % |
| présentation / fence / submit | **0,00 ms** (`renderer per frame`, `present 0.0`, `fence 0.0`) | 0 % |
| vblank | 2,17–2,54 vblanks/flip, 16,68 ms | flip quantifié |

Les `slowframe` (29 dans la fenêtre) ont un gap médian de 53,7 ms, un `draw`
médian de 23,6 ms et 938 à 1 161 draws — **médiane slowframe 1 035** (moyenne
agrégée sur la fenêtre : **1 080 draws/frame**). Le mirror est à
**16–18 µs/draw, méd. 17 (réf)** (`drawprof2`, n=1 302).

**Quantification par vblanks.** La référence tient le palier **2 vblanks** :
92 % des fenêtres de 5 s à <2,5 vb (11/12), p50 ≈38,2 ms, coût par draw
22,7 µs (moyennes). Le palier passe à 3 vblanks (49,2 ms) dès que `draw` dépasse
**~26,5 ms**.

## `base76` — 22,5 fps, 44,4 ms/image

| étage | mesure |
|---|---|
| Thread RSX `draw()` | **26,2 ms** médian (20,8–35,0) |
| `before mirror` | **9 µs/draw** (+3 µs vs référence) |
| mirror | **14–19 µs/draw, méd. 16 (base76)** |
| draws/frame | 883–1 560 ; médiane slowframe **1 498**, moyenne agrégée **1 207** |
| FIFO busy | 71 % |
| slowframes (fenêtre) | **244** lignes, gap >50 ms : 241 (réf. 29 ; max 197,9 ms) |
| fenêtres 5 s <2,5 vb / ≥2,5 vb | **31 / 69 %** (réf. 92 / 8) |
| coût par draw | 22,2 µs (réf. 22,7 : identique) |

Le mirror Xbox n'a pas bougé (16–18 méd. 17 (réf) ; 14–19 méd. 16 (base76)) et le coût par draw est identique
(22,2 vs 22,7 µs) ; ce sont **les draws/frame (moyenne agrégée 1 080 → 1 207, +12 % ; médiane slowframe 1 035 → 1 498)** qui
portent le `draw` de 23,7 à 26,2 ms et font franchir la falaise des 26,5 ms :
69 % des fenêtres de 5 s sont ≥2,5 vb. Décomposition de l'écart de 6,5 ms (37,9 → 44,4 ms) :
**+2,5 ms de draw sur les médianes (39 %) + 4,0 ms de vblank (61 %)** — sur les moyennes (23,6→26,9 ms) : +3,3 ms de draw. Le gain VM
(present/submit 10–19 → 0,25 µs) ne se transpose pas : sur Xbox `present`
valait déjà 0,00 ms.

## Chemin critique et cible

**Chemin critique : thread RSX/mirror 16 µs/draw (44 %) ; cible draw ≤10,3 ms pour 1 vblank / <26,5 ms pour 2 vblanks.**

1. **Chemin critique : thread RSX, occupé 30,2 ms sur 37,9 (80 %)** ; à
   l'intérieur, **le mirror wgpu pèse 16,7–18,7 ms (44–49 %)**, le `before mirror`
   6,2 ms (16 %), les autres traitements RSX ~6,5 ms (17 %) ; le thread est
   inactif 7,7 ms (20 %) en attente de travail/flip.
2. La trame est donc **renderer-bound**, pas limitée par le PPU/SPU : le guest
   tourne en parallèle et le RSX attend 7,7 ms. Le flip est quantifié par le
   vblank (médiane 2,29 × 16,68 ms ≈ 38,2 ms ; 37,9 ms par le compteur flip).
3. **Prochaine cible** : les 16 µs/draw du mirror sur Xbox (appels wgpu/D3D12
   par draw), et le `before mirror` qui a regressé de 3 µs/draw ; pas le
   submit/present.

**Modèle et marge.** Le temps de trame suit
`frame = ceil((draw + 6,3) / 16,68) × 16,68` (MAE 0,38 vblank sur 64 fenêtres).
Le seuil 2→3 vblanks est à **26,5–27,0 ms de draw** : la référence a 3,4 ms de
marge, `base76` seulement 0,8 ms (69 % de ses fenêtres ≥ 2,5 vb). Pour sécuriser
30 fps il faut `draw < 26,5 ms` ; pour atteindre 60 fps (1 vblank) il faut
`draw ≤ 10,3 ms`, soit **−13,3 ms sur la référence et −15,9 ms sur base76
(−60 %)**. Le gain à viser est de cet ordre, pas de 3 ms : le mirror (16,7 ms à
lui seul) est la cible.

## PPU, SPU et composition du mirror — ce que les journaux donnent

**Attentes PPU (mesurées).** `lv2: usleep caller` est échantillonné 1/500 ; en
multipliant par 500, le site **`0x57268` (RenderQueue) = 723 appels × 500 ×
130 µs ≈ 47,0 s sur 57 s de marche (82 %)**, et `base76` 814 × 500 × 130 ≈
52,9 s sur 62 s (85 %). L'audio `0x103c8` dort en pacing (95 % estimé par échantillonnage log sur la réf. ; 80,8 % mesuré dans `critpath.bin` sonde) ;
les autres sites (stream, main, term) sont < 3 %. **Le PPU passe l'essentiel de
la marche à attendre la RenderQueue, pas à calculer** : c'est le RSX qui est le
chemin critique, pas le PPU.

**SPU.** Aucune ligne SPU dans les journaux (pas de thread SPU instrumenté) ;
il n'est pas sur le chemin critique puisque le PPU attend le RSX et que le RSX
est occupé 80 %.

**Composition du mirror.** Les journaux n'ont pas les compteurs par appel :
`bind_for detail`, `bind cost`, `appels/trame` et `drawprof` sont à zéro car
`PS3BASE_LEDGER_PROBE`/`PS3BASE_CALL_COUNTERS` ne sont pas armés. Il suffit de
déposer un fichier vide `LocalState\ledger` pour que `uwp_entry` pose
`PS3BASE_LEDGER_PROBE=1` et logge `set_bind`, `set_vb`, `set_ib`, `set_pipe`,
`draw_indexed`, `bind cost` et les 5 tranches `drawprof` — c'est fait dans la
session sonde (avec la sonde `critpath`), puis `c36ba73b` est restaurée.

**Régression `before mirror` de `base76`.** Les phases internes du renderer
donnent `vertices` 1,87 → 3,97 ms/trame (**+1,5–2,3 µs/draw**) et le hit
`vtxcache` paie 2 `unordered_map::find` + `std::list` erase/push + memcpy
(médiane fenêtre ≈3 972 hits/trame), alors que le mirror est inchangé (14–19 µs/draw, méd. 16,
contre 16–18, méd. 17 en référence). Le test discriminant sous Linux
(`PS3BASE_VTXCACHE=0` vs actif) est **non concluant** : valeurs absolues
70–94 µs (pacing et charge différents, 561 vs 753 échantillons), il ne ramène
pas `before` à 6 µs. L'attribution reste donc probable mais **non prouvée** ;
elle ne change pas le chemin critique (le mirror).

> **Mise à jour `BEFORE-BREAKDOWN.md` (`49927c2f`) :** `before` = intervalle
> `rsx_renderer` `_rd_t0` (:3543) → `_rd_t1` (:4928), pas du backend. Réf. :
> bind textures **3,19** µs/draw (textures+ubo 3,80), vertices **1,73**,
> Σ p0..p5 = 6,21 ; base76 : 3,07 / 3,38, Σ = 7,71 (+1,50, dont vertices
> +1,65). Timers `vtxcache` : copy 0,88, decode 0,03, hash 0,000 µs/draw
> (`L21575`) — sous le +1,65 ; `find`/LRU non timer. Lire « attribution non
> prouvée » au sens : aucun poste timer ne porte le +1,50 à lui seul. La
> cible corrective est d'abord le bind de textures de la réf. (3,19).

### Sonde critpath (session unique)

Session mesurée le 12/12 (13:10–13:13), DLL `probe-critpath-ledger` (md5
`b03b49c68b…`), monde atteint (1,125 M draws, 2 761 flips), 62 s de marche
`ly-@0.20:62`, 0 crash ; `c36ba73b` restaurée et md5 relu
(`c36ba73bee…`, 69 076 418 o) après la session.

**Ce que contient réellement `critpath.bin` (18 281 260 o) :** 373 225
événements annoncés (373 206 complets, queue tronquée), uniquement **EV_SYSCALL (369 129 annoncés)** et **EV_FLIP (4 096)** — **aucun
EV_WAIT ni EV_JOB** : l'instrumentation des attentes bloquantes et des jobs SPU
n'est pas émise dans ce build. Les attentes PPU sont donc lues via les
`usleep` (EV_SYSCALL) du thread `RenderQueue`, et le SPU n'est pas couvert. Le
parseur `critpath_parse.py` associe les flips au mauvais thread (`main_thread`
au lieu de `RSX FIFO`) : les intervalles de trame ont été recalculés depuis les
EV_FLIP du thread RSX ; le correctif du parseur reste à faire.

| mesure | valeur mesurée |
|---|---|
| PPU — attente RenderQueue | **0 `EV_WAIT` dans le fichier (instrumentation wait absente)** ; attente mesurée dans `critpath.bin` (fenêtre de marche 62 s) : thread `RenderQueue` en `usleep` `lr 0x57268` **71,6 % du temps (34,73 ms/trame)**, 52 861 appels, moy. 840 µs ; estimation par échantillonnage du log (757 appels ×500×130 µs ≈ 49,2 s/62 s, 79 % ; sur 57 s : 86 %) surestime parce qu'elle suppose 130 µs/appel au lieu de ~840 µs réels |
| PPU — usleep/flip | thread `RenderQueue` : usleep `lr 0x57268` **34,73 ms/trame (71,6 %)** ; flip : médiane **46,52 ms**, paliers 2 vb 359 / 3 vb 790 / ≥4 vb 129 (1 278 intervalles) sur la fenêtre de marche |
| SPU — jobs busy | **0 EV_JOB enregistré** : le travail SPU n'est pas instrumenté par critpath (HLE/natif), non mesurable ; non critique (RSX occupé 80 %) |
| Renderer — `draw()` / mirror | **31,2 ms** / **19,9 µs/draw** avec la sonde (référence 23,7 ms / 16–18 µs ; overhead timers ≈+15 % sur le mirror, ≈+32 % sur draw) |
| Frame | **20,63 fps / 48,48 ms** sur la fenêtre de marche (`critpath.bin`, 1 278 intervalles flip, médiane 46,52 ms) avec la sonde ; 21,4 fps/46,7 ms par le compteur flip du log (référence 26,37 fps / 37,9 ms) |

**Ventilation du mirror (lignes `ledger`, fenêtre 86,9–148,9 s, 1,615 M draws).**
Mirror ≈**17,4 µs/draw** (bornes 16,1–18,6). `ledger in_draw` **7,11** (prof 1,49
+ tail 5,61) ; `drawprof` : pipeline 1,29 (0,11 en régime), bind+vert 1,40,
index 0, tail 6,08 (bind 6,04) ; `bind_for` : uniform **2,30**, unités pures
**1,18** (upload 0,19), cachekey 0,26, set 0,10. Surtout, **`chunkpost`
6,66 µs/draw (38 %)**, non ventilable dans ce log, et **3,6 µs/draw (21 %)
non couverts** (tête de `draw`, retours précoces, quantification). Les postes à
attaquer sont donc `chunkpost` (38 %), uniformes+unités (~3,5) et le tail/bind
(6,0) ; le pipeline et l'index sont marginaux.

**Conclusion.** Le PPU n'est pas le chemin critique : il n'a aucun `EV_WAIT`
de profondeur 0 enregistré et passe 71,6 % de la fenêtre de marche à attendre
la RenderQueue (34,73 ms/trame), c'est-à-dire à attendre le RSX. Le SPU n'est
pas instrumentable avec cette sonde (0 `EV_JOB` sur 373 225 événements) et
n'est pas critique. Le chemin critique reste le **thread RSX, étape mirror**
(16–18 µs/draw, méd. 17, en référence ; 19,9 µs/draw avec la sonde ; 44–49 % de la trame de
référence). Cohérence : la frame sonde (48,48 ms) suit
`ceil((31,2+6,3)/16,68)×16,68` = 50,0 ms (palier 3 vblanks dominant : 790/1 278
intervalles), contre 37,9 ms en référence (draw 23,7 ms, palier 2 vblanks) —
l'écart vient du surcoût d'instrumentation, pas d'un déplacement du chemin
critique.

**Procédure (faite).** DLL de sonde `probe-critpath-ledger` (base `c36ba73b`,
critpath armé + sentinelle `LocalState\ledger` → `PS3BASE_LEDGER_PROBE=1`),
déployée sur `gta-unif` ; 62 s de marche ; `critpath.bin` récupéré et parsé
(`tools/critpath_parse.py` / `probe-report.py`) ; lignes `ledger` lues dans
`ps3base.log` ; sentinelle `ledger` supprimée ; DLL de référence `c36ba73b`
restaurée et md5 relu sur le partage.

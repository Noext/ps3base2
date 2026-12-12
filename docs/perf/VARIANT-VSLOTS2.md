# Variante — attributs vertex entrelacés en 1 buffer (`perf/vslots2`)

Base `76ae9448` (= `c36ba73b`) + `e04b696b`, 1 fichier
(`runtime/src/gpu/wgpu_backend.cpp`, 186+/16−), zéro `lv2/`
(`diff --stat` sans `lv2/object.h`).

## Paquet (NAS)

`_candidates/gta/vslots2-2156.dll(.json)`, gta/BLES02219, GCC
14-posix (`Thread model: posix` vérifié dans le bac), strippée.
63 578 624 o (`.text` 0x39df000). md5
`aaa60b325a92d8cdba8f253f7ea78617`. Build-id `vslots2-2156` lu dans
la DLL. Préflight durci OK (profil gta : `libwinpthread-1.dll`
présente, KERNEL32=77, aucun import interdit, delta PE 0, 6 exports,
wgpu 51). Imports identiques à `statememo-2023` comptage par DLL
(12 DLL) ; exports identiques (6). Tailles comparées :
`statememo-2023` 63 579 648 o (`.text` 0x39df200), `witness-1950`
63 578 112 o. Bac neuf `vslots2-2135b` (xlarge), dossier neuf
`build-fresh`. Bac-only (hors commit) : `poll_wait.h` (md5
`d213cbd5…`, requis par la base, absent de l'arbre). Aucun run.

## Changement

Sur `76ae9448`, chaque attribut déclaré = un buffer séparé (jusqu'à
16 par draw) : N `SetVertexBuffer` + N uploads ring alignés 256 par
draw. Port minimal de l'idée `vslots` de `perf/base76` (`0db9c388`,
commit `70365553`), sans le reste (pas de bench, pas de CMake, pas
de `lv2/object.h`/`poll_wait.h` du parent `04734e67`, pas des autres
leviers de base76) :

- **pipeline** : en dense, UN `VertexBufferLayout` entrelacé
  (`arrayStride = N*16`, attribut k à offset `k*16`, mêmes
  `shaderLocation` réelles 0,3,8…), `bufferCount` 1 (ou 0 si aucun
  attribut) ; le mode sparse garde le layout historique ;
- **draw** : les N flux sont entrelacés dans le ring en UNE
  allocation (`ring_upload(total, nullptr)` + écriture staging
  contiguë, même mécanisme que `ring_upload(data)`) et UN seul
  `SetVertexBuffer(0)` ; un flux déclaré sans données est rempli du
  stand-in `zero_vertex` répété, case par case identique au chemin
  historique (chemin edge-compute) ; N==1 reste sur le chemin
  historique (copie identique, zéro surcoût).

Même prédicat des deux côtés (`dense && vslots_enabled()`,
`dense_slot_count` partagée) : les deux faces ne peuvent pas se
désynchroniser. Aucun changement de shader ni de géométrie.

Kill-switch `PS3BASE_VSLOTS=0` : historique exact des deux côtés.
Désactivé aussi sous `PS3BASE_WGPU_ALIAS_SLOT` /
`PS3BASE_WGPU_CONST_ATTR` (diagnostics qui re-routent les données,
chemin par slot exigé). Compteurs publiés dans le bloc périodique
`bind_for` : ligne `vslots2: setvertexbuffer … appels/draw
(historique …) | entrelaces … sauves … padding evite …`.

## Attendu

Appels vertex/draw ↓ (N→1 par draw entrelacé), `bind+vert` ↓,
`record`/draw ↓, rendu identique (readback). Ligne log `vslots2:`
croissante en scène. Hors coût de copie d'entrelacement (CPU, dans
le ring), aucun autre effet.

## Risque (assumé)

Layout/mauvais attribut : si le layout entrelacé se désynchronise
du draw (masque sparse, `PS3BASE_WGPU_PACK_LOCS`, pipeline d'un
autre masque), les attributs arrivent mélangés ou manquants →
rendu faux silencieusement. Garde-fous : prédicat unique partagé,
N==1 et sparse sur l'historique, diagnostics désactivés. Contrôle
A/B : `PS3BASE_VSLOTS=0` = base exacte, sans rebuild ; comparer le
readback au témoin avant de conclure.

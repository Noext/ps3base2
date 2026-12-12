# Variante — écritures ring groupées par chunk (`perf/ringbatch`)

Base `76ae9448` (= `c36ba73b`) + `330f6d16`, 1 fichier, zéro `lv2/`
(diff : `runtime/src/gpu/wgpu_backend.cpp` 72+/6-).

## Paquet (NAS)

`_candidates/gta/ringbatch-2137.dll(.json)`, gta/BLES02219, GCC 14-posix
(`Thread model: posix` vérifié dans le bac), strippée. 63 579 648 o
(`.text` 0x39df200, identique à statememo). md5
`dfbdea2cc987ada3576cce93fe6f2798`. Build-id lu dans la DLL
(`ringbatch-2137`). Préflight durci OK (profil gta : `libwinpthread-1.dll`
présente, KERNEL32=77, 12 DLL, aucun import interdit, delta PE 0,
6 exports, wgpu_native 51 imports). Bac neuf `ringbatch-posix`,
dossier `build-fresh` neuf. Bac-only (hors commit) : `poll_wait.h`
(md5 `d213cbd5…`), `spu_registry.cpp` vide conforme `out-gta`.
Dépôt NAS par `smbclient` dans le bac, md5 relu après `get` = identique.

## Changement

Le stage CPU (0.8.153/157) regroupait déjà uniforms+vertices+index en
gros, mais deux fuites émettaient des écritures queue supplémentaires
PAR CHUNK :

1. `ring_upload()` pose `frame=0`, donc le flush de tête de `bind_for`
   (`frame != g_frame_no`) verse le tampon après le PREMIER draw de
   chaque chunk de 400 (chunk flush puis `bind_for` suivant = 1
   écriture de 1 draw + 1 de 399).
2. Au wrap du ring, `bind_for` écrivait chaque bloc uniforme restant
   par un `wgpuQueueWriteBuffer` direct (jusqu'à 4/draw) au lieu de le
   tamponner sur le nouveau ring.

Ici : en mode batch, la frontière du stage est le changement de ring
seulement (le flush avant submit chunk/present/readback reste
l'unique frontière par chunk), et le cas `b != ring` au wrap verse
l'ancien tampon puis bascule la base sur le nouveau ring pour
tamponner les blocs restants (1 flush + 1 écriture au flush suivant au
lieu de N directs). Offsets/tailles/alignement 256 inchangés ; octets
versés identiques (mêmes `memcpy` aux offsets relatifs, trous
zéro-remplis par `resize` comme en base). Kill-switch
`PS3BASE_RING_BATCH=0` = historique exact (`frame=0` + writes directs).

## Attendu

Écritures/draw ↓ : une seule écriture queue par chunk (400 draws) au
lieu de 2 (le flush parasite de 1 draw après chaque chunk
disparaît) ; directes au wrap → 0. Lignes attendues :
`ringbatch: stages=… flushes=… directs=0` avec flushes/trame tendant
vers chunks+presents (~3-4) au lieu de chunks+presents+parasites ;
`appels/trame: wbuf` (avec `PS3BASE_CALL_COUNTERS=1`) en baisse ;
`record` en baisse vs réf 400 ; submits inchangés. Aucun octet
décalé : offsets/tailles exacts, readback identique à la référence
(contrôle `PS3BASE_RING_BATCH=0` = rendu identique).

Risque : désynchro si une frontière est manquée (tampon non versé
avant un submit qui consomme ses slots) — mitigation : tous les
chemins de submit existants appellent déjà `stageu_flush` avant
submit (chunk/present/readback), inchangés ; la bascule au wrap verse
l'ancien tampon avant de rebaser. Kill-switch sans rebuild.

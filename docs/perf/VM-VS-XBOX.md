# VM D3D12 vs Xbox — mirror apparié (GTA)

VM rejeu virtio ; Xbox sonde 86,9–148,9 s. `vm_gowa*` hors appariement.

| µs/draw | VM c150 (défaut) | Xbox sonde |
|---|---|---|
| mirror | 20,9 (23,0) | 17,4 |
| before | n.m. | 7,0 lu |
| prof | 7,0 (14,9) | 2,8 |
| tail | 6,4 (7,1) | 5,6 |
| uniform/units/upload | 1,9/4,4/0,51 | 2,30/3,48/0,19 |
| cachekey/set | 0,50/0,26 | 0,26/0,10 |
| chunkpost | 6,3 (0) | 6,7 |
| submit/trame | 23 (15) | n.m. |
| draws/flip | 1157 | 1249 (réf. 1041-1080) |
| present | 0,3 | 0,00 ms (réf.) |

**Identique/diffère.** Par draw, postes voisins ; mirror Xbox pas plus cher (17,4 < 20,9). Diffèrent : prof (VM 14,9 sans chunk, 7,0 à 150), draws/flip, vblank, submit/present non comparables (virtio). GOWA : mirror 37, `create` 19,6 — artefact (cache éteint).

**Code.** `chunkpost` = `stageu_flush` (`wgpu_backend.cpp:809`) + `flush_all_live` (`:1608`), taille `:6280` ; Xbox 400 (`uwp_entry.cpp:396`), VM défaut 0. Prof croît avec la liste (`:6275`). Cache Xbox ON (`uwp_entry.cpp:407`). Validation inchangée (`wgpu_backend.cpp:4358`) : prof à chunk égal (VM c400 8,4 vs Xbox 2,8) non explicable — virtio/rejeu non séparables.

1. Chunk 150 sur Xbox, remesurer apparié : VM −7 à −8 % ; `chunkpost` Xbox 6,7 (38 %).
2. Uniforms+units ~4 µs/draw des deux côtés : levier commun ; set/cachekey ≤0,5 — ne pas toucher.
3. Présent Xbox déjà 0,00 ms : ne pas régler le pacing depuis la VM ; draw < 26,5 ms suffit (2 vblanks).

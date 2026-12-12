# Mirror wgpu — copies/hash/draw (base76 `0db9c388`, sonde Xbox)

Mirror 17,4 µs = `bind_for` 6,04 + `bind+vert` 1,40 + pipe 0,11 + chunkpost 6,66 + reste ~3,6. Débit réf. : hit vtxcache 5,9 Mo/1,10 ms ≈5,6 Go/s.

| Opération | Octets | /draw | µs est. | Piste |
|---|---|---|---|---|
| Uniforms stage `memcpy` `wgpu:4921` | 7 488+48+~400+112 ≈8 Ko | 4 | 1,4 pur ; **2,30 mes.** | ① |
| `stageu_flush` `:839` | 8 Ko driver | /segment | ds chunkpost | ① |
| Interleave vslots `:6082` | ~6 Ko* | 1 | ~1,1 ; tot. **1,40** | ② |
| Index `:6160` | ~0,6 Ko* | 1 | <0,1 | ③ |
| `vtxcache_hit` `rsx:2880` | 5,9 Mo/trame | ~3,3 | 0,88 (avant) | — |
| `upload_uniform_cached` `rsx:3404` | ~0,56 Ko cmp | 3 | <0,1 hors mirror | ① |
| Texture clé `(pixels,hash)` `:3784`+`find` | 0 régime | ~1 | **0,19** | — |
| BgKey 49 mots `:467` | 392 o | 1 | **0,26**+set 0,10 | ③ |
| PipeKey fold+`==` `:2363` | 96 o | 1 | **0,11** | — |
| Uniform-reuse OFF `:4871` | 8 Ko cmp si ON | 4 | +0,32 annulé | ① |

\*Hit moy. 1 470 o/attr ≈92 verts ; `vcount` moy. Xbox non loggé.

**Pages : renderer oui, mirror non.** Watch+epoch/page textures `rsx:2010`, vertices `:2859` (repli `fast_hash`) ; régime ≈0,00 µs. Mirror : copie aveugle, clé=`content_hash` fourni (`rsx:4596`→`:3775`), repli échantillonné `:3779`.

**Copies pures ≈2,6 µs + hash/compare ~0,5 ≈3/17 µs** ; solde ~14 µs = appels wgpu/D3D12.

**Réductions.** ① vp-consts 7 488 o si dirty/serial seulement (`rsx:3831` modèle) : ≤1,3 µs, risque moyen ; preuve Linux A/B FNV (net −0,07 mesuré, Xbox exigée). ② Cache interleave `(ptrs,verts,inputs)` invalidé par epoch : ≤1,0 µs, risque faible-moyen ; preuve rejeu Linux hits+RMS. ③ Hash BgKey incrémental : ≤0,3 µs, risque faible ; preuve banc `cachekey`. Reste ~14 µs : mur = chunk/validation.

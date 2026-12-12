# perf/ubuild — construction des 4 blocs uniformes (base 04734e67)

Suite de `perf/uniform` (bind_for 3,0 → 1,54 µs/draw côté WebGPU). Cette piste
mesure l'autre moitié : le travail **CPU dans le renderer** avant l'appel au
backend — construction des quatre blocs dans `rsx_renderer.cpp` et publication.

## Antécédents

| mesure | source | chiffre |
|---|---|---|
| coût médian par draw GTA, chemin Vulkan | `docs/perf/profil-draws.md` | 14,97 µs/draw (images > 1 000 draws : 14,14) |
| `bind_for` WebGPU après réutilisation de slot | `docs/perf-uniform.md` | 1,54 µs/draw (identique) / 2,35 (variable) |
| construction renderer | **non mesurée avant cette piste** | — |
| « uniform 0 µs » du handover | handover §2 | artefact de troncature en µs entières |

## Ce que lisent les shaders (bindings 0..3)

Généré par `vp_decompiler.cpp:72-73` et `fp_decompiler.cpp:485-486` :

| binding | bloc | champs réellement lus | fréquence (GTA, images lourdes, 105 891 draws) |
|---|---|---|---|
| 0 | `VertexConstants` 468 vec4 (7 488 o) | `c[i]`, index dynamique via `A[]` (0..467) | réécrit avant **48,8 %** des draws (médiane 0 mot, p95 21 mots) |
| 1 | `VertexState` 64 o | `vp_scale.xyz`, `vp_offset.xyz`, `surface.xy/zw`, `flags.xyz` | change 21,1 % |
| 2 | `FragmentConstants` | `fc[n]`, n = slots littéraux du programme (p50 1, max 4 ici) | change 20,3 % |
| 3 | `FragmentState` 112 o | `window.xyzw`, `fog.xyz`, `fflags.xyzw`, `texscale[4][4]` | change 0,2 % |

## Coût par sous-bloc, avant

Sonde ns `PS3BASE_UBUILD_PROBE` (CSV), RADV RX 6600, base `04734e67`, images à
1 068 draws. **Deux régimes**, et c'est le premier résultat :

| sous-bloc (base) | 7 premières s de jeu (106 draws en images lourdes) | régime établi (110 734 draws, 106 images) |
|---|---:|---:|
| copie VP 7 488 o quand réécrite | 2 426 ns p50 / 1 968 moyenne | **718 ns p50 / 807 moyenne** |
| `ring_alloc` du bloc VP | 19 ns | 19 ns |
| build VS / upload VS | 26 / 136 | 15 / 67 |
| build littéraux / upload | 106 / 49 | 31 / 40 |
| build FS / upload FS | 59 / 53 | 92 / 40 |
| **total par draw** | **1 666 ns** | **750 ns** |

Le chiffre de 1 666 est un artefact de **premier passage** : le ring général de
256 Mio est touché page par page par les 7 488 octets de chaque draw, et les
premières secondes de jeu paient ces fautes. En régime établi la construction
des quatre blocs coûte **0,75 µs/draw** (5 % du draw de 15 µs), dont 54 % dans
la copie du bloc VP (0,40 µs/draw, 48,5 % des draws copient).

La copie va dans le ring `HOST_VISIBLE|HOST_COHERENT` non caché. Une piste
« ring dédié en mémoire cachée » a été implémentée puis **mesurée et rejetée** :
en replay, 7 488 o séquentiels coûtent 754 ns en non caché contre 1 708 ns en
caché (memcpy) — le write-back paie le read-for-ownership que le non caché
n'a pas. Les stores non temporels, eux, gagnent dans les deux.

## Changements

1. `copy_vp_constants()` : la copie des 7 488 o utilise `_mm_stream_si128`
   (stores non temporels, 468 blocs de 16 o, source `_mm_loadu_si128`) puis
   `_mm_sfence`, au lieu de `memcpy`. Même destination, mêmes octets ; évite le
   read-for-ownership sur une mémoire que le CPU ne relit jamais. Repli
   `memcpy` sur wasm.
2. Bloc littéral construit **en place** dans un tableau statique de 512 vec4, au
   lieu de `std::vector::assign` (zéro + écriture) suivi du `memcmp` et de la
   copie du cache d'upload : une passe au lieu de trois. Seul un programme sans
   littéral garde le vec4 nul, comme la base.
3. Cache d'upload à taille fixe (8 192 o) au lieu d'un `std::vector` par slot.
4. Sonde ns (`PS3BASE_UBUILD_PROBE`, CSV) et mode vérification
   (`PS3BASE_UBUILD_VERIFY`) ; commutateur `PS3BASE_UBUILD_BASE=1` pour l'A/B
   dans le même binaire. Tout est éteint par défaut.

Fichiers : `runtime/src/gpu/rsx_renderer.cpp` (sonde 574-655, cache 3318-3355,
copie 3348, construction 3731-3860, setters 5585/5613).

## Résultats

Replay déterministe du magasin réel (`vkmem`/`vp_replay`, RADV, 2 224 copies
par rep, 5 reps, même source, même alignement 256, ring 256 Mio non caché) :

| variante | rep1 | rep2 | rep3 | rep4 | rep5 | p50 |
|---|---:|---:|---:|---:|---:|---:|
| `memcpy` (avant) | 736 | 744 | 754 | 758 | 810 | **754 ns** |
| stores non temporels (après) | 532 | 561 | 630 | 664 | 689 | **630 ns** |

‑16 % sur le sous-bloc dominant. En régime établi cela vaut 0,485 × 129 ns
≈ **60 ns/draw** sur les 750 ns de construction (‑8 %) ; les A/B en jeu restent
dans le bruit du bac (charge 21-85, deux runs consécutifs du même binaire
donnent 718 et 788 ns de p50 pour la même copie). Les deux changements
littéraux sont neutres sur ce titre (nlits ≤ 4) : ils retirent une allocation
et deux passes sans changer l'ordre de grandeur.

## Preuve d'identité

`PS3BASE_UBUILD_VERIFY=1`, run réel de 47 s (base 04734e67 + cette piste) :

```
I 47.260781 rsx: ubuild verify: 1024 vp blocks, 9735 literal blocks checked, mismatches 0 and 0
```

Pour chaque copie VP, les 7 488 o du ring sont `memcmp` contre
`g_vp_constants` ; pour chaque draw, le bloc littéral est reconstruit comme la
base et `memcmp` contre le bloc en place. Zéro écart. (Une première version,
qui ne zéroait pas le vec4 d'un programme sans littéral, a été rejetée par ce
même contrôle : 5 602 écarts sur 7 421 — corrigée avant commit.)

## Blocages

Le bac partagé (20 conteneurs, charge hôte 44-85 sur 4 vCPU) n'a pas laissé
atteindre les images lourdes en moins de 200 s : les A/B en jeu des quatre runs
interleavés sont restés sur le chargement (7 draws/image) et leurs µs sont
inutilisables. Les chiffres « avant » en images lourdes viennent d'un run à
charge 28 ; le replay porte la comparaison du changement.

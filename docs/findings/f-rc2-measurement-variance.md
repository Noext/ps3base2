# R&C 2 : le binaire n'explique pas les écarts de fps, l'état du run oui (2026-12-11)

Deux binaires du port, `ps3base.aot2` (md5 c60946f9…) et le build « codewatch »
(01758470…), ont été comparés octet par octet après une mesure qui semblait montrer
une régression de 19,6 à 13,3 img/s en 730–760 s.

## Ce que le diff binaire dit

- mêmes 4 819 blocs SPU (`spu::compiled_blocks` → 0x12D3), même `libps3base_ppu.a` ;
- `.text` : +64 octets seulement ; `.rodata`/`.data`/`.bss` de mêmes tailles ;
- 79 555 symboles des deux côtés, 78 318 noms communs ; seuls `cw::note_hit` →
  `cw::note_hit_slow` (même adresse, même taille) et 4 fonctions runtime
  (`SpuThread::dma_direct`, `rsv::store_unconditional`, `store_range`,
  `merge_bits`) grossissent de 14–16 octets pour porter le test inline ;
- 6 244 400 octets diffèrent sur ~198 Mo (3,1 %), tous expliqués par des rel32
  décalés de 16/32/48/64 ; 40 fonctions « sales » échantillonnées ont le même flux
  de mnémoniques ;
- le nouveau chemin fait `movzx g_note_on ; test ; je` au lieu d'un `call`
  inconditionnel : il est plus court, pas plus long.

## Ce que cela implique pour la mesure

L'intro n'est pas déterministe : les films attirent des séquences différentes
(mpeg 67/69/43 contre 67/75/43), `mpeg43` dure 10 s ou 54 s, la pause ouverte par
le script se ferme à des instants différents (75 s contre 52 s), et l'orbite de
caméra fait varier une tranche de 30 s de ±6 % à ±20 %. À état « identique » sur
les compteurs RSX (309 state sets, ~978 k verts/frame, 75 textures), les débits
relevés sont 16,8 (aot2), 14,4 (park, même binaire), 12,0 (codewatch) et 10,4
(profilage, même binaire) : le même binaire varie donc autant que les builds.

Conséquences :
1. un A/B de fps exige **plusieurs runs alternés et une médiane**, pas une paire ;
2. la fenêtre 700–730 est contaminée par la transition déclenchée par `ly-` à
   700,0 s ; utiliser 730–760 (285 state sets partout) ou une fenêtre ancrée sur
   l'état, pas sur l'horloge ;
3. le rejet du `-O3` SPU (9,4 contre 17,1 à 270–330) n'est **pas prouvé** : il
   faut le refaire en A/B médiané avant de le classer.

Le build codewatch est conservé : le diff prouve qu'il est équivalent et plus
court sur le chemin désarmé.

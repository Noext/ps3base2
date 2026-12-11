# Le film ne remplit jamais sa texture (mesuré le 2026-12-09)

Suite de `f-immediate-vertices.md`. Les quads du film dessinent depuis `4f7844f5`,
mais l'image reste noire. Trois mesures, aucune supposition.

## 1. Aucun envoi de texture, aucun blit

`GOWA_COPY_LOG=1 PS3BASE_TEX_LOG=1` pendant 50 s (le film commence ~27 s) :

    rsxcopy: 2 lignes, toutes à 1,33 s (avant le film), la seconde « skipped »
    texture hash 0.0 per frame, uploads 0.0 (0.0 MB)
    renderer: 3501 draws, 1304 skipped, 11700 vertices, 2 uploads, 2 textures

Le moteur de copie RSX ne transporte donc aucune image de film, et rien n'est
téléversé pendant la lecture.

## 2. Les textures décodées sont vides

`PS3BASE_TEX_DUMP=8 PS3BASE_TEX_LOG=1` : deux textures décodées, une fois chacune,

    texstat: fmt 0xa5 linear 2560x720 mips 1 pitch 10240: 1 decodes
    texstat: fmt 0xe5 linear 2560x720 mips 1 pitch 10240: 1 decodes

et les deux fichiers `tex_00{0,1}_f{a5,e5}_2560x720.pgm` sont **entièrement nuls**
(une seule valeur sur les 60 000 premiers octets). La texture que le quad échantillonne
existe, elle est juste remplie de zéros.

## 3. Les SPU travaillent pourtant

`GOWA_EVTRACE=dma`, fenêtre 30-40 s (film 67 en cours) : **153 834 événements DMA**,
dont **44 793 PUT** (SPU → mémoire) et **109 036 GET**. Commandes de PUT dominantes :
`0x00` (12 884), `0xf6` (6 097), `0x01` (4 228), `0x03` (2 367), `0x28` (1 944),
`0x27` (1 546). Le SPU n'est donc ni muet ni arrêté : il transfère en permanence.

## Ce que cela laisse

L'image décodée n'arrive pas dans la texture que le quad lit. Deux candidats, à
trancher par une mesure et non par une hypothèse :

1. la cible du DMA SPU n'est pas l'adresse de la texture (mauvais descripteur de
   tâche, ou tampon alloué ailleurs) ;
2. le PPU recopie le tampon décodé vers la texture par un chemin que ce runtime
   n'implémente pas (écriture directe non détectée par le hachage de texture, ou
   `cellGcmSetTexture` sur une surface que nous ne suivons pas).

La mesure qui tranche : relever l'adresse de base de la texture liée au quad du film
(registres `TEXTURE_OFFSET`/`TEXTURE_BASE` au moment du tirage) et la comparer aux
`ea` des PUT SPU de la même fenêtre.

## 4. Refutation du candidat « invalidation de texture » (meme jour)

Le runtime a une sonde expres pour ce doute : `PS3BASE_TEX_REUPLOAD_ALL=1` force le
re-envoi de **chaque** texture a **chaque** image, sans passer par le cache. Si le defaut
etait l'invalidation (ecritures DMA SPU non vues par le cache, qui continue de servir la
version vide), l'image apparaitrait avec cette sonde.

Mesure : run complet de 54 s (fin sur le timeout, `gpu: window closed`), `import -window
root` a 40 s -> PNG de 250 octets, **0 ligne non noire sur 720**.

Donc le cache n'est pas en cause : la memoire que la texture lit est reellement a zero, et
forcer sa relecture ne change rien. Les ecritures SPU passent d'ailleurs deja par
`rsv::store_range` (`runtime/src/spu/thread.cpp:1281` et `:1501`), le meme chemin que les
stores PPU.

Ce qui reste, seul candidat : les PUT des SPU n'ecrivent pas dans la plage que la texture
lit. Mesure suivante, en journal texte et non en trace binaire : imprimer l'adresse d'une
texture liee (0xc0800000, 0xc0f80000, 0xc1e80000 vus dans les evenements `TEX`) et les 20
cibles de PUT SPU les plus frequentes de la meme fenetre, puis comparer.

## 5. Ou vont les PUT des SPU, et ou lit la texture (mesure directe)

Trace binaire illisible de facon fiable (les champs ne collent pas au struct `Rec`), donc
sonde texte ajoutee dans le runtime : `PS3BASE_DMA_PUT_LOG=1` compte les PUT SPU par page
de 64 Kio et imprime le haut du classement chaque seconde (`spuput`).

Meme run, film en cours (t = 23 a 31 s) :

    PUT 1880 pages: 05f60000 x940  05f70000 x564  0100b0000 x188  05f80000 x188
                    0c4100000 x4 0c4110000 x4 0c4120000 x4 0c4130000 x4
    PUT 1880 pages: 05f60000 x940  05f70000 x564  0100b0000 x188  05f80000 x188
                    0c4180000 x4 0c4190000 x4 0c41a0000 x4 0c41b0000 x4

Deux choses, nettes :

1. le gros du trafic SPU va en **memoire principale** (`0x05f60000`, `0x05f70000`,
   `0x05f80000`, plus `0x100b0000` qui est le port audio) ;
2. une petite balayage regulier dans `0xc41xxxxx` (4 PUT par page de 64 Kio, la page
   avancant de 64 Kio par seconde), soit du **VRAM** — mais pas la ou la texture lit.

Et la texture du film, elle, est declaree **locale** :

    texloc: off 0x800000 fmt 0x0001a529 raw 1 decoded 0 (0=local,1=main) our_loc 0
            -> ea video+off=0xc0800000 (ea_used 0xc0800000) io_to_ea=0x50900000

donc la texture lit `0xc0800000` en VRAM, et **aucun** PUT SPU n'ecrit dans cette page.
Le contenu decode reste en memoire principale.

## 6. Ce que cela designe

Le transfert memoire principale -> VRAM n'a pas lieu : `nv3089 blits 0.0`, `copies 0.0`,
`uploads 0.0`, et aucune ligne `rsxcopy` pendant le film. Sur la vraie console, ce
transfert est soit un blit RSX (`cellGcmSetTransferImage`), soit une texture declaree en
memoire principale. Ici, ni l'un ni l'autre n'est emis.

Mesure suivante, ciblee : dans `draw()`, pour les quads immediats du film, imprimer
l'unite de texture echantillonnee, sa base EA et la valeur des deux premiers mots de
cette memoire. Cela dira si le quad lit la texture VRAM vide (transfert manquant) ou une
autre surface (et laquelle).

## 7. La texture du film est bien lue, et elle est vide (mesure a l'endroit du tirage)

Sonde `PS3BASE_DRAW_TEX=1` : a chaque tirage, l'unite echantillonnee, son adresse,
et les deux premiers mots de cette memoire. Pendant le film :

    draw tex unit 0 off 0x800000  fmt 0x1a529 ea 0xc0800000 words 00000000 00000000 imv 1 prim 8
    draw tex unit 0 off 0x1e80000 fmt 0x1a529 ea 0xc1e80000 words 00000000 00000000 imv 0 prim 6
    draw tex unit 0 off 0xf80000  fmt 0x1e529 ea 0xc0f80000 words 00000000 00000000 imv 0 prim 6

Le quad du film (`imv 1 prim 8`) lit donc l'unite 0 a `0xc0800000`, et cette memoire est
a zero. Aucune autre surface n'est echantillonnee pour lui.

## 8. Le jeu n'emet aucun transfert nv3089 (mesure)

Histogramme des methodes du moteur de copie sur toute la trace RSX :

    0xc000  1070   0x3137af00        (NV3089_SET_OBJECT)
    0xc180  1070   0x66604200        (NV3089_SET_CONTEXT_DMA_NOTIFIES)
    0xc184     1   0xfeed0000        (SET_CONTEXT_DMA_IMAGE)
    0xc198     1   0x313371c3        (SET_CONTEXT_SURFACE)
    0xc2fc..0xc31c, 0xc400..0xc40c   une seule fois chacun, a l'initialisation

Autrement dit : l'objet et le DMA de notifications sont ecrits a chaque image (1070 fois),
mais **tous les registres qui decrivent un transfert** (operation, format, offset source,
IMAGE_IN) ne sont ecrits qu'une fois, au demarrage. Aucun blit n'est demande pendant le
film — ce qui recoupe `nv3089 blits 0.0`.

## 9. Conclusion des mesures

Les trois voies sont fermees, chacune par une mesure :

| voie | mesure |
|---|---|
| SPU ecrit dans la texture | non : le gros du trafic va en memoire principale (`0x05f6..`) |
| un blit memoire -> VRAM | non : aucun registre de transfert nv3089 reecrit |
| le cache de texture masque l'ecriture | non : `PS3BASE_TEX_REUPLOAD_ALL` reste noir |

Donc **aucune image de film n'existe** : la texture VRAM n'est jamais remplie parce que
rien ne la remplit. Le mur n'est pas le transfert, c'est le decodage lui-meme.

Mesure suivante : instrumenter le decodeur Bink du jeu (code PPU lifte) — compter les
appels a la fonction de decodage d'image et leur valeur de retour, pour distinguer "le
decodeur n'est jamais appele" de "il est appele et echoue".

## 10. Le lecteur Bink lit tout le film (mesure)

`PS3BASE_FS_LOG=1` sur un run complet, lectures de `mpeg67.bik` :

    95 lectures, de off 0x0 (44 o) a off 0xb80000 + 86624 o
    octets couverts au maximum : 0xb95260 = 11,6 Mo sur 12,1 Mo du fichier
    debit : 31 lectures la premiere seconde (en-tete + table), puis 4 a 9 par seconde,
            soit environ 0,9 Mo/s, regulierement, jusqu'a la fin du film

Le thread `Bink IO` consomme donc le fichier entier a debit constant. La lecture ne bloque
pas et ne s'arrete pas : ce n'est pas la le mur.

## 11. Etat exact du mur, apres toutes ces mesures

| etape | etat mesure |
|---|---|
| lecture du `.bik` | **fait** : 11,6 Mo / 12,1 Mo, debit regulier |
| authentification EDAT du lecteur | **fait** : `license 2 -> 0 (RIF key supplied)`, 0 echec |
| travail SPU | **fait** : Ghetto 1,3e9 instructions, 1 880 PUT/s |
| ecriture de la texture du film | **jamais** : aucun agent n'ecrit `0xc0800000` (l'epoch de veille ne bouge pas) |
| transfert memoire -> VRAM | **jamais** : aucun registre nv3089 de transfert reecrit |
| tirage du quad | **fait** : `imv 1 prim 8`, unite 0 a `0xc0800000` |

Ce qui manque tient donc en une phrase : l'image decodee reste en memoire principale et
**rien ne la copie dans la texture locale** que le quad echantillonne. Sur la console, cette
copie est faite par le jeu (blit RSX) ou evitee (texture declaree en memoire principale).
Le jeu ne fait ni l'un ni l'autre ici — et comme aucune autre voie n'ecrit cette page,
le defaut est en amont, dans le choix de la surface que le jeu fait a l'execution.

Piste la plus courte pour la suite : comparer, image par image, la surface que le jeu
declare comme cible de rendu (`SURFACE_COLOR_TARGET`/`SURFACE_COLOR_AOFFSET`) pendant le
film avec l'adresse de la texture qu'il echantillonne. Si elles different, le jeu renomme
une surface que nous ne suivons pas (alias de surface), et c'est cette traduction qui manque.

## 12. La cible de rendu du quad de film ne se resout pas (mesure)

Sonde etendue : meme tirage, `SURFACE_COLOR_AOFFSET` et son adresse resolue :

    draw tex unit 0 off 0x800000  ea 0xc0800000 words 0 0 imv 1 prim 8 | ctarget off 0x0       ea 0x00000000
    draw tex unit 0 off 0x1e80000 ea 0xc1e80000 words 0 0 imv 0 prim 6 | ctarget off 0x800000  ea 0x00000000
    draw tex unit 0 off 0xf80000  ea 0xc0f80000 words 0 0 imv 0 prim 6 | ctarget off 0x1e80000 ea 0x00000000

Deux faits :

1. `ctarget off` suit exactement la texture du tirage precedent (`0x1e80000` puis `0x800000`) :
   le jeu dessine bien dans la surface qu'il vient d'echantillonner, en alternance
   (`0x800000` -> `0x1e80000` -> `0xf80000`) ;
2. mais `rsx_address(offset, ...)` rend **0** pour chacune de ces cibles, donc mon calcul
   d'adresse de cible ne suit pas la facon dont ce titre declare ses surfaces (offset seul,
   sans le DMA de contexte).

Ce n'est donc pas une preuve que la cible est absente : c'est une limite de la sonde. La
mesure qui suit doit imprimer la surface **reellement choisie** par `color_targets()`
(son offset et son adresse de base), pas une reconstruction a partir du registre d'offset.

Si la cible du quad `imv 1 prim 8` est `0xc0800000` lui-meme, alors le film est produit en
dessinant dans la texture qu'il echantillonne (retroaction), et le contenu nul signifie que
ces tirages-la sont sautes — ce qui recouperait les 1304 sauts restants.

## 13. La cible reelle du quad de film (mesure, sans reconstruction)

Sonde sur `color_targets()` lui-meme, pour les tirages `prim 8` :

    imv draw targets 1: c0 off 0x800000 1280x720 fmt 44 depth off 0xf80000 1280x720
    imv draw targets 1: c0 off 0x0      1280x720 fmt 44 depth off 0x0      1280x720
    imv draw targets 1: c0 off 0x800000 1280x720 fmt 44 depth off 0xf80000 1280x720
    imv draw targets 1: c0 off 0x400000 1280x720 fmt 44 depth off 0x0      1280x720

Les tirages `prim 8` alternent donc deux formes : l'une dessine dans `0x800000` avec un
depth `0xf80000`, l'autre dans `0x0` ou `0x400000` sans depth. Toutes en 1280x720, format 44.

Et le quad immediat echantillonne `0x800000` (`draw tex ... off 0x800000 ea 0xc0800000
imv 1 prim 8`). Autrement dit **la surface que le film echantillonne est aussi celle dans
laquelle il dessine**, en alternance : c'est une retroaction, pas un transfert.

Les PPM de surface deja dumps (`.work/surface_local_00{000000,400000,800000}...`) etaient
tous nuls sauf un depth : ces tirages ne produisent donc rien de visible, ce qui reste
coherent avec une source vide.

## 14. Prochaine mesure

Imprimer les **valeurs des 4 sommets** du quad immediat (attributs tels qu'ils sont lus dans
`g_imv`) : si les positions sont degenerees (toutes egales, ou (0,0,0,1)), le probleme est
l'affectation des attributs immediats et non la texture. C'est la seule chose qui reste a
verifier avant de conclure sur ce chemin.

## 15. Defaut connu, mis de cote (2026-12-09, manche 50)

Les films Bink se passent a la manette (pad virtuel Start/Cross repetes:
67 -> 71/77 -> 43, puis sauvegarde et chargement du niveau). Pendant le film,
toutes les surfaces de rendu restent noires (dumps `surface_local_*` a mean 0)
: l'image decodee n'atteint jamais la texture `0xc0800000` du quad (voir
sections 5-13). La geometrie du quad est valide (sommets plein ecran mesures,
section 14 closee). On suit le jeu apres les films (titre -> menu -> en jeu)
et on reviendra au Bink ensuite.

## 16. Ring epuise = tirages jetés en silence (defaut de fidelite, mesure 2026-12-10)

`ring_alloc` (`runtime/src/gpu/ring.cpp`) echoue sans attendre quand un slot
de frame (256 Mio) est plein, et chaque appelant rend la main par
`return skip(__LINE__)` (lignes 3157, 3268, 3299, 3409 du renderer) ou
`return nullptr/false` (textures, indices, uniforms) : le tirage est jete,
aucune image incomplete n'est signale a l'appeleur. Pendant la fenetre
172-207 s du run `/tmp/rc2-game.log`, 73621 epuisements et 0 flip : des
milliers de tirages du niveau sont perdus silencieusement. Correctif a
faire apres l'attente de flip (voir section 17) : soumettre la frame et
recycler le ring au lieu de jeter le tirage.

## 17. Correctif ring mesure (2026-12-10)

`ring_alloc` soumet maintenant la frame en cours et recycle le slot au lieu
de jeter le tirage (commit 2331cac9). Meme trajectoire d'appuis, run
`/tmp/rc2-ring.log` : 0 `ring buffer exhausted`, 0 `ring recycle failed`
(avant : 73621 epuisements sur la fenetre 172-207 s du run game). La fenetre
180-200 s ne contient que 41 lignes (chargement audio termine, Memory
stats) : le jeu attend la fin du chargement du niveau, il ne dessine pas.
Les paquets de flip FIFO 0xE920/0xE924 (package 0x102) sont deja decodes
vers `present()` ; aucun paquet de contexte inconnu dans le log. Les
images de jeu presentees regulierement restent a confirmer apres la
fenetre de chargement (fps a mesurer ensuite, sans dumps).
## 18. Film noir : deux causes mesurees (2026-12-11)

Le film d'attract restait noir alors que le draw s'executait (0 skip ligne 3092 apres
27585d18). Deux defauts distincts, mesures separement :

1. **2S_M jamais stocke** : le quad film est soumis en SET_VERTEX_DATA2S_M seul
   (0x1900/0x1904 entre BEGIN 0x1808=8 et END). Avant 27585d18, seuls 3F/2F/4F
   alimentaient g_imv ; le draw etait saute (skip 3092:1299 a 47 s). Correctif
   fidele RPCS3 (push_vertex_data) : tout format immediat alimente le push buffer.
   Ordre des mots : LineReader echange deja les mots FIFO, arg est en ordre hote
   (220acc9c) ; le bswap supplementaire inversait les composantes.
2. **Defaut w=0** : un sommet 2S ne stocke que x,y ; ImmVertex naissait a zero,
   donc w=0. Le VP film fait o[0].w = v0.w -> quad degenere. RPCS3
   fetch_attribute (RSXVertexFetch.glsl) remplit w = echelle pour
   attribute_size < 4, donc w = 1 apres division. Correctif b0d18900 :
   defaut (0,0,0,1) pour tout sommet immediat generique.

Preuve : surface 0x800000 presentee, salon avec Ratchet/Clank devant l'ecran de
jeux (moy 34,6 max 252), identique a la reference RPCS3. Les presented_*.ppm
lisent le buffer invite (noir par construction) : la preuve est le dump de
surface schedule_dumps.

## 19. Sol atteint : chaine complete prouvee (2026-12-11)

Trajectoire : Cross repetes (ferme le dialogue PSN a ~50 s quand le jeu poll
le pad), Start/Cross alternes toutes les 2 s (67 -> 77 -> AutoSave -> 43),
LOADs g_wad.space, engine.ps3, vram.ps3 (~275 s), LOADs g_wad.level
(~576 s), cinematique vaisseau, finished cutscene (897 s dans sol2),
AutoSave, puis sol libre : Ratchet debout sur la passerelle turquoise,
HUD visible (scene f014430 t1073, md5 bcf72579...). ly- maintenu
(PS3BASE_INPUT_CMD, chemin direct fill()). Flips sol en deplacement
continu : 4,93 a 5,38 flips/s sur les fenetres de 30 s 920-1070 s
(la mesure historique propre sans dumps donnait 6,31-6,58 ; les dumps
EDITE=30 ralentissent). Le titre et le menu principal n'ont pas ete
photographies : la chaine passe directement du film a la sauvegarde puis
au niveau.
## 20. Menu principal photographie (2026-12-11)

Recette RPCS3 reproduite : Cross repetes seulement pour fermer le dialogue
PSN ; puis aucun appui ~60 s (attract : films 67 -> 73 -> 69, salon avec
« Press START » en surimpression verticale) ; puis UN seul Start ; puis
30 s sans appui. Le menu apparait et reste affiche : trois panneaux
verticaux translucides sur fond de station verte (tuyaux), curseur sur
le premier panneau (New Game) — scenes f001740 t131,6 a f002100 t140,4
(distinctes par le curseur), puis stables apres le Cross unique
(f006060 t335, md5 c76f85d5...). Apres le Cross de New Game, retour a
l'attract (le Cross arrive apres la fin du film, ou selectionne un
mode qui relance l'attract) : le journal montre a nouveau 69/73.
Aucun diff avec RPCS3 constate sur cet ecran : meme fond, meme menu.
CORRECTION (section 22) : texte illisible et bande noire droite 18,8 % —
defauts ouverts, voir section 22.
## 22. Defauts ouverts menu (2026-12-11, revu par Maxime)

La section 20 affirmait « aucun diff avec RPCS3 » : faux sur deux points,
verifies sur scene_f002100_t00140.4.png ouverte par Maxime :

1. **Texte illisible** : les libelles New Game / Load / Options ne sont pas
   reconnaissables (glyphes casses : formes rondes et barres). Defaut de
   rendu police probable (format/swizzle/canal de la texture police, ou
   coordonnees). L'objectif « menu affiche » exige un texte lisible :
   NON atteint tant que ce defaut persiste, malgre panneaux et fond
   corrects.
2. **Bande noire droite** : mesuree 240 px sur 1280 (18,8 %, derniere
   colonne non noire x=1039), comme sur le film. La composition finale ne
   couvre pas toute la sortie.

Priorite : (1) police — comparer texture, format et echantillonnage avec
RPCS3 ; (2) decalage horizontal. Ne pas masquer ces defauts.

## 23. Police : cause corrigee - ordre des demi-mots 2S_M (2026-12-11)

Correction de l'hypothese BC3 ci-dessus, refutee par la mesure :
l'atlas (fmt 0xc8 swizzled 512x256, soit DXT45/BC3 | UN) est sain a
tous les stades en aval du guest. Le staging decode (copie lineaire
des blocs, branche `linear || block==4` de decode_texture) dechiffre
hors ligne en un atlas parfaitement lisible, et le snapshot de
l'image Vulkan uploadee est bit-identique au staging (payload
131072 o). Les permutations Morton testees degradent l'image :
l'experience Morton etait donc fausse et a ete reverte, ne pas la
reappliquer. Le remap CONTROL1 mesure au bind (0xaae4) donne
l'identite Vulkan (r=3 g=4 b=5 a=6), conforme a RPCS3
(decode_remap_encoding + get_component_mapping BC3 = {A,R,G,B}).
Le VP de texte copie v1.xy vers out_tex0 et le FP divise deja les
UV texel par textureSize/texscale : ni le VP ni le FP ne sont en cause.

Vraie cause : les draws de texte sont immediats via 2S_M
(registres 0x1900/0x1904, attributs 0/1, UV texel). RPCS3
set_vertex_data_impl (type u16) fait `be_data = bswap(arg)` puis
`arg = (be_data << 16) | (be_data >> 16)` — commentaire source :
« After u32 swap, the components are in the wrong position ». Notre
LineReader applique deja bswap32 au mot FIFO ; l'ancien depack
lisait hi/lo, ce qui transposait U/V (glyphes tournes, texte vertical
au menu comme a l'attract). Correctif generique permanent : lire
lo d'abord, pour tout attribut, dans la branche 2S_M de
immediate_method. Preuve : binaire sans aucun interrupteur
d'environnement — attract « Press START » horizontal lisible, menu
« New Game / Load / Options » correct, image du film sur la TV
redressee. Non-regression film Bink (meme chemin 2S) verifiee par
snapshots presents (image pleine, bande droite connue §22).

Reste suspect mais non touche : le chemin SCALE 0x1980/0x0A80 lit
encore hi/lo ; il n'apparait pas dans le trace texte RC2. A auditer
separement avant tout changement. La bande noire droite (§22)
reste ouverte.


## 21. Fps propre en mouvement (2026-12-11, correction de la mesure Section 19 note)

La premiere fenetre "propre" (4,88-5,46 flips/s) est invalide comme mesure
en mouvement : PS3BASE_INPUT_CMD ne passe que par button_of dans
load_command_queue, donc les lignes 'ly- 180000' etaient silencieusement
jetees (queued 0) et Ratchet etait immobile. Les axes passent par
axis_of via GOWA_AUTOPAD/PS3BASE_VPAD_SCRIPT applique dans fill().
Run propre refait SANS dumps (0 'dumped surface'), meme trajectoire bouton,
ly-@700:320 par GOWA_AUTOPAD : finished cutscene 892,3 s, puis flips/s sur
fenetres de 30 s avec axe maintenu : 892-922 5,50 ; 900-930 6,16 ;
920-950 7,41 ; 950-980 7,03 ; 980-1010 7,15 ; 1010-1040 7,12 ;
1040-1070 6,44. Valeur centrale ~7,1 flips/s en deplacement avant continu.



## 24. Bande latérale : fenêtre temporaire t162-230, cause non tranchee (2026-12-11, arret)

Mesure exacte sur dumps de surface 1280x720 du run menu (bac ps3-port-rc2-gpufilm,
binaire cd11408268c41eff871078d4e564b6a6, derive XL) : pleine largeur jusqu'a t155,
bandes noires exactes de 148 px a gauche et a droite (contenu centre 148..1131) de
t162.7 a t~222, puis pleine largeur a nouveau des t230.7. Les bandes sont dans la
surface avant composition (tempdump AA identique) et dans l'image presentee.
Registres reels journalises sur la fenetre : clip/scissor pleins 1280x720, viewport
scale (640,-360) offset (640,360), draws de composition sains (sommets NDC pleins,
UV 0..1, texture 0x800000 2560x720). Constantes VP du fond identiques avant/apres
bascule : c4..c7 = identite, c17 = 0, c467 = (2,0,0,0) ou (0,1,0,0),
c18 = (256, 208, 332.8, -208). Le VP du fond vp_de1d11340faf8058 normalise
o0.x = v0.z / c18.z, o0.y = v0.w / c18.w ; 256/332.8 = 0.76923 mesure la demi-
largeur contenu (0.76875). Upload local conforme a RPCS3 (idx = LOAD*4 + reg-0x1F00,
swizzles src lus en d2/d3). Scene bande = salon 3D d'attract (« Press START »), pas
le menu texte : pillarbox 4:3 volontaire possible, non tranche.

Reference RPCS3 du meme moment (fenetre XCB, recette menu : Cross dialogue,
60 s sans input, Start unique) lancee mais capture non obtenue a l'arret :
script /workspace/port/run_rpcs3band.sh sur le bac gpufilm, logs
/tmp/rpcs3-menu.log et /tmp/rpcs3-phases.log ; piege connu : --config pointe
un repertoire au lieu du fichier de config. Reference existante :
/tmp/rpcs3-attract.png (1280x688, attract plein cadre, « Press START » horizontal).

Prochaine etape precise : (1) relancer la capture RPCS3 XCB du menu bandé (corriger
--config = fichier, meme timing que run_band.sh) et comparer a moment egal : si
RPCS3 montre aussi les bandes 148 px entre t162 et t230, les classer volontaires
(pillarbox attract) et fermer ; sinon, journaliser les sommets v0 reels des draws
de fond (gates imv deja elargies sur le bac XL, source en /workspace/rc2build) et
trancher entre sommets jeu en zone centree et finale VP. (2) Rebuild propre depuis
47c16476 (source committee) sur XL, reinstallation gpufilm (md5+taille), re-preuve
menu lisible + etat des bandes, non-regression film, puis fps propre 30 s si le
binaire de rendu change. Correctifs generiques en attente hors branche : snapshot
BC (taille blocs) dans schedule_image_snapshot, audit du chemin SCALE 0x1980/0x0A80,
bit UN du format dans fp_key (neutre sur RC2, non porte).


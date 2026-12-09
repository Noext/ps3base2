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

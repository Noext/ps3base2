# FN-MAP — adresse PPU → module/fonction

But : nommer **immédiatement** le top 30 écrit par `ppuprof`, sans build ni run.

**Index.** `scripts/xbox-fn-map.py` lit `out-gta/ppu/*.cpp` : chaque
`void f_<8hex>(ppu::Context&, uint8_t*)` est défini dans `<module>_NNN.cpp`,
donc **le nom du fichier donne le module** (`gta_053.cpp` → gta,
`liblv2_000.cpp` → liblv2). 22 703 fonctions, 9 images, **0 désaccord**
fichier/plage (`--verify`). Plages = `images[]` de `table.cpp`, recoupées
avec `layout.txt`.

Un PC échantillonné n'est pas une entrée de fonction (`0x550b34`,
`0x2dc20c`) : l'outil rend la fonction qui le **contient** et l'offset,
`module/f_ENTREE+0xOFF`, plus le fichier. Hors plage → `inconnu` (compté) ;
`>= 0xffff0000` → `runtime` (helper hôte, pas de `f_*`).

    $ scripts/xbox-fn-map.py 0x1a6f4 0x550b34 0x2dc20c 0x2a9168 0x300054ec
    0x1a6f4     gta/f_0001a6f4              gta_000.cpp
    0x550b34    gta/f_00550480+0x6b4        gta_053.cpp
    0x2dc20c    gta/f_002db4a0+0xd6c        gta_028.cpp
    0x2a9168    gta/f_002a9110+0x58         gta_026.cpp
    0x300054ec  liblv2/f_3000545c+0x90      liblv2_000.cpp

Les trois adresses de contrôle tombent sur les fichiers attendus
(`grep -l "^void f_0001a6f4("` → `gta_000.cpp`, etc.). `--symbols-out`
produit la table `0xADDR nom` de `xbox-ppuprof-report --symbols`.

## Plages par module

`xbox-ppuprof-report.py --module-map docs/perf/FN-MAP.md` lit ce tableau :
c'est lui qui classe juste (avant, 0x34–0x37 tombaient dans « inconnu »).

| module | min | max |
| --- | --- | --- |
| gta | 0x10200 | 0x6fdb5c |
| liblv2 | 0x30000000 | 0x30013b68 |
| libsysmodule | 0x31000000 | 0x31008a68 |
| libsre | 0x32000000 | 0x3202e000 |
| libgcm_sys | 0x33000000 | 0x3300b730 |
| libfs | 0x34000000 | 0x3400fef0 |
| libvdec | 0x35000000 | 0x3502a500 |
| libsmvd2 | 0x36000000 | 0x36043100 |
| libspurs_jq | 0x37000000 | 0x3700ed00 |

| module | fonctions | 1re | fin .text |
| --- | --- | --- | --- |
| gta | 20082 | 0x10200 | 0x6fccb8 |
| liblv2 | 345 | 0x30000000 | 0x30013ac0 |
| libsysmodule | 195 | 0x31000000 | 0x31005f30 |
| libsre | 582 | 0x32000000 | 0x3202df2c |
| libgcm_sys | 262 | 0x33000000 | 0x3300ac74 |
| libfs | 479 | 0x34000000 | 0x3400fdd8 |
| libvdec | 474 | 0x35000000 | 0x3502a4a8 |
| libsmvd2 | 198 | 0x36000000 | 0x3603a4fc |
| libspurs_jq | 86 | 0x37000000 | 0x370066b4 |

## Les 30 fonctions les plus probables

Méthode reproductible : seeds = les 5 boucles d'attente connues ; zone =
seeds ∪ appelants directs ∪ appelés directs (85 fonctions) ; classement par
**fan-in statique** (nombre d'appelants), les 5 seeds étant forcés — un
helper très appelé revient plus souvent dans `top=`.

**`0x300054ec` n'est pas une entrée** : c'est le `syscall 97`
(lwmutex_lock) dans `liblv2/f_3000545c`. Son export
`sys_lwmutex_lock` = `0x30013e98` → stub `f_3000562c`, et **166 fonctions du
jeu** appellent l'import 101 qui y mène : le PC « stub » d'ACTIVE-WAIT est
une attente de verrou vue depuis le jeu, pas un calcul.

| entrée | module/fichier | fan-in | lien | signature |
| --- | --- | --- | --- | --- |
| `0x369f94` | gta/`gta_034.cpp` | 787 | appelé par 0x2db4a0 | compare `[r3+36]` puis liste `+4` |
| `0x42ffc8` | gta/`gta_042.cpp` | 293 | appelé par 0x550480 | prédicat `[obj+0x598]` |
| `0x3c1cd0` | gta/`gta_037.cpp` | 154 | appelé par 0x550480 | double garde → 0x761b8 |
| `0x3c4310` | gta/`gta_037.cpp` | 151 | appelé par 0x550480 | 9 floats, produits |
| `0x56eec` | gta/`gta_002.cpp` | 56 | appelant de 0x1a6f4 | boucle sur 0x7d0000 o |
| `0x46957c` | gta/`gta_044.cpp` | 52 | appelé par 0x550480 | teste `[obj+0x598]` → 0x3489c0 |
| `0x1a6f4` | gta/`gta_000.cpp` | 45 | **seed** | syscall 43 puis 141 (usleep) |
| `0x134b0` | gta/`gta_000.cpp` | 40 | appelant de 0x1a6f4 | constantes 0x780000, 12 appels |
| `0x64ac70` | gta/`gta_063.cpp` | 39 | appelé par 0x2a9110 | copie/memset (boucle octet) |
| `0x12704` | gta/`gta_000.cpp` | 34 | appelant de 0x1a6f4 | imports cellFsRead/Close |
| `0x13b14` | gta/`gta_000.cpp` | 33 | appelant de 0x1a6f4 | import cellFsOpen |
| `0x3000562c` | liblv2/`liblv2_000.cpp` | 26 | appelant de 0x3000545c | export lwmutex_lock |
| `0x3c284c` | gta/`gta_037.cpp` | 22 | appelé par 0x550480 | écrit (1.0, 0, 0) |
| `0x13620` | gta/`gta_000.cpp` | 21 | appelant de 0x1a6f4 | cellFsRead/Fstat |
| `0x413c08` | gta/`gta_041.cpp` | 18 | appelé par 0x2a9110 | lit le drapeau 0xaff9c0 |
| `0x613734` | gta/`gta_061.cpp` | 16 | appelé par 0x2a9110 | garde + format 0x750000 |
| `0x15124` | gta/`gta_000.cpp` | 11 | appelant de 0x1a6f4 | cellFsRead/Lseek |
| `0x2bac44` | gta/`gta_027.cpp` | 10 | appelé par 0x2db4a0 | 80 lignes, 5 appels |
| `0x34a9e8` | gta/`gta_033.cpp` | 9 | appelé par 0x550480 | 272 lignes, FPU |
| `0x3c2a3c` | gta/`gta_037.cpp` | 9 | appelé par 0x550480 | 9 lignes, 2 appels |
| `0x12a28` | gta/`gta_000.cpp` | 8 | appelant de 0x1a6f4 | cellFsRead/Lseek |
| `0x2b9ad0` | gta/`gta_027.cpp` | 7 | appelé par 0x2db4a0 | 182 lignes, FPU |
| `0x2bb7c4` | gta/`gta_027.cpp` | 6 | appelé par 0x2db4a0 | feuille, 23 lignes |
| `0x2bb888` | gta/`gta_027.cpp` | 6 | appelé par 0x2db4a0 | feuille |
| `0x2f8e38` | gta/`gta_029.cpp` | 6 | appelant de 0x2db4a0 | 170 lignes, 23 appels |
| `0x12638` | gta/`gta_000.cpp` | 5 | appelant de 0x1a6f4 | lit l'octet 0x7cacc1 |
| `0x2db4a0` | gta/`gta_028.cpp` | 5 | **seed** | remplit 0x2dfc00 de -1, 29 appels |
| `0x550480` | gta/`gta_053.cpp` | 2 | **seed** | switch sur l'u16 `+34`, 18 appels |
| `0x3000545c` | liblv2/`liblv2_000.cpp` | 1 | **seed** | lwarx/stwcx + syscall 97 |
| `0x2a9110` | gta/`gta_026.cpp` | 0 | **seed** | attache une ressource par id |

Lecture : 28 lignes sur 30 en `gta` (8 dans `gta_000`), 2 en
`liblv2`. Si le vrai `top=` ressemble à ça (≥ 25 fonctions de jeu
distinctes, part max < 15 %, aucune > 25 %), le PPU calcule — le seul
`liblv2` attendu est la file du verrou. Si `liblv2` dépasse 40 %, c'est
l'attente (règle `PPUPROF-REPORT`), pas ce tableau.

Régénérer : `scripts/xbox-fn-map.py --ranges` ; re-vérifier :
`--verify` (0 désaccord attendu). Aucun build, aucun run, aucune console.

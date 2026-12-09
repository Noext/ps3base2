# La découverte dynamique peut couper une fonction — et pourquoi la boucle ne convergeait pas

**Mesuré le 2026-12-09 sur R&C 2 HD (NPUA80644), lift 27 079 → 27 080, sur le
paquet PSN complet extrait (4,16 Go, 3 642 fichiers).**

Demande de départ : le port s'arrête à 0,33 s sur

    ppu: unknown indirect target 0x011a3f28 -- rc2+0x1193d28 (no lifted code)

et la boucle de découverte ne le récupère pas : `seeds_outside_functions()`
rejette un seed intérieur. Le patch devait laisser un seed **dynamique** couper
une fonction, en gardant le refus pour un seed **statique**.

## 1. Ce qui est réfuté

**0x011a3f28 n'est intérieur à aucune fonction liftée.** Il vaut
0x011a3a34+0x4f4, mais `explore()` s'arrête avant : la lift de base ne contient
littéralement aucune référence à 0x011a3f28 (`grep 0x11a3f28 lift/ppu/*.cpp`
ne renvoie rien), alors que `f_11a3a34` existe. Le test intérieur ne s'applique
donc pas, et le lifter **non patché** accepte ce seed dès qu'il arrive :
27 079 → 27 080, entrée `{0x11a3f28, f_011a3f28}` émise.

Les « 151 seeds intérieurs rejetés » observés sur cette image sont les seeds
**statiques** que `tools/static_seeds.py` produit (relocations, descripteurs)
— pas celui-là.

**La vraie raison pour laquelle la boucle ne converge pas** :
`tools/discover.sh:apply_seeds` écrit l'adresse découverte dans
`lift/gen/seeds/<image>.txt`, et `tools/static_seeds.py` réécrit ce même
fichier (`open(..., "w")`) au début de la lift que `apply_seeds` déclenche
juste après. Le seed est donc détruit avant d'être lu, à chaque tour. Mesuré :
par `apply_seeds` (donc par `gen/seeds/`) le compte ne bouge pas ; par
`lift/gen/indirect_seeds.txt` il passe à 27 080.

## 2. Le patch

- `analysis.seeds_outside_functions(img, seeds, log, allow_split)` : un seed
  intérieur présent dans `allow_split` est gardé et journalisé
  (`splitting function 0x… at 0x… (discovery)`) ; sinon le refus est inchangé.
- `analysis.discover(..., allow_split)` et `codegen.lift(..., allow_split)`
  transportent l'ensemble jusqu'au test, sans le perdre dans
  `sorted(set(mine + static_seeds))`.
- `codegen.main` calcule `allow_split = set(dyn) - set(static)`, c'est-à-dire
  **découverte dynamique uniquement** : un seed que le binaire énonce sur
  lui-même reste refusé, et le compte des rejets statiques est conservé.
- La coupe est sûre depuis les gardes du générateur : `goto()` (codegen.py:712)
  envoie hors fonction par `call_indirect`, le cas de table de sauts (805) ne
  garde que `t in f.insns` et laisse le reste à l'arme par défaut, `call()`
  (698) passe en indirect. Aucun `L_x` n'est plus émis sans être défini.

## 3. Mesures

| seed | canal | effet | fonctions |
|---|---|---|---|
| 0x011a3f28 | `gen/seeds/rc2.txt` (statique) | rejeté (comportement d'origine) | 27 079 |
| 0x011a3f28 | `gen/indirect_seeds.txt` (dynamique) | accepté, entrée émise | **27 080** |
| 0x011a3a38 (intérieur) | `gen/indirect_seeds.txt` | `splitting function 0x011a3a34 at 0x011a3a38 (discovery)` | **27 080** |
| 0x011a3a38 (intérieur) | `gen/seeds/rc2.txt` | `rejected (a landing pad, not an entry)` | 27 079 |

Contrôle d'abord, comme demandé : paquet complet extrait, monté en
`/dev_hdd0/game/NPUA80644`, relancé. Le crash **persiste** — même adresse, à
0,598 s au lieu de 0,33 s (les fichiers de données sont là ; le programme, lui,
s'arrête au même endroit). Le patch est donc bien le sujet.

Runs successifs, même site d'appel `lr=0x011a3654` à chaque fois :

| tour | seeds dans `indirect_seeds.txt` | fonctions | le run s'arrête sur |
|---|---|---|---|
| 0 — contrôle, données complètes | aucun | 27 079 | 0x011a3f28 (0,598 s) |
| 1 | 0x011a3f28 | 27 080 | **0x011a4038** |
| 2 | + 0x011a4038 | 27 081 | **0x011a3d0c** |

Chaque tour ajoute une fonction, le titre avance d'une adresse et aucune
adresse ne réapparaît : c'est la forme attendue d'une boucle qui converge sur
une séquence de dispatch. Le travail restant est le nombre de tours, plus une
propriété du lifter à corriger.

## 4. Deux casses de build rencontrées, et ce qu'elles disent

Reproduire le port a demandé de réparer deux choses qui n'ont rien à voir avec
le seed :

1. **`multiple definition of f_00029a38`** (`rc2_001.cpp` et
   `libvdec_001.cpp`). Les modules `fw/` doivent être **relocalisés** avant la
   lift : `tools/prx_relocate.py` avec les bases que le runtime leur donne
   (0x30000000 + i·0x1000000, dans l'ordre de `port.json` : liblv2 0x30,
   …, libspurs_jq 0x37). Avec les ELF bruts de `unself` (base 0 pour les huit
   modules), la lift place neuf images à 0 et deux d'entre elles émettent le
   même symbole — la lift monte alors à 27 155 fonctions, ce qui est le signe
   de la mauvaise configuration, pas d'un progrès. Relocalisée, elle redonne
   exactement 27 079.
2. **`0x-0000170` dans `table.cpp`** (landmarks `spurs-abort-*`) : un offset
   négatif imprimé en hexadécimal, qui ne compile pas. `codegen` ne donne plus
   de propriétaire à un landmark qui tombe **avant** l'entrée de sa fonction
   (la table exprime `entry+0x…`, elle ne sait pas dire « avant »). Le chemin
   n'est pas atteint une fois les modules relocalisés, mais l'émission était
   fausse.

## 5. Ce que le port doit changer (template en lecture seule)

`tools/discover.sh` doit déposer les adresses découvertes dans
`lift/gen/indirect_seeds.txt` (le canal que `static_seeds.py` ne réécrit pas),
ou `static_seeds.py` doit **fusionner** au lieu de tronquer. Sans l'un des
deux, chaque seed est perdu au moment même où il est appliqué — c'est la
raison structurelle pour laquelle la boucle ne convergeait pas, indépendamment
du test intérieur.

## 6. Reproduire

    R=/root/Dev/ps3-port-template/.work/rc2
    python3 /root/Dev/ps3base2/tools/prx_relocate.py /tmp/prx-layout.json $R/Game/fw $R/Game/fw-rel
    cd $R && PS3BASE=/root/Dev/ps3base2 ./tools/lift.sh          # 27 079
    printf '0x011a3f28 rc2\n' > $R/lift/gen/indirect_seeds.txt
    cd $R && python3 /root/Dev/ps3base2/recomp/ppu/codegen.py lift/images.json \
        /root/Dev/ps3base2/ref/nid_db.json lift/ppu                 # 27 080
    cd $R && ./tools/build.sh && ./tools/discover.sh --collect
# Carte de couverture apres les lifts libnet / libssl / librtc / libhttp / libsail

Verificateur. Rien n'a ete modifie : ni le depot, ni les ports, ni les binaires.
Toutes les valeurs ci-dessous sortent de `lift/ppu/table.cpp` et des ELF deja
poses par les lifts du 2026-12-11.

**Verdict en une ligne** : pour les trois ports, **les six modules sont en LLE
ferme** — chaque NID importe par l'EBOOT a une entree d'export sous le meme
module *et* son OPD pointe sur un corps reellement lifte (aucun symbole qui
resout dans le vide). Reste ouvert, hors du perimetre demande, les dependances
propres de `libsail` (cellPamf, cellDmux, cellAdec, cellVpost, cellApostSrcMini,
cellMp4, cellSailAvi), section 6.

---

## 1. Ce que la table declare, et ou

Sources : `lift/ppu/table.cpp` (`images[]`, `exports[]`), `lift/lle_layout.json`,
`lift/images.json`, `Game/fw/*.elf`.

| module Sony | image PRX | exporte (table) | dont sans nom de module | base RC2 | base SSX | base LEGO |
|---|---|---:|---:|---|---|---|
| `sys_net` | `libnet` | **100** | 5 | 0x35000000 | 0x35000000 | 0x35000000 |
| `cellSsl` | `libssl` | **114** | 2 | 0x3c000000 | 0x3c000000 | 0x3c000000 |
| `cellRtc` | `librtc` | **40** | 2 | 0x37000000 | 0x37000000 | 0x37000000 |
| `cellHttp` | `libhttp` | **181** | 2 | 0x3d000000 | 0x3d000000 | **0x3e000000** |
| `cellHttpUtil` | `libhttp` | **20** | (idem) | 0x3d000000 | 0x3d000000 | **0x3e000000** |
| `cellSail` | `libsail` | **137** | 4 | absent | absent | 0x3d000000 |

Les « sans nom de module » sont les exports a module vide de la PRX
(`module_start` 0xBC9A0086, `module_stop` 0xAB779874 et voisins), que le runtime
retrouve par NID sans nom (`runtime/src/lv2/prx.cpp:29`, `find_special_export`).
Ils ne comptent pas dans les 100/114/40/181/20/137.

`images[]` : 13 images liftées sur RC2 et SSX, **14 sur LEGO** (libsail en plus).
Les bases ci-dessus sont celles de `images[]`, c.-a-d. celles ou le runtime
charge reellement l'image ; `lle_layout.json` porte les memes valeurs pour les
cinq modules neufs.

---

## 2. Croisement des imports (console-map)

`docs/conformite/data/console-map.json` n'existe pas dans l'arbre principal
(`docs/conformite/` n'y contient que `audit/` et `scan/`) ; il a ete lu dans
`.agents/worktrees/unifie/docs/conformite/data/console-map.json`. Ses lignes
`games[jeu].rows` viennent de `tools/inventory.py`, c.-a-d. d'un dump de la table
d'imports de l'EBOOT — source independante du lift, ce qui est la condition pour
que ce croisement vaille quelque chose.

Contre-verification faite, et concordante au NID pres :

- `inv-ssx.json` et `inv-lego.json` existaient deja, et `tools/inventory.py`
  relance sur `ps3-port-rc2/Game/EBOOT.elf` (sortie
  `/tmp/opencode/work/carte2/inv-rc2.json`) donne exactement les lignes de la
  carte pour RC2 : `sys_net` 22, `cellSsl` 3, `cellRtc` 1, `cellHttp` 2,
  0 ailleurs, et l'ensemble des couples (module, NID) est identique.

Les nombres de l'enonce se lisent ainsi — deux vues differentes, il ne faut pas
les melanger :

| module | RC2 | SSX | LEGO | union des 3 | dont absents de notre HLE (chiffre de la carte) |
|---|---:|---:|---:|---:|---:|
| `sys_net` | 22 | 22 | 17 | **25** | **23** (les 2 autres : `sys_net_initialize_network_ex` 139A9E9B et `sys_net_finalize_network` B68D5625, implementes dans `runtime/src/hle/np.cpp`) |
| `cellSsl` | 3 | 3 | 3 | 3 | 3 |
| `cellRtc` | 1 | 8 | 2 | 8 | 4 |
| `cellHttp` | 2 | 6 | 20 | 20 | 20 |
| `cellHttpUtil` | 0 | 0 | 1 | 1 | 1 |
| `cellSail` | 0 | 0 | 37 | 37 | 37 |

Le « 23 » de l'enonce est donc bien le nombre d'imports `sys_net` que notre HLE
ne couvrait pas, pas le nombre d'imports du titre : l'union des trois EBOOT en
compte **25**. Le « 8/2/1 » de `cellRtc` est SSX/LEGO/RC2, le « 20/6/2 » de
`cellHttp` est LEGO/SSX/RC2.

### Methode de « couvert »

Un NID importe est couvert si les trois conditions tiennent :

1. le couple (module, NID) figure dans `exports[]` — c'est le *declare* ;
2. le NID figure aussi dans `imports[]` de la table (l'EBOOT le demande
   vraiment ; une entree d'export que personne n'importe ne prouve rien) ;
3. l'OPD de l'export, lu dans `lift/reloc/<image>.elf` a l'adresse indiquee,
   pointe sur une adresse presente dans `functions[]` — c'est le *corps*.

Le point 3 est celui qui coute cher si on l'oublie. L'adresse d'un export
(0x35021cc4, 0x3e00979c...) n'est pas du code : c'est un descripteur dans le
segment de donnees de la PRX, et le runtime le dereference
(`runtime/src/ppu_runtime.cpp:873` : `uint32_t code = ld32(base, e.opd);`).
Comparer cette adresse a `text_lo`/`text_hi` — ou a une fonction span — donne un
faux negatif. Sur les trois ports, **tous** les imports couverts ont un corps :

| port | module | imports | NID dans exports | corps lifte | codes distincts |
|---|---|---:|---:|---:|---|
| RC2 | sys_net / cellSsl / cellRtc / cellHttp | 22 / 3 / 1 / 2 | 22 / 3 / 1 / 2 | 22 / 3 / 1 / 2 | — |
| SSX | sys_net / cellSsl / cellRtc / cellHttp | 22 / 3 / 8 / 6 | 22 / 3 / 8 / 6 | 22 / 3 / 8 / 6 | — |
| LEGO | sys_net / cellSsl / cellRtc / cellHttp / cellHttpUtil / cellSail | 17 / 3 / 2 / 20 / 1 / 37 | idem | idem | 17 / 3 / 2 / 20 / 1 / 37 |

Derniere colonne : sur LEGO, les 37 `cellSail`, les 20 `cellHttp` et les 17
`sys_net` pointent sur 37, 20 et 17 adresses de code **distinctes** — ce n'est
pas 37 fois le meme stub.

### Imports internes des PRX liftées

`imports[]` ne contient pas que les imports du titre : chaque PRX liftée y
apporte les siens. C'est ce qui rend le lot coherent, et c'est aussi une
condition de fermeture :

- RC2 et SSX : 188 imports internes, **188 resolus** par la table
  (`libhttp` -> `cellSsl` 72, `sys_net` 20, `sys_fs` 13, `cellRtc` 5,
  `sysPrxForUser` 24 ; `libssl` -> `sys_net` 4, `cellRtc` 2, `sys_fs` 5,
  `sysPrxForUser` 24 ; `libnet` -> `sysPrxForUser` 19). `libhttp` depend de
  `libssl` et de `libnet` : les trois devaient entrer ensemble, ce qui explique
  la forme du lot.
- LEGO : 230/278. Les 48 restants sont dans `libsail` et sont traites en
  section 6.

---

## 3. Script reproductible

`/tmp/opencode/work/carte2/couverture.py` (md5 `7eff1ddbbec7cd6313d55f616169fb36`).
Lecture seule. `./couverture.py --json` pour la version machine. Code de retour
0 si tous les imports du titre sont couverts.

Sortie complete (`./couverture.py > sortie.txt`, rc=0) :

```text
table LLE   : <port>/lift/ppu/table.cpp
console-map : /root/Dev/ps3/moteur/ps3base2/.agents/worktrees/unifie/docs/conformite/data/console-map.json

== ps3-port-rc2  (jeu rc2)  13 images liftées
   module        image    base        fw          decl. imports  NID corps
   sys_net       libnet   0x35000000  0x0           100      22   22    22
   cellSsl       libssl   0x3c000000  0x0           114       3    3     3
   cellRtc       librtc   0x37000000  0x0            40       1    1     1
   cellHttp      libhttp  0x3d000000  0x0           181       2    2     2
   cellHttpUtil  libhttp  0x3d000000  0x0            20       0    0     0
   imports internes des PRX liftées :
     -> cellRtc              7/7
     -> cellSsl             72/72
     -> sysPrxForUser       67/67
     -> sys_fs              18/18
     -> sys_net             24/24

== ps3-port-ssx  (jeu ssx)  13 images liftées
   module        image    base        fw          decl. imports  NID corps
   sys_net       libnet   0x35000000  0x0           100      22   22    22
   cellSsl       libssl   0x3c000000  0x0           114       3    3     3
   cellRtc       librtc   0x37000000  0x0            40       8    8     8
   cellHttp      libhttp  0x3d000000  0x0           181       6    6     6
   cellHttpUtil  libhttp  0x3d000000  0x0            20       0    0     0
   imports internes des PRX liftées :
     -> cellRtc              7/7
     -> cellSsl             72/72
     -> sysPrxForUser       67/67
     -> sys_fs              18/18
     -> sys_net             24/24

== ps3-port-lego-avengers  (jeu lego)  14 images liftées
   module        image    base        fw          decl. imports  NID corps
   sys_net       libnet   0x35000000  0x0           100      17   17    17
   cellSsl       libssl   0x3c000000  0x0           114       3    3     3
   cellRtc       librtc   0x37000000  0x0            40       2    2     2
   cellHttp      libhttp  0x3e000000  0x0           181      20   20    20
   cellHttpUtil  libhttp  0x3e000000  0x0            20       1    1     1
   cellSail      libsail  0x3d000000  0x0           137      37   37    37
   imports internes des PRX liftées :
     -> cellAdec             0/8    RESTANTS=8
     -> cellApostSrcMini     0/5    RESTANTS=5
     -> cellDmux             0/13   RESTANTS=13
     -> cellMp4              0/1    RESTANTS=1
     -> cellPamf             0/16   RESTANTS=16
     -> cellRtc              7/7
     -> cellSailAvi          0/1    RESTANTS=1
     -> cellSpurs            4/4
     -> cellSsl             72/72
     -> cellSysmodule        4/4
     -> cellVpost            0/4    RESTANTS=4
     -> libvdec             10/10
     -> sysPrxForUser       86/86
     -> sys_fs              23/23
     -> sys_net             24/24

== totaux, tous ports
   sys_net       imports=61   couverts=61   restants=0
   cellSsl       imports=9    couverts=9    restants=0
   cellRtc       imports=11   couverts=11   restants=0
   cellHttp      imports=28   couverts=28   restants=0
   cellHttpUtil  imports=1    couverts=1    restants=0
   cellSail      imports=37   couverts=37   restants=0

== NOTES
   - module cellHttp : base differente selon le port : ps3-port-lego-avengers=0x3e000000, ps3-port-rc2=0x3d000000, ps3-port-ssx=0x3d000000
   - module cellHttpUtil : base differente selon le port : ps3-port-lego-avengers=0x3e000000, ps3-port-rc2=0x3d000000, ps3-port-ssx=0x3d000000
== ANOMALIES : aucune (base non nulle, unique, hors du texte du titre)
```

(Le bloc ci-dessus est la sortie de `sortie.txt`, moins les lignes
`NON RESOLU <nid> <nom>`, coupees ici et resumees en `RESTANTS=n`. Le fichier
`/tmp/opencode/work/carte2/sortie.txt` les donne, 4 par module puis
« ... et N autres ».)

---

## 4. Tableau final

| module | port | imports | couverts | restants | verdict |
|---|---|---:|---:|---:|---|
| `sys_net` | RC2 | 22 | 22 | 0 | **LLE ferme** |
| `sys_net` | SSX | 22 | 22 | 0 | **LLE ferme** |
| `sys_net` | LEGO | 17 | 17 | 0 | **LLE ferme** |
| `cellSsl` | RC2 | 3 | 3 | 0 | **LLE ferme** |
| `cellSsl` | SSX | 3 | 3 | 0 | **LLE ferme** |
| `cellSsl` | LEGO | 3 | 3 | 0 | **LLE ferme** |
| `cellRtc` | RC2 | 1 | 1 | 0 | **LLE ferme** |
| `cellRtc` | SSX | 8 | 8 | 0 | **LLE ferme** |
| `cellRtc` | LEGO | 2 | 2 | 0 | **LLE ferme** |
| `cellHttp` | RC2 | 2 | 2 | 0 | **LLE ferme** |
| `cellHttp` | SSX | 6 | 6 | 0 | **LLE ferme** |
| `cellHttp` | LEGO | 20 | 20 | 0 | **LLE ferme** |
| `cellHttpUtil` | LEGO | 1 | 1 | 0 | **LLE ferme** |
| `cellSail` | LEGO | 37 | 37 | 0 | **LLE ferme** pour le titre — **partiel** pour le module (section 6) |

« LLE ferme » veut dire : ferme **du point de vue de la table**, c.-a-d. que plus
aucun import de ces modules ne retombe sur le HLE ni sur un refus. Cela ne dit
rien du chargement ni de l'execution (section 7).

---

## 5. Bases : rien a 0, aucun partage, mais une convention mixte

Reponses directes a la question posee :

- **Aucun module n'a une base 0 dans la table.** Aucune base n'est partagee par
  deux images d'un meme port, aucune plage de code n'en chevauche une autre, et
  aucune image ne descend sous l'extension texte du titre (RC2 0x0122659c,
  SSX 0x01a96d38, LEGO 0x01b82918 ; le premier module est a 0x35000000).
  Verifie mecaniquement par le script.
- **En revanche, cinq modules de firmware arrivent a la base 0** dans
  `Game/fw/` : `libnet`, `libssl`, `librtc`, `libhttp`, `libsail` (contre
  `liblv2` 0x30000000, `libsre` 0x32000000 &co., qui arrivent deja places).
  C'est normal : ce sont eux que `tools/lift.sh` reloge.
- **`cellHttp`/`cellHttpUtil` ont deux bases selon le port** : 0x3d000000 sur
  RC2 et SSX, 0x3e000000 sur LEGO. Ce n'est pas un conflit : sur LEGO, 0x3d000000
  est pris par `libsail`. La consequence a retenir : le `libhttp` lifté de LEGO
  n'a pas les memes adresses que celui des deux autres ports ; on ne peut pas
  echanger les tables, ni comparer deux dumps d'adresses entre ports sans
  rebaser.

### Un mecanisme a connaitre avant de toucher aux bases

Pour les **huit modules anterieurs**, la base de la table vaut exactement

    base_table = base(Game/fw/<module>.elf) + base(lift/lle_layout.json)

verifie sur les 8 et sur les 3 ports (ex. liblv2 0x30000000 + 0x30000000 =
0x60000000 ; libvdec 0x35000000 + 0x3a000000 = 0x6f000000). Autrement dit
`prx_relocate` **ajoute** la base cible a une image qui en a deja une, et
`tools/lift.sh` passe **tous** les modules (`for im in images[1:]`, apres le
garde `if stale:`), pas seulement ceux a la base 0. Le commentaire du script
dit l'inverse (« a module already relocated is used as given »).

Trois consequences, dans l'ordre d'importance :

1. Le resultat reste coherent — l'image entiere est decalee du meme delta, donc
   les pointeurs internes pointent au bon endroit — mais il est **accidentel**.
   Ce qui evite la collision aujourd'hui, c'est cette arithmetique :
   `Game/fw/libvdec.elf` est a **0x35000000**, la ou `libnet` vient d'etre
   place, et `Game/fw/libspurs_jq.elf` est a **0x37000000**, la ou vient
   `librtc`. Si le garde `stale` etait respecte (comportement annonce par le
   commentaire), `libvdec` et `libnet` se superposeraient.
2. Le log du lift **nomme une base fausse** pour ces huit modules : il affiche
   la base demandee (`liblv2 base 0x30000000`) avec un toc qui la contredit
   (`toc 0x6001c620`, hors de ses propres segments). Les cinq modules neufs,
   eux, sont loggues juste (`libnet base 0x35000000 toc 0x3502a0d0`).
3. `lle_layout.json` decrit donc une intention et non le placement reel pour
   ces huit modules. Quiconque lit ce fichier pour retrouver une adresse se
   trompera d'un facteur 2 sur liblv2/libsre/libsmodule/gcm/fs, et d'un delta
   variable sur vdec/smvd2/spurs_jq.

Point mineur du meme genre : `images[].entry` vaut 0 pour `libssl`, `librtc`,
`libhttp` (et `libsre`, deja avant) ; `toc`, lui, est renseigne partout
(0x3c063480, 0x3700c5f0, 0x3e043860). Seul `images[lv2].entry` est lu par le
runtime (`wasm_entry.cpp:148`), donc un `entry` nul sur une PRX ne change rien.
Les deux seuls usages de `toc` sont des diagnostics derriere `PS3BASE_TOC_TRACE`
(`ppu_runtime.cpp:482` et `:668`) : pas d'effet sur l'execution.

---

## 6. Hors perimetre demande, mais a ne pas perdre

`libsail` est le seul module du lot dont les dependances propres ne sont pas
satisfaites : il importe **48 fonctions de modules qui ne sont pas dans la
table**, et notre runtime n'en implemente aucune (`grep cellPamf|cellDmux|cellAdec|cellVpost`
sur `runtime/` de l'arbre principal : rien) :

| module importe par libsail | NID | present dans la table | HLE arbre principal |
|---|---:|---|---|
| `cellPamf` | 16 | non | non (existe dans 2 worktrees : `unifie`, `hle-conformite`, `runtime/src/hle/cellPamf.cpp`, pas fusionne) |
| `cellDmux` | 13 | non | non |
| `cellAdec` | 8 | non | non |
| `cellVpost` | 4 | non | non |
| `cellApostSrcMini` | 5 | non | non (5 NID sans nom) |
| `cellMp4` | 1 | non | non (NID sans nom) |
| `cellSailAvi` | 1 | non | non (NID sans nom) |

Le titre LEGO lui-meme importe 8 fonctions `cellPamf` (ligne `cellPamf 8/8` de
la carte pour le jeu), donc ce n'est pas seulement un besoin interne de
`libsail`. Les 7 NID sans nom (cellApostSrcMini, cellMp4, cellSailAvi) sont les
plus genants : `resolve()` ne peut pas les rattraper par nom
(`ppu_runtime.cpp:196`) ; ils suivent donc le chemin commun des imports non
implementes — une ligne `unimplemented <module>::?` (une seule fois par slot),
puis `ctx.gpr[3] = 0` (`ppu_runtime.cpp:948-953`). Le titre lit un succes la ou
rien n'a tourne.

Ce constat ne change pas le verdict des six modules demandes : il dit que le
chemin lecture video de LEGO s'arretera sur ces symboles, pas sur `cellSail`.

---

## 7. Ce que ce document ne prouve pas

- **Le chargement.** La table etant ferme, `resolve()` exige encore
  `loader::image_loaded(image)` (`ppu_runtime.cpp:190`), et le runtime ne charge
  au demarrage que le titre et liblv2 (`main.cpp:315`) ; les PRX passent par
  `sys_prx_load_module` (`runtime/src/lv2/prx.cpp:41`). Que le titre demande bien
  ces modules, et que le fichier demande resolve sur l'image liftée, se lit dans
  un log de run, pas ici.
- **Le HLE est desormais court-circuite** pour ces six modules : `resolve()`
  cherche dans `exports[]` avant `hle::find`, donc les six handlers `sys_net` de
  `runtime/src/hle/np.cpp` (dont `initialize_network_ex`, un des 2 que la carte
  comptait comme couverts) ne sont plus atteints sur ces ports. C'est le sens
  voulu du lot, mais le chiffre `ours` de la carte n'a plus de sens pour eux.
- **Le build et le run.** Rien n'a ete compile ni lance : ni `ninja`, ni le jeu,
  ni le verrou machine. Les lifts sont lus tels quels (logs `lift: done`, et
  `gatekeeper` rendu au `machine_lock` dans les quatre logs).

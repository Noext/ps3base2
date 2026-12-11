# Conformite -- la methode clean room

Ce dossier decrit l'ecart entre ce que la console PS3 repond et ce que notre
runtime repond, puis le reduit. La regle de licence est absolue et elle ne
souffre pas d'exception de commodite :

> **RPCS3 (GPLv2) est lu comme documentation du comportement. Aucun code n'en
> est repris.** Ni fonction, ni bloc, ni structure recopiee ligne a ligne, ni
> commentaire, ni traduction mecanique. Notre runtime est en MIT ; une ligne de
> GPLv2 qui entre dans un fichier MIT contamine tout le fichier.

La difference est celle entre **savoir ce que la console repond** et **copier
la facon dont RPCS3 le calcule**. Le premier est un fait d'interface -- comme
la valeur de `CELL_SAVEDATA_ERROR_NODATA` ou la taille de
`CellVideoOutDeviceInfo`. Le second est du code.

## 1. Les deux roles

Un meme agent ne fait jamais les deux sur le meme sujet.

### Lecteur

Lit RPCS3 et les pages publiques (psdevwiki, SDK headers) et ecrit une
**fiche de comportement** en francais, dans `docs/conformite/scan/` :

- un tableau entree -> sortie attendue, cas limites, codes d'erreur, ordre des
  callbacks, champs ecrits dans les structures de l'appelant ;
- pour chaque fonction : etat `implemented` / `stub` / `partial` / `absent`,
  et une phrase ;
- un en-tete qui **cite ses sources** : chemin du fichier RPCS3 et nom de la
  fonction consulte, plus la page psdevwiki si elle a servi ;
- la mention « comportement seulement, aucun code repris ».

Le lecteur ne propose pas d'implementation et n'edite pas `runtime/`.

### Implementeur

Ne lit **pas** RPCS3. Travaille a partir de la fiche seule, dans notre style :

1. si la logique est testable hors runtime, elle va dans un en-tete
   `runtime/src/hle/<module>_hle.h` en constantes et fonctions pures, comme
   `cellgame_hle.h`, `savedata_hle.h`, `sysutil_hle.h` ;
2. le handler `HLE_FUNC(module, nom)` appelle cette logique ;
3. un test `tests/<sujet>.cpp` la conduit par le meme en-tete, sans donnee de
   jeu, sans GPU, sans reseau, et chaque `CHECK` porte le numero de la fiche
   qu'il protege.

Si la fiche manque un cas, l'implementeur revient vers le lecteur -- il ne va
pas « voir dans RPCS3 » lui-meme. C'est la seule facon de garantir qu'aucune
ligne n'a fait le trajet.

## 2. Ce qui est un fait d'interface

Citable directement, sans fiche :

| fait | exemple |
| --- | --- |
| constante d'erreur | `CELL_GAME_ERROR_BROKEN = 0x8002cb05` |
| taille et ordre des champs d'une structure du SDK | `CellVideoOutDeviceInfo` = 0x1C8 octets |
| numero et nom d'un syscall lv2 | 801 = `sys_fs_open` |
| NID d'un export | `0x2CB51F0D` = `cellFsOpen` |
| numero de methode RSX | `NV4097_SET_SURFACE_FORMAT` = 0x88 |
| numero de commande MFC | `MFC_PUT_CMD` = 0x20 |
| valeur d'enum d'un flag | `CELL_FS_O_CREAT` |

Ces faits sont dans `docs/conformite/data/console-map.json`, produits par
`tools/conformite_map.py`. Ce fichier est un **relevé de noms et d'etats**,
pas du code.

## 3. Ce qui exige une fiche

Tout ce qui est une decision de comportement : quel code renvoyer dans quel
cas, dans quel ordre appeler les callbacks, ce qu'il faut ecrire dans une
structure de sortie quand une ressource manque, ce qui est un succes legitime
et ce qui est un faux succes.

Le piege a eviter est connu et documente : un `CELL_OK` renvoye par quelque
chose qui n'a pas tourne est un mensonge qui remonte loin du cause. Mais
l'inverse est aussi une faute : refuser ce que la console accepte (voir
`AGENTS.md`, « An implemented syscall answers what the console answers »).

## 4. Le pipeline

```
RPCS3 (lecture seule)          fiche de comportement           notre HLE + test
        |                              |                              |
   sous-agent lecteur  ------->  docs/conformite/scan/*.json  --->  sous-agent implementeur
        |                              |                              |
   noms, NIDs, etats        phrases, ordre, codes             header pur + handler + CHECK
        \_____________________ tools/conformite_map.py ______________________/
                                       |
                          docs/conformite/00-inventaire.md
                          docs/conformite/01-ecarts.md
```

`00-inventaire.md` et `data/console-map.json` sont **generes**, jamais ecrits
a la main :

```
python3 tools/conformite_map.py \
  --lle-table /root/Dev/ps3/ports/ps3-port-rc2/lift/ppu/table.cpp \
  --game rc2=/tmp/opencode/inv/rc2.json --game ssx=... --game lego=... --game gta=...
```

Les tables d'imports viennent de `tools/inventory.py`, qui lit un EBOOT et
ecrit un JSON de NIDs. Aucune donnee de jeu ne sort de la : ni contenu, ni
cle, ni `.rap`/`.rif`.

## 5. Classement des ecarts

| classe | sens |
| --- | --- |
| bloquant probable | empeche le boot, la sauvegarde ou le premier ecran |
| douteux | passe, mais avec un etat faux qui ressortira plus loin |
| cosmetique | visible seulement a l'ecran ou dans un log |

L'ordre des corrections suit l'usage mesure (nombre de nos jeux qui importent
le module) puis le risque. Un module qu'aucun de nos jeux n'importe reste
dans la carte, en section 7 de l'inventaire, pour qu'un prochain portage ne
decouvre pas le manque en pleine session.

## 6. Commit

Un service par commit, sur la branche `hle-conformite`, message au format :

```
<module>: <ce qui change, en une ligne imperative>

Fiche: docs/conformite/scan/<fichier>.json
Test:  tests/<fichier>.cpp (<n> verifications)
Ecart: <bloquant probable|douteux|cosmetique> -- <phrase>
```

Le test passe avant le commit. Pas de push : les agents des jeux
cherry-pickent.

## 7. Ce qu'on ne fait jamais

- lire `Game/` d'un port pour y chercher du contenu ;
- mettre une cle, un `.rap`, un `.rif`, un fichier de jeu dans un document,
  un log ou un commit ;
- copier un commentaire RPCS3, meme court : les commentaires de RPCS3
  expliquent son architecture, pas la console ;
- comparer un descripteur `.opd` a une borne de code : un descripteur est une
  donnee qui contient l'adresse ;
- conclure sur un sous-agent sans avoir lu sa fiche en entier.

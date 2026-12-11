# cxml -- sources d'interface disponibles sur cette machine

Recherche faite le 2026-12-11, lecture seule, aucun build. Objet : trouver un
en-tete `cxml.h` d'origine SDK (ou une doc publique recopiee) pour les codes
d'erreur et les tailles que `cxml.json` refuse de deviner.

## 1. Perimetre reellement fouille

| Chemin | Etat |
|---|---|
| `/root/Dev/ps3/refs/rpcs3` (HEAD `eee3f0f7`, 2026-11-05) | present, fouille |
| `/root/Dev/ps3/refs/*` (28 clones : ps3recomp, dod3-recomp, jdc-ps3recomp, ratchet-tod, soi-jxck, project-pyrrhus, project-vekta, midway, port-*, ps2sdk, `_untrusted/`, ...) | fouilles |
| `/root/Dev/ps3/moteur/ps3base2/refs` | **lien casse** : pointe vers `/root/Dev/ps3base/refs`, qui n'existe pas ; c'est `/root/Dev/ps3/refs` qu'il faut utiliser |

Commandes :

```
timeout 120 rg --files /root/Dev/ps3/refs | rg -i 'cxml'
timeout 120 rg -l -i 'cxml' /root/Dev/ps3/refs
timeout  90 rg -n -e 'CXML_E' -e 'sysutil_cxmlutil' -e 'cxmlutil' /root/Dev/ps3/refs
```

## 2. Resultat : aucun header cxml

`rg --files ... | rg -i cxml` ne rend **aucun fichier**. Aucun `cxml.h`, aucun
`sysutil_cxmlutil.h`, aucun `cell/sysutil/` d'origine SDK.

Les six `libs/system/cellSysutil.h` des depots de recompilation
(`ps3recomp`, `dod3-recomp`, `jdc-ps3recomp`, `ratchet-tod`, `soyjxck-ps3recomp`,
`project-pyrrhus/third_party/ps3recomp`) contiennent **zero** occurrence de
`cxml` : ce sont des en-tetes de fonctions C de cellSysutil, pas la partie C++.

`rg 'CXML_E'` sur tout `refs/` : **aucun resultat**. Aucune constante nommee,
aucune taille, aucun `enum cxml::AllocationType` n'existe dans les depots
accessibles.

## 3. Ce qui existe : la surface seule

### 3.1 `rpcs3/rpcs3/Emu/Cell/Modules/cellSysutil.cpp`

- lignes **1024-1209** : les 31 fonctions `cxml::*`, `cxmlutil::*` et
  `sysutil_cxmlutil::*`, une par symbole, corps unique
  `UNIMPLEMENTED_FUNC(cellSysutil); return CELL_OK;`.
- lignes **1281-1316** : les 31 `REG_FUNC(cellSysutil, <nom mangla>)`.

Aucune de ces fonctions n'ecrit de sortie, ne lit d'entree, ni ne teste un
argument. Elles ne donnent donc **aucune semantique** : ni valeur de retour
autre que `CELL_OK` (0), ni taille de structure, ni valeur d'enum.

### 3.2 `rpcs3/rpcs3/Emu/Cell/Modules/sceNp.cpp`

8 fonctions `_sce_np_sysutil_*` (lignes 7449-7502, enregistrees 7740-7748), toutes
en `sceNp.todo(...) ; return CELL_OK;`. Elles ne font que confirmer les types
deja lisibles dans le mangling :

```
_Z27_sce_np_sysutil_send_packet(int, cxml::Document&)
_Z31_sce_np_sysutil_send_packet_sub(int, cxml::Document&)
_Z33_sce_np_sysutil_send_empty_packet(int, sysutil_cxmlutil::FixedMemory*, char const*, char const*)
_Z36_sce_np_sysutil_recv_packet_fixedmem(int, sysutil_cxmlutil::FixedMemory*, cxml::Document&, cxml::Element&)
_Z40_sce_np_sysutil_recv_packet_fixedmem_sub(int, sysutil_cxmlutil::FixedMemory*, cxml::Document&, cxml::Element&)
_Z27_sce_np_sysutil_recv_packet(int, cxml::Document&, cxml::Element&)
_Z29_sce_np_sysutil_cxml_set_npid(cxml::Document&, cxml::Element&, char const*, SceNpId const*)
_Z32_sce_np_sysutil_cxml_prepare_doc(sysutil_cxmlutil::FixedMemory*, cxml::Document&, char const*, cxml::Element&, char const*, int)
```

Interet : la forme `(int, FixedMemory*, ...)` et le `char const*` + `int` final de
`prepare_doc` confirment qu'un pool et une taille sont fournis par l'appelant,
mais **la taille reste inconnue** (aucun `sizeof` n'apparait).

### 3.3 Seule autre trace dans RPCS3

`cellSysutil.h` lui-meme : **aucune** occurrence de `cxml`. La famille cxml n'y
est pas declaree ; elle n'existe que comme chaines mangla dans le `.cpp`.

## 4. Constantes relevees

| Nom | Valeur | Source |
|---|---|---|
| `CELL_OK` | `0` | seule valeur renvoyee par les 31 + 8 stubs |

Rien d'autre. Pas de `CXML_E*`, pas de `CXML_ERROR_*`, pas de taille de buffer,
pas de valeur d'`AllocationType`, pas de magic par defaut.

## 5. Ce que `cxml.json` fournit deja

- les **31 noms mangla** et leurs **NID** (calcules par `ppu_generate_id`, donc
  exacts tant que le nom ne change pas) ;
- l'**arite et les types** deduits du mangling (donc fiables : `Element&`,
  `char const*`, `int*`, `float*`, `char**`, `unsigned*`, `FixedMemory*`) ;
- l'**ABI** (Itanium : `this` en r3, retour en r3) et l'ordre d'appel suppose.

C'est suffisant pour implementer l'arbre, le parseur et le parcours.

## 6. Verdict

**Il manque les codes d'erreur.** Les depots accessibles ne contiennent aucun
en-tete cxml, donc :

- **de quoi implementer** : la surface complete (31 + 8 symboles), les
  signatures, le contrat de parcours first-child/next-sibling, la serialisation ;
- **ce qui manque** : toute constante d'erreur (`CXML_E_*`), toute taille de
  structure/pool, les valeurs de `cxml::AllocationType`, et le comportement exact
  de `CreateFromBuffer` sur un buffer invalide.

Consequence pratique : un handler peut renvoyer `CELL_OK` sur succes et un code
d'erreur **provisoire et loggue** (ex. `CELL_EINVAL`) sur echec de parse, mais il
ne peut pas pretendre reproduire la console tant que ces valeurs ne sont pas
relevees ailleurs. Deux pistes, non verifiees ici :

1. la table d'exports du `cellSysutil.sprx` du firmware de l'utilisateur (les
   noms mangla y figurent, mais pas les constantes d'en-tete) ;
2. les pages publiques (psdevwiki `cxml`, documentation `cellSysutil`), a
   **consulter** avant citation -- aucune valeur n'est reprise de memoire ici.

Tant que ces codes ne sont pas etablis, la regle « jamais un faux succes »
s'applique : un parse qui echoue doit renvoyer un code non nul et nommer
l'echec dans le log, jamais `CELL_OK`.

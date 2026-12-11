# Audit — les 19 refus nommés de `cellFiber`

Commit audité : **`5924db5d`** — `cellFiber: 19 exports repondent ENOSYS au lieu
d'un faux CELL_OK`. Fichier : `runtime/src/hle/cellFiber.cpp` (802 lignes dans ce
commit ; le bloc ajouté occupe **763-802**). Référence : `docs/conformite/scan/fiber-exports.json`
(`absent` = 20 entrées, `counts.refusals_proposed` = 19, `extra.exports` = les 20
avec, pour chacune, le refus proposé ou `null`).

Aucun code n'a été modifié par cet audit. Les vérifications sont des commandes,
citées avec leur sortie.

## Verdicts

| # | Point | Verdict | Ligne |
|---|---|---|---|
| 1 | Les 19 noms sont-ils ceux de la fiche, sans faute de frappe | **VÉRIFIÉ** | 784-802 |
| 2 | Macro au bon endroit, `hle::ret` correct à cet endroit | **VÉRIFIÉ** | 761, 777-782, 780 |
| 3 | Les deux exports non refusés sont absents de la liste | **FAUX** | 801 (et 769-772) |
| 4 | `hle::Reg` après fermeture du namespace, nom `cellFiber` | **VÉRIFIÉ** | 782, 759 |
| 5 | `0x80010003` est bien `CELL_ENOSYS`, pas un code inventé | **VÉRIFIÉ** (valeur) / réserve | 774 |

Un seul point est faux, et il l'est d'une façon qui ne casse rien à l'exécution :
c'est la prose du commit qui contredit son propre code. Le reste tient.

---

## 1. Les 19 noms — VÉRIFIÉ

Comparaison ensembliste, par nom exact, entre les invocations de la macro et les
20 entrées `absent` de la fiche :

```
refusals registered: 19 unique: 19
dups: []
refusals - fiche.absent : []
fiche.absent - refusals : ['_cellFiberPpuUtilWorkerControlAttributeInitialize']
refusals - console_map  : []
hlefunc  - console_map  : ['cellFiberPpuDeleteFiber']
total covered names: 47
console exports not covered: ['_cellFiberPpuUtilWorkerControlAttributeInitialize']
```

- Les 19 noms enregistrés sont **exactement** les 19 noms de la fiche pour
  lesquels `extra.exports[].refusal` vaut `CELL_ENOSYS`. Aucune faute de frappe,
  aucun doublon, aucun nom hors `console-map.json modules.cellFiber`.
- **Noms de la fiche absents du fichier** : un seul,
  `_cellFiberPpuUtilWorkerControlAttributeInitialize` — et c'est l'exception
  voulue (point 3).
- **Noms du fichier absents de la fiche** : aucun parmi les 19. Sur l'ensemble du
  fichier, il en existe un : `cellFiberPpuDeleteFiber`
  (`HLE_FUNC`, ligne 452), qui n'est pas un des 47 exports ; la fiche le classe
  déjà en code mort dans `extra.exports[].note`. Antérieur au commit, non
  introduit ici.
- Le piège de relecture à connaître :
  `cellFiberPpuUtilWorkerControlCheckFlags` (795) et `cellFiberPpuCheckFlags`
  (802) se ressemblent mais sont deux exports distincts (`0xEA6DC1AD` /
  `0xF6C6900C`). Les deux sont corrects ; ne pas « corriger » l'un en croyant à
  un doublon.

Une faute de frappe aurait été silencieuse, et c'est ce qui rend ce point le
seul qui méritait une comparaison machine : la résolution se fait par
`(module, nom)`, la clé étant la chaîne littérale (voir point 4), et un nom
inconnu ne produit aucune erreur — il retombe simplement sur l'ancien
comportement.

## 2. Emplacement de la macro et `hle::ret` — VÉRIFIÉ

- Le bloc est **hors du namespace `hle`** : `}  // namespace hle` ferme ligne
  **761**, la macro est définie lignes **777-782**, les 19 invocations lignes
  784-802. C'est le bon endroit, et l'alternative (dedans) aurait été équivalente
  ici : `hle::Reg` est un constructeur déclaré dans `runtime/include/runtime/hle.h:12`
  et **défini hors ligne** dans `runtime/src/ppu_runtime.cpp:84-86`, et
  `registry()` est un singleton de fonction (`ppu_runtime.cpp:77-80`). Aucun
  risque d'ordre d'initialisation statique : la map existe au premier
  enregistrement, et `find()` n'est appelé qu'à la résolution des imports, bien
  après. Fermer le namespace ne change donc rien.
- **`hle::ret` est le bon appel** : `inline void ret(ppu::Context&, int64_t)`
  déclaré dans `namespace hle` (`runtime/src/hle/common.h:17`), inclus ligne 39,
  donc visible et qualifiable à cet endroit. C'est exactement la fonction que les
  27 handlers du namespace utilisent (`ret(ctx, CELL_FIBER_ERROR_INVAL)`).
- La signature produite par la macro, `void(ppu::Context&, uint8_t*)`, est
  `hle::Fn` (`runtime/include/runtime/hle.h:9`).
- Preuve de compilation, reproduite sur cette machine :

  ```
  $ g++ -std=c++20 -fsyntax-only -Iruntime/include -Iruntime/src -Iruntime/src/hle \
        -Iruntime/src/lv2 -Iout-rdr/gen -Iout-rdr/ppu -Ithird_party <cellFiber.cpp @5924db5d>
  rc=0
  ```

  Avec `-Wall -Wextra`, **aucun** diagnostic ne provient des lignes 763-802 (les
  seuls warnings viennent de `runtime/include/ppu/ops.h` et de `hle.h:36`, déjà
  présents). La revendication de test du commit est donc exacte.
- Le TU est compilé dans `ps3base_runtime`, une bibliothèque **OBJECT**
  (`CMakeLists.txt:177`), donc les initialiseurs statiques ne peuvent pas être
  éliminés par l'éditeur de liens faute de référence : c'est le même mécanisme
  que les 27 `HLE_FUNC`, qui résolvent effectivement des imports.
- Vétille : ligne 780, la barre de continuation est décalée
  (`hle::ret(c, FIBER_ENOSYS);` puis 50 espaces avant `\`) alors que les autres
  lignes de la macro alignent à la colonne 80. Sans effet, mais c'est la seule
  ligne du bloc qui trahit une édition après coup.

## 3. Les deux exports « volontairement non refusés » — FAUX

Le commentaire du fichier, lignes 769-772, affirme :

> Two related exports are NOT refused -- `_cellFiberPpuUtilWorkerControlAttributeInitialize`
> writes the 384-byte defaults **and `cellFiberPpuHasRunnableFiber` is computable
> from our own table** -- they are left to the next lot

Le message de commit dit la même chose. Le code fait autre chose :

- `_cellFiberPpuUtilWorkerControlAttributeInitialize` : **absent**, correct.
  C'est un choix documenté, et la fiche le confirme (`extra` :
  `"refusal": null`, note « a implementer, pas a refuser », taille 384 o).
- `cellFiberPpuHasRunnableFiber` : **présent, ligne 801**,
  `FIBER_REFUSAL(cellFiberPpuHasRunnableFiber);`.

Donc **un** export est laissé de côté, pas deux. Le commentaire et le message
sont faux sur ce point.

Nuance qui décide du correctif : la liste enregistrée est **conforme à la
fiche**, pas à la prose. `fiber-exports.json` propose bien `CELL_ENOSYS` pour
`cellFiberPpuHasRunnableFiber` (NID `0xE492A675`), tout en écrivant dans la même
entrée :

> implementable en dix lignes sur notre table (`State::Ready/Suspended` =>
> `*flag=1`), **a preferer au refus**

Autrement dit : ce n'est pas un oubli d'enregistrement, c'est une divergence
entre le code (qui suit la fiche) et le commentaire (qui promet une exception que
la fiche elle-même juge préférable). Les deux corrections possibles :

1. **implémenter** `cellFiberPpuHasRunnableFiber` sur la table existante et
   supprimer la ligne 801 — c'est ce que demandent le commentaire, la fiche et le
   principe « la console répond » ; ou
2. à défaut, corriger les lignes 769-772 et le message pour dire « une seule
   exception », et assumer le refus.

La première est la bonne : la raison donnée par le commentaire (« calculable sur
notre table ») est exacte, et un refus sur une fonction dont on possède déjà
l'état est précisément le mensonge que ce commit voulait éliminer.

## 4. `hle::Reg` après le namespace, et le nom `cellFiber` — VÉRIFIÉ

**Le registre accepte l'enregistrement hors du namespace.** Voir point 2 : le
constructeur est une fonction ordinaire, la map est un singleton de fonction, et
la compilation passe. Le nom du symbole statique (`fiber_reg_<export>`) reste à
liaison interne, donc aucune collision avec les `hreg_cellFiber_*` produits par
`HLE_FUNC`.

**`cellFiber` est bien le module que portent les imports**, vérifié sur trois
sources indépendantes :

- `docs/conformite/data/console-map.json` : clé de module `cellFiber`, 47 lignes,
  toutes `"module": "cellFiber"`.
- La table d'imports **générée à partir d'une image réelle**,
  `out-rdr/ppu/table.cpp:153911` et suivantes :
  `{"cellFiber", 0x0C44F441u, "cellFiberPpuYield", 0}` — le champ module d'un
  `ImportEntry` vaut `cellFiber`, pas `libfiber` ni `libfiber.sprx`.
- La clé de résolution elle-même : `std::string(module) + "::" + name`
  (`ppu_runtime.cpp:84-86`), alimentée par `hle::find(imp.module, imp.name)`
  (`ppu_runtime.cpp:195`).

**Réserve de portée, à ne pas confondre avec le nom du registre** : la
résolution essaie d'abord les exports de l'image chargée
(`ppu_runtime.cpp:188-193`), et ne tombe sur le HLE que si l'image n'est pas
chargée. Les exports `cellFiber` existent dans `libfiber` (mêmes NID,
`out-rdr/ppu/table.cpp:154799` et suivantes) : **si `libfiber.sprx` est chargé en
LLE, les 19 refus sont du code mort**. C'est le `ModuleOverride`
`g_fiber_override("libfiber.sprx", hle_enabled)` (ligne 759) qui les rend
atteignables, et il compare au basename du chemin passé à `_sys_prx_load_module`
(`runtime/src/lv2/prx.cpp:39-40`). Le mécanisme fonctionne — `f-rdr-cellfiber-table.md`
compte des appels HLE réels (`CreateFiber` 16 678 fois) — mais
`f-rdr-fiber-crash.md:19` conserve la trace d'un run où le même module s'est
chargé `(LLE)` et où tout le HLE `cellFiber` était contourné. Pour un titre autre
que RDR, l'atteignabilité se mesure, elle ne se suppose pas.

## 5. Le code `0x80010003` — VÉRIFIÉ sur la valeur, réserve sur la source

La valeur est la bonne : `runtime/include/runtime/kernel.h:14`,
`CELL_ENOSYS = static_cast<int32_t>(0x80010003)`. Ce n'est donc pas un code
inventé, et ce n'est pas non plus un membre de l'espace `cellFiber`
(`0x80760001..0x80760020`, `cellFiber.cpp:62-73`) — c'est bien l'intention
déclarée.

Deux remarques, aucune des deux ne change le comportement :

1. **Le symbole n'est pas utilisé, le littéral est recopié.** La ligne 774
   redéclare `constexpr int32_t FIBER_ENOSYS = static_cast<int32_t>(0x80010003)`
   alors que `lv2::CELL_ENOSYS` existe à `kernel.h:14` (namespace `lv2`, non
   inclus par ce fichier). La valeur est identique aujourd'hui ; rien ne garantit
   qu'elle le reste si `kernel.h` change. Correctif en une phrase : inclure
   `runtime/kernel.h` et écrire `lv2::CELL_ENOSYS`.
   Le passage par `hle::ret(…, int64_t)` est identique dans les deux cas :
   `FIBER_ENOSYS` (`int32_t` négatif) et `lv2::CELL_ENOSYS` (enum à support
   `int64_t` initialisé par `static_cast<int32_t>`) se signe-étendent tous deux
   en `0xFFFFFFFF80010003` dans `r3`, dont la lecture 32 bits du guest donne bien
   `0x80010003`. Aucune différence ABI.
2. **Deux politiques de refus coexistent dans le même fichier** : les 13 refus
   antérieurs rendent `CELL_FIBER_ERROR_INVAL` (`0x80760002`), les 19 nouveaux
   rendent `0x80010003`. La fiche le sait et demande (E33, dans ses notes) de
   passer les 13 à `ENOSYS` ; le commit ne l'a pas fait. Ce n'est pas une faute
   du commit, mais l'état intermédiaire est le plus difficile à lire : un lecteur
   ne peut plus déduire la politique du fichier.

**Réserve enregistrée, pas une erreur de code.** La fiche elle-même note que
RPCS3, sur ces 20 exports, « valide puis rend `CELL_OK` » (`spurs.json:165-207`),
et `AGENTS.md` fait de RPCS3 la spécification. Le refus est donc une divergence
délibérée, argumentée dans `extra.notes`. Ce qui rend la divergence risquée n'est
pas théorique, c'est mesuré trois fois dans ce dépôt :

- `runtime/src/lv2/fs.cpp:662-671` : `CELL_ENOSYS` sur
  `cellFsAllocateFileAreaWithoutZeroFill` → le titre imprime
  « Allocate file area failed, **code 80010003** » et entre dans une boucle de
  retry à une seconde, indéfiniment, renderer jamais démarré ;
- `runtime/src/hle/cellUserInfo.cpp:4-6` : `ENOSYS` → liste nulle → crash du
  thread trophées loin de la cause ;
- `runtime/src/hle/cellL10n.cpp:6-8` : `ENOSYS` → chaîne vide → UI sans libellés.

Autrement dit, sur ce projet, `0x80010003` a déjà été plus fatal que le faux
`CELL_OK` qu'il remplace. Le compromis reste défendable (aucun de ces exports n'a
de corps ici), mais il n'est **pas mesuré** : `f-rdr-cellfiber-table.md:13-19`
recense cinq points d'entrée appelés par RDR (`CreateFiber`, `JoinFiber`,
`RunFibers`, `InitializeScheduler`, `_cellFiberPpuInitialize`) et **aucun des
19**. La vérification qui manque coûte un run : maintenant que chaque refus
logue, un run RDR montre soit les 19 `LOG_WARN`, soit rien — et « rien » est la
preuve que le choix est gratuit pour ce titre.

---

## Ce que cet audit n'a pas vérifié

- Aucun run de titre : la question « un des 19 est-il appelé par un titre réel »
  reste ouverte, et c'est la seule qui pourrait transformer le point 5 en
  régression.
- Le NID n'est pas vérifié par le code : la résolution se fait par
  `(module, nom)`. Les NID cités ici viennent de `console-map.json`, pas d'une
  mesure.
- `docs/conformite/data/console-map.json` porte, pour ce module, des compteurs
  `ours:0` / `imported:0` que la fiche signale comme périmés ; ils n'ont pas été
  utilisés comme preuve, seule la clé de module l'a été.

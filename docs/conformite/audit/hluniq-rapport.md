# hluniq — le scan textuel ne lit plus les gabarits de macro

**Livrable** : `/tmp/opencode/work/hluniq/hluniq.patch` (168 lignes, sha256
`a8a629a3…e5f22`), deux fichiers, +110/−17.
**Arbre de travail** : `/tmp/opencode/work/hluniq/tree` (branche `hluniq`, sur
`e831c9aa`, tip de `hle-conformite` au moment du travail).
**Worktree `hle-conformite` non modifié** : aucune commande d'écriture n'y a été
lancée ; il a seulement servi de lecture (état initial mesuré, `506`).
**Charge machine pendant les mesures** : `18.7 / 16.1 / 12.4` puis
`19.5 / 16.3 / 12.5` (`/proc/loadavg`), compilations sous
`tools/machine_lock.sh`.

## 1. Réponse courte

| question | mesure |
|---|---|
| `tests/hle_unique.cpp` évitait-il les gabarits ? | **non**, il lisait tout le texte, une seule forme (`HLE_FUNC`), templates de macro **et** commentaires compris |
| comptait-il 560 ou 561 ? | ni l'un ni l'autre : **506 clés**, dont **2 pseudo-clés** (`cellCelpEnc::export` du gabarit `CELP_REFUSAL`, `cellNetCtl::...` d'un commentaire de `np.cpp:221`) — donc **504 vrais handlers** |
| générateur de la carte (`tools/conformite_map.py`) | **561** clés, dont `("cellCelpEnc","export")` ; **560** après correctif, soit 504 corps + 56 refus de macro |
| après correctif, le test | **509** clés = 504 `HLE_FUNC` réels + 4 alias `hle::Reg` réels + la seule pseudo-clé **commentaire** restante (`np.cpp:221`) ; **508** si ce commentaire est reformulé à la main, comme `cellVdec` en `3d13dd2a` |

Le `506` attendu par la consigne **ne peut pas rester** : il contenait déjà deux
non-handlers et ignorait les quatre alias `hle::Reg`. La réconciliation complète
est en §5, avec les mesures qui la soutiennent.

## 2. État initial, mesuré

```
$ ./baseline_hu tree
ok: 506 handlers, no duplicates, across 42 files
```

Le scan d'origine (`tests/hle_unique.cpp:36-58`) cherchait `HLE_FUNC(` sur le
texte entier. Deux familles de texte ressemblent à un enregistrement sans en
être un :

1. **le gabarit multi-ligne** — `runtime/src/hle/cellCelpEnc.cpp:80-87` :

   ```c
   #define CELP_REFUSAL(export, why)                                              \
       HLE_FUNC(cellCelpEnc, export) {                                            \
   ```

   `export` est un paramètre ; le scan en fait un handler `cellCelpEnc::export`
   qu'aucun titre ne peut importer. Le générateur de la carte a exactement le
   même angle mort (`HLE_FUNC_RE` sur le texte brut) : c'est le `561` au lieu de
   `560`.

2. **le commentaire** — `runtime/src/hle/np.cpp:220-224` :

   ```c
   /* ... a second HLE_FUNC(cellNetCtl, ...) for the same name would ... */
   ```

   La clé `cellNetCtl::...` en sort. Elle est de la même famille, mais la
   consigne la traite déjà « à la main » (`cellVdec`, `3d13dd2a`) ; ce patch ne
   la corrige pas (voir §6).

Le gabarit `hle::Reg` existe aussi, quatre fois, dans les macros de refus
(`cellAdec.cpp:66`, `cellPamf.cpp:672`, `sceNpCommerce2.cpp:425`,
`cellFiber.cpp:902`) : un scan des deux formes sans garde aurait ajouté
`cellAdec::export`, `cellPamf::export`, `sceNpCommerce2::export`,
`cellFiber::export`. D'où la règle appliquée aux **deux** formes.

## 3. Le correctif

`tests/hle_unique.cpp` — le scan devient ligne par ligne :

- `in_macro` est vrai dès qu'une ligne se termine par `\` ; toute ligne tant que
  `in_macro` est vrai est ignorée, pour `HLE_FUNC(module, name)` **et**
  `hle::Reg var("module", "name", fn)`. Le premier saut de ligne sans `\`
  referme la définition (la ligne de clôture `}` est encore dans la macro).
- `scan_func` (forme corps) et `scan_reg` (forme alias) partagent `add()`, qui
  trime et enregistre la paire `module::name`. `scan_reg` exige `hle::Reg`,
  un nom de variable, puis deux littéraux chaîne : `hle::Reg` en prose ne
  produit rien.
- Le format de sortie ne change pas : `ok: %zu handlers, no duplicates, across
  %d files`.

`tools/conformite_map.py` — même règle côté générateur :
`strip_macro_definitions()` blanchit les lignes de définition avant
`HLE_FUNC_RE.findall`, **sans** toucher au texte passé à `scan_refusals()`, qui
a besoin du gabarit pour apprendre le module. C'est ce qui fait passer la carte
de 561 à 560 ; les 56 refus restent comptés.

## 4. Preuves

Toutes les commandes ci-dessous ont été exécutées dans
`/tmp/opencode/work/hluniq/` ; les binaires `baseline_hu` (test d'origine,
copié de `hle-conformite`) et `hu` (patché) sont compilés avec les mêmes
options.

### 4.1 A/B sur l'arbre, dans la même minute

```
$ ./baseline_hu tree
ok: 506 handlers, no duplicates, across 42 files
$ ./hu tree
ok: 509 handlers, no duplicates, across 42 files
```

Décomposition du `509`, vérifiée indépendamment :

```
total 509
by form Counter({'HLE_FUNC': 505, 'hle::Reg': 4})
non-identifier keys ['cellNetCtl::...']   (np.cpp:221, commentaire)
```

Les 4 `hle::Reg` sont les alias `sys_net::{socket,bind,setsockopt,socketclose}`
de `np.cpp:80-83` ; les 505 `HLE_FUNC` incluent `cellNetCtl::...` et excluent
`cellCelpEnc::export`.

### 4.2 Fichier de test à macro factice — l'ancien scan mord, le nouveau non

`/tmp/opencode/work/hluniq/synthetic/runtime/src/hle/` :

```c
/* a_macro.cpp */
#define FAKE_REFUSAL(export, why)                                              \
    HLE_FUNC(fakeMod, export) {                                                \
        (void)why;                                                             \
        ret(ctx, -1);                                                          \
    }
#define FAKE_REG(export)                                                       \
    static hle::Reg fake_##export("fakeMod2", "export", f_##export);
FAKE_REFUSAL(real_name_one, "not a handler")
FAKE_REG(real_name_two)

/* b_real.cpp : les deux vrais enregistrements, mêmes clés */
HLE_FUNC(fakeMod, export) { ret(ctx, 0); }
static hle::Reg real_alias("fakeMod2", "export", f_real);
```

Si le gabarit est lu, chaque clé est en double et le test doit échouer :

```
$ ./baseline_hu synthetic
FAIL: fakeMod::export is registered 2 times: b_real.cpp a_macro.cpp
1 duplicate handler(s)
$ ./hu synthetic
ok: 3 handlers, no duplicates, across 2 files
```

Les 3 = `fakeMod::export`, `fakeMod2::export` (les deux vrais) + `fakeMod::after_macro`,
une vraie définition ajoutée **après** les macros dans `a_macro.cpp` : elle prouve
que le saut se referme et que le scan reprend.

### 4.3 Le test détecte toujours un vrai doublon

```
$ ./hu dup
FAIL: dupMod2::dup is registered 2 times: b.cpp a.cpp
FAIL: dupMod::dup is registered 2 times: b.cpp a.cpp
2 duplicate handler(s)
```

### 4.4 Générateur de la carte : 561 → 560

A/B sur le même export de `e831c9aa` (dossier `pristine` non patché, `check`
patché) :

```
$ (pristine) scan_ours_hle: 561  export key: [('cellCelpEnc', 'export')]
$ (check)    scan_ours_hle: 560  refused: 56  impl: 504  stub: 0
```

Le `560` est bien 504 corps + 56 refus ; la pseudo-clé `export` a disparu.
`python3 -m py_compile tools/conformite_map.py` → OK.

### 4.5 Compilation, application, identité des arbres

```
$ tools/machine_lock.sh run hluniq-compile -- \
    g++ -std=c++17 -O1 -march=x86-64-v3 -ffp-contract=off \
        -fno-strict-aliasing -I runtime/include tests/hle_unique.cpp -o hu
$ tools/machine_lock.sh run hluniq-verify -- \
    g++ ... tests/hle_unique.cpp -o hu_check        → exit 0
$ ./hu_check check                                  → ok: 509 handlers ... exit 0

$ git apply --check /tmp/opencode/work/hluniq/hluniq.patch   → APPLY-CHECK OK
$ git apply        /tmp/opencode/work/hluniq/hluniq.patch   → APPLIED
$ diff -r --exclude=.git --exclude=build tree check          → TREES IDENTICAL
$ (rebuild depuis check) ./hu_check .                        → ok: 509 ...
```

Seul avertissement de compilation : `g_fail` défini et non utilisé
(`hle_unique.cpp:34`), **déjà présent avant le patch** ; le binaire CTest ne
compile pas avec `-Wall`.

## 5. Réconciliation des nombres

| mesure | valeur | composition |
|---|---|---|
| test d'origine | **506** | 504 `HLE_FUNC` réels + `cellCelpEnc::export` (gabarit) + `cellNetCtl::...` (commentaire) + 0 `hle::Reg` |
| générateur d'origine | **561** | 504 réels + `cellCelpEnc::export` + 56 refus ; 0 alias |
| test patché | **509** | 504 `HLE_FUNC` réels + 4 `hle::Reg` réels + `cellNetCtl::...` (commentaire, hors règle du patch) |
| registre réel, portée du test | **508** | 504 + 4 |
| générateur patché | **560** | 504 + 56 refus ; la carte ne compte pas les alias (constat documenté séparément) |

Le `506` de la consigne était donc déjà faux de deux unités dans un sens et de
quatre dans l'autre ; c'est pour cela qu'il ne peut pas « rester 506 ». Le fait
qui compte, lui, est stable et mesuré : **aucun handler réel n'est perdu**
(504 `HLE_FUNC` avant et après), **aucune pseudo-clé de gabarit ne subsiste**
(0 contre 1 dans la carte, 0 contre 1 dans le test), et les **4 alias `hle::Reg`
sont désormais vus**.

## 6. Ce qui reste, et les limites assumées

1. **La pseudo-clé commentaire `cellNetCtl::...`** (`np.cpp:221`) est toujours
   comptée. La règle demandée ne couvre que les macros ; un scanner ne
   distingue pas la prose du code. La correction est d'une ligne, identique à
   celle de `cellVdec` en `3d13dd2a` :
   « a second `HLE_FUNC` for the same name would … ». Avec elle, le test imprime
   **508**, le registre réel. Non incluse ici pour rester dans le périmètre
   demandé.
2. **Macro d'une seule ligne** (`#define X HLE_FUNC(a, b)`, sans `\`) : non
   ignorée, par construction de la règle (« une ligne qui se termine par un
   backslash »). Aucune ne porte d'enregistrement réel dans l'arbre actuel.
3. **Occurrence dans une chaîne de caractères** : non traitée, même raison. Le
   scan reste textuel et grossier ; son objet est le doublon, pas la syntaxe.
4. **Un `HLE_FUNC(` coupé sur deux lignes** n'est plus vu (le scan est ligne par
   ligne). Vérifié : aucune définition de l'arbre n'est dans ce cas — les 505
   occurrences `HLE_FUNC` linéaires expliquent exactement le total, et les 506 du
   scan d'origine se répartissent en 505 + le gabarit de `cellCelpEnc`.
5. **Le générateur ne compte toujours pas les 4 alias `hle::Reg`** : c'est un
   constat séparé (`verif-0-ecart.md`, « quatre handlers manqués »), hors de ce
   patch qui vise la pseudo-clé.

## 7. Application

```sh
cd <arbre hle-conformite>
git apply --check /tmp/opencode/work/hluniq/hluniq.patch
git apply         /tmp/opencode/work/hluniq/hluniq.patch
g++ -std=c++17 -O1 -I runtime/include tests/hle_unique.cpp -o /tmp/hu
/tmp/hu .        # ok: 509 handlers, no duplicates, across 42 files
```

Fichiers touchés : `tests/hle_unique.cpp`, `tools/conformite_map.py`. Aucun
fichier supprimé, aucune donnée générée.

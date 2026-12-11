# sysct -- `syscall_table.h` : 821/822 declares non implementes alors qu'ils le sont

Releve du **2026-12-11** (20:44-20:50), arbre de reference
`.agents/worktrees/hle-conformite` a HEAD `e2409868` (lecture seule : aucun
fichier de ce worktree n'a ete modifie, `git status --short` n'y montre que des
journaux non suivis preexistants). Tout le travail est dans
`/tmp/opencode/work/sysct/`.

Correctif : **`/tmp/opencode/work/sysct/sysct.patch`** (2 fichiers, +27/-2),
`git apply -p1` depuis la racine du worktree.

## 1. Le fait

| source | ligne | contenu |
|---|---|---|
| `runtime/src/lv2/syscall_table.h` | 425-426 | `{ 821, "sys_fs_fget_block_size", 0 }`, `{ 822, "sys_fs_get_block_size", 0 }` |
| `runtime/src/lv2/fs.cpp` | 708 | `LV2_SYSCALL(821, sys_fs_fget_block_size) {` |
| `runtime/src/lv2/fs.cpp` | 719 | `LV2_SYSCALL(822, sys_fs_get_block_size) {` |

Les deux lignes disent bien `0`, contre deux corps reels dans `fs.cpp` (le fd
pour 821, le chemin pour 822, ecrits le 2026-12-11 par `deb43d5d`).

Portee exacte du defaut : le champ `implemented` n'est lu **que** par
`tests/lv2_enosys.cpp:33` (le compte imprime) et par
`tools/conformite_map.py:306-312` (`scan_ours_syscalls`). Le dispatch
(`runtime/src/ppu_runtime.cpp:1205,1254`) n'utilise que `spec_name()`, pas le
drapeau. Aucun comportement de jeu ne changeait donc : ce qui etait faux est la
description que la table donne d'elle-meme, et le chiffre « 193/454 » qui en
sort (`docs/conformite/00-inventaire.md:17`).

## 2. Le generateur n'est pas fautif

`tools/lv2/gen_syscall_table.py` (et non `tools/gen_syscall_table.py`, chemin
que le bandeau du fichier genere annonce a tort -- voir §6) derive le drapeau
ainsi, `:31-49` :

```python
def implemented(number, name):
    d = os.path.join(ROOT, "runtime", "src", "lv2")
    ...
    pat = re.compile(r"(?:LV2_|MMAPPER_)SYSCALL\(\s*" + re.escape(str(number)) + r"\s*,")
```

`:42` matche exactement `LV2_SYSCALL(821,` / `LV2_SYSCALL(822,` presents dans
`fs.cpp`. Verification directe, en ecrivant la sortie hors de l'arbre :

```
$ PS3BASE_LV2_OUT=/tmp/.../gen.h \
  PS3BASE_LV2_SPEC=/root/Dev/ps3/refs/rpcs3/rpcs3/Emu/Cell/lv2/lv2.cpp \
  python3 tools/lv2/gen_syscall_table.py
gen_syscall_table: 451 syscalls listed, 193 implemented (42.8%)
...
$ diff -u before.h gen.h
-    { 821, "sys_fs_fget_block_size", 0 },
-    { 822, "sys_fs_get_block_size", 0 },
+    { 821, "sys_fs_fget_block_size", 1 },
+    { 822, "sys_fs_get_block_size", 1 },
```

La regeneration rend donc bien `1` : le generateur lit correctement l'arbre. Ce
qui manque est un **controle entre l'artefact versionne et l'arbre** ; il
n'existe aucun script de ce type (`grep -rln gen_syscall_table tools/ tests/`
ne rend que le generateur et le test). Le drapeau a donc pu rester en arriere
depuis la generation initiale `367e3435` (2026-11-05) sans que rien ne le
signale. Le generateur n'est pas corrige : il n'y a rien a corriger dans son
`implemented()`.

## 3. Pourquoi la regeneration complete n'est pas le correctif

Le diff ci-dessus ne s'arrete pas aux deux lignes. `gen.h` (451 lignes) contre
la table versionnee (454 lignes) :

```
-    { 149, "sys_time_get_system_time", 1 },
-    { 462, "_sys_prx_unknown_462", 0 },
-    { 988, "sys_dbg_register_ppu_exception_handler", 1 },
```

Ces trois lignes ont ete **ajoutees a la main** par `7dea6374` (« lv2: a
hardcoded 0 for the system time; three spec-table gaps »), parce que les trois
handlers existent et que `spec_name()` rendait `null`, donc le log ENOSYS
imprimait `?`. Elles sont absentes de la specification atteignable ici : un run
du generateur les supprime. C'est exactement l'avertissement de la passe
precedente, et c'est pourquoi les deux drapeaux sont bascules **sur place**.

Note d'execution : le lien `refs` du worktree pointe vers
`/root/Dev/ps3base/refs`, qui n'existe pas ; la mesure ci-dessus a ete faite
avec `/root/Dev/ps3/refs/rpcs3/rpcs3/Emu/Cell/lv2/lv2.cpp` (451 `BIND_SYSC`,
donc le meme jeu de numeros que la table moins les trois lignes manuelles).
Ni `PS3BASE_LV2_SPEC` ni `OUT` n'ont d'autre usage : l'arbre n'est pas touche.

## 4. Le correctif

`runtime/src/lv2/syscall_table.h` : deux caracteres, `0` -> `1` sur 425-426.
Aucune autre ligne du fichier ne bouge (`diff` complet : une seule region de
2 lignes ; 454 lignes avant et apres).

`docs/dev/time-and-spec-table.md` : une section datee de 25 lignes, dans le
document qui racontait deja l'ajout manuel des trois lignes, pour que le
prochain qui ouvre la table ne « corrige » pas le probleme par une regeneration
qui efface 149/462/988. C'est le seul ajout de documentation ; aucun document
de `docs/conformite/` n'est touche (voir §7).

## 5. Preuves

### 5.1 Le compte augmente de deux, et rien d'autre

```
orig: rows=454 impl=193
new:  rows=454 impl=195
$ diff orig/runtime/src/lv2/syscall_table.h new/runtime/src/lv2/syscall_table.h
425,426c425,426
<     { 821, "sys_fs_fget_block_size", 0 },
<     { 822, "sys_fs_get_block_size", 0 },
---
>     { 821, "sys_fs_fget_block_size", 1 },
>     { 822, "sys_fs_get_block_size", 1 },
```

`tools/conformite_map.py` relu sur le fichier patche (import du module, table
seule dans une arborescence temporaire) :

```
rows 454 impl 195
821 {'name': 'sys_fs_fget_block_size', 'implemented': True}
822 {'name': 'sys_fs_get_block_size', 'implemented': True}
```

### 5.2 Le test lv2, compile et lance, avant / apres

`tests/lv2_enosys.cpp` compile avec l'entete patche en tete de `-I` :

```
$ g++ -std=c++20 -O1 -Wall -Wextra -I new/runtime/src/lv2 -I $T/runtime/include \
      $T/tests/lv2_enosys.cpp -o lv2_enosys_new && ./lv2_enosys_new
lv2: 454 listed, 195 implemented (43.0%), 3 checks          (rc=0)

$ ... -I orig/runtime/src/lv2 ... && ./lv2_enosys_orig
lv2: 454 listed, 193 implemented (42.5%), 3 checks          (rc=0)
```

Les trois invariants du test (plus de 400 lignes, tout nomme, numeros
strictement croissants) passent dans les deux cas : le patch ne casse rien.

### 5.3 Le consommateur reel de l'entete compile

`runtime/src/ppu_runtime.cpp:34` inclut `syscall_table.h`. Verification de
syntaxe complete (pas de `-fsyntax-only` « a vide » : `-H` confirme quel
entete est lu) :

```
$ g++ -std=c++20 -fsyntax-only ... ppu_runtime.cpp        # avec orig : rc=0
$ g++ -std=c++20 -fsyntax-only ... ppu_runtime.cpp        # avec new  : rc=0
$ g++ -std=c++20 -E -H ... ppu_runtime.cpp | grep syscall_table
. /tmp/opencode/work/sysct/new/runtime/src/lv2/syscall_table.h
```

Pas de configuration CMake complete : aucun `build/` dans ce worktree et la
charge etait de **23.02** (`/proc/loadavg`) au moment de la mesure, la machine
etant deja occupee ; deux compilations de TU uniques suffisent a prouver que
l'entete est valide pour ses deux consommateurs (le test et `ppu_runtime`).

### 5.4 Le patch s'applique

```
$ git apply --check -v /tmp/opencode/work/sysct/sysct.patch
Checking patch runtime/src/lv2/syscall_table.h...
Checking patch docs/dev/time-and-spec-table.md...
rc=0

$ git apply --numstat ...
2       2       runtime/src/lv2/syscall_table.h
25      0       docs/dev/time-and-spec-table.md
```

## 6. Ce qui est deliberement laisse

- **Le bandeau du fichier genere annonce `tools/gen_syscall_table.py`** alors
  que le generateur est `tools/lv2/gen_syscall_table.py` (`CMakeLists.txt:397`
  et `:553` citent le bon chemin). Non corrige : la ligne est dans l'artefact
  genere, donc la retoucher a la main elargit le diff sans garantir qu'elle
  survive a la prochaine regeneration ; la vraie correction est la chaine de
  format du generateur, et elle serait perdue avec le reste a la premiere
  regeneration reussie. A faire dans le lot qui rendra la regeneration saine.
- **Aucun garde-fou ajoute.** Le controle qui aurait attrape ce cas n'a pas
  besoin de la specification : il lit les numeros de `syscall_table.h`, cherche
  `(?:LV2_|MMAPPER_)SYSCALL\(<num>,` dans `runtime/src/lv2/*.cpp` et echoue sur
  un desaccord. C'est un fichier neuf plus une entree `add_test`, donc hors du
  perimetre de ce patch (et `tools/check-tests.sh` compte les tests). Recommande
  comme lot suivant.
- **Une faiblesse connue du generateur**, notee pour ce lot-la : le regex
  matche aussi une registration presente dans un commentaire, donc supprimer un
  corps en laissant la ligne commentee laisserait le drapeau a `1`.

## 7. Effet de bord a traiter apres application

`docs/conformite/00-inventaire.md:17` porte `193/454` : ce fichier est **genere**
par `tools/conformite_map.py`, qui lit maintenant 195. Il faut le regenerer
(pas l'editer a la main) pour que le chiffre suive ; sinon la ligne reste fausse
dans l'autre sens. L'observation 1 de
`docs/conformite/audit/docs-perimes.md:91-98` (« la table de spec est en
retard... a corriger dans la table, hors perimetre de ce patch ») est quant a
elle **resolue par ce patch** et n'a pas ete touchee : elle appartient au
`docs2.patch` de l'autre lot, qui la laisse explicitement ouverte.

## Fichiers

| chemin | role |
|---|---|
| `/tmp/opencode/work/sysct/sysct.patch` | le correctif (2 fichiers, +27/-2) |
| `/tmp/opencode/work/sysct/before.h` | copie de l'entete au HEAD `e2409868` |
| `/tmp/opencode/work/sysct/gen.h` | sortie du generateur sur cet arbre (451 lignes) |
| `/tmp/opencode/work/sysct/{orig,new}/` | arborescences de comparaison |
| `/tmp/opencode/work/sysct/lv2_enosys_{orig,new}` | le test compile dans les deux etats |

`syscall_table.h` : `5d586092...` (avant) -> `e42eba22...` (apres).

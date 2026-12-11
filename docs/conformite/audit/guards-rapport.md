# Gardes d'écriture HLE — les 38 sites

Arbre audité : `.agents/worktrees/hle-conformite` @ `26c2926e` (lecture seule).
L'arbre a avancé pendant l'audit ; le patch est régénéré et vérifié contre `ae9eb09d`,
et aucun de ses six fichiers n'a bougé entre les deux commits.
Travail : `/tmp/opencode/work/guards/` (copie de `git archive HEAD`, patch contre HEAD).
Patch : `/tmp/opencode/work/guards/guards.patch` (`git apply --check` OK).
Compilé et testé à `g++ 13.3 -std=c++20 -O1`, charge machine ~18-24 (des `find /`
d'autres agents ; sans effet sur des résultats pass/fail, ce ne sont pas des mesures
de temps).

## Résultat

```
$ python3 tools/check-hle-guards.py        # à 26c2926e, avant
38 unguarded write(s) across the HLE tree

$ python3 tools/check-hle-guards.py        # à ae9eb09d, avant : 3 sites neufs
41 unguarded write(s) across the HLE tree

$ python3 tools/check-hle-guards.py        # après le patch
20 unguarded write(s) across the HLE tree
```

Les 3 sites apparus en cours d'audit sont dans `cellGame::write_size` ; le commit
`7ac8ad1b` y a **retiré** la garde d'extension avec une mesure A/B sur spurs-rc2
(voir la section « Trois sites arrivés après le début de l'audit »). 41 − 21 = 20.

| | sites | instructions |
|---|---|---|
| gardés (pointeur de l'appelant) | **21** | 10 |
| justifiés comme internes / déjà gardés plus haut | **17** | — |
| gardés en plus, même classe, invisibles au détecteur | 4 | 4 |

25 sites écrits en tout, couverts par **14 instructions** `range_mapped` (17 appels :
certaines testent plusieurs pointeurs d'un coup).

`tests/check_hle_guard_budget.py` : `MAX_WRITES` 38 → **20**, avec le calcul écrit
dans le fichier (41 = 38 + 3 de cellGame ; 41 − 21 = 20) pour que la baisse ne se lise
pas comme un simple progrès. `ok: reads 21/21, writes 20/20`.

**L'arbre était rouge avant ce patch** : `FAIL: 41 unguarded writes, budget is 38`
— un garde a été retiré sans que le budget suive, ce que ce test existe pour
interdire. Ce patch ne rétablit pas cette garde (décision mesurée d'un autre agent,
hors de mes cinq fichiers) mais la nomme.

## Les 38, un par un

« Garde haute » = la garde existe, mais dans une autre fonction que l'écriture, donc
le détecteur ne peut pas la voir. C'est le cas de trois helpers (`write_be_f32`,
`write_empty_info`, `pamf_ep_unpack`) dont **tous** les appelants vérifient la
structure entière avant l'appel.

### cellFiber.cpp — 1 site

| ligne | fonction | écrit | verdict |
|---|---|---|---|
| 233 | `prepare_guest_stack` | `write64(sp, sp)`, la back-chain de la fibre | **(a) gardé** — `CreateFiber` a vérifié `range_mapped(ea_stack, size_stack)` (`:465`), mais l'écriture a lieu au **resume**, pas à la création : rien ne revérifie que le titre n'a pas démonté sa pile entre-temps. Refus = celui déjà présent deux lignes plus haut (`LOG_WARN` + `return`, contexte laissé intact). |

### cellL10n.cpp — 3 sites

| ligne | fonction | écrit | verdict |
|---|---|---|---|
| 159 | `UTF8stoUTF16s` | `write16(dst_ea + n*2, 0xD800+…)` paire de substitution | **(a) gardé** — `dst_ea` n'était testé que non nul. `dst_len` est en **octets** et la boucle borne déjà à `dst_len/2` unités, donc `range_mapped(dst_ea, dst_len)` couvre les trois écritures. Refus = `DSTExhausted`, le code que le handler rend déjà pour une destination inutilisable (la référence, elle, faute). |
| 160 | `UTF8stoUTF16s` | `write16(dst_ea + (n+1)*2, 0xDC00+…)` | idem |
| 165 | `UTF8stoUTF16s` | `write16(dst_ea + n*2, cp)` | idem |

### cellMic.cpp — 1 site

| ligne | fonction | écrit | verdict |
|---|---|---|---|
| 118 | `write_be_f32` (helper) | `write32(addr, bits)` | **(c) justifié** — unique appelant `cellMicGetSignalState`, garde `:306` `if (!value || !vm::range_mapped(value, 4)) return MIC_PARAM;` avant le `switch`. 4 octets couvrent le float. |

### cellMouse.cpp — 3 sites

| ligne | fonction | écrit | verdict |
|---|---|---|---|
| 35 | `write_empty_info` (helper) | `fill(info, 0, 648)` | **(c) justifié** — unique appelant `cellMouseGetInfo`, garde `:55` `range_mapped(info, MOUSE_INFO_SIZE=648)` ; refus `MOUSE_ERROR_NO_DEVICE`. |
| 36 | idem | `write32(info+0x000, max_connect)` | idem (dans les 648) |
| 37 | idem | `write32(info+0x004, 0)` | idem |

### cellMusicDecode.cpp — 3 sites

| ligne | fonction | écrit | verdict |
|---|---|---|---|
| 168 | `cellMusicDecodeRead2` | `write32(position, 0)` | **(a) gardé** — seul un test de nullité ; les trois sorties sont écrites **avant** la réponse `NO_LPCM_DATA`, donc sur un appel qui rapporte un échec. Refus = `kErrorParam`, comme `GetDecodeStatus2` deux fonctions plus haut. |
| 169 | idem | `write64(read_size, 0)` | idem (8 octets) |
| 170 | idem | `write32(start_time, 0)` | idem |

### cellPamf.cpp — 5 sites

| ligne | fonction | écrit | verdict |
|---|---|---|---|
| 441-445 | `pamf_ep_unpack` (helper) | les 24 octets de `CellPamfEp` | **(c) justifié** — deux appelants, tous deux gardés : `cellPamfEpIteratorGetEp` `:625` `range_mapped(ep, EP_SIZE=24)`, et `cellPamfEpIteratorMove` `:653` `range_mapped(ep, EP_SIZE) && range_mapped(pcur, 12)`. |

### cellSaveData.cpp — 19 sites

| ligne | fonction | écrit | verdict |
|---|---|---|---|
| 382 | `file_op` | `write32(fg, done)` | **(b) interne** — `fg` est `g_scratch + FILE_GET(0x900)` (`run_op:485`), unique appelant `:692`. `g_scratch` = `vm::alloc(Stack, 0x1000)`, donc mappé pour tout le bloc. |
| 465 | `call_done` | `fill(dg, 0, 0x6C)` | **(b) interne** — `dg = g_scratch + DONE_GET(0xC00)`, 0xC00+0x6C < 0x1000. |
| 466 | idem | `write32(dg + DG_EXC, …)` | idem |
| 468 | idem | `write32(dg + DG_SIZE_KB, …)` | idem |
| 469 | idem | `write32(dg + DG_FREE_KB, …)` | idem |
| 470 | idem | `fill(cb, 0, 0x20)` | **(b) interne** — `cb = g_scratch + CB_RESULT(0)`, 0x20 octets. |
| 471 | idem | `write32(cb + 0x10, op.userdata)` | idem |
| 580 | `run_op` | `fill(fg, 0, 0x44)` | **(b) interne** — `fg` comme ci-dessus. |
| 854 | `list_auto_load_op` | `fill(buf, 0, buf_size)` | **(a) gardé** — `buf`/`buf_size` sont **du titre**, lus dans `set_buf+0x24`/`+0x20` (dont seuls les 0x28 octets de la structure ont été vérifiés). Garde posée juste avant la boucle, conditionnée à `!names.empty()` : le firmware ne remplit le tampon qu'au premier match, donc un compte vide garde sa réponse d'avant et ne touche rien. Refus = `ERR_PARAM` (ce que les deux points d'entrée rendent pour un `set_buf` illisible). |
| 861 | idem | `fill(e, 0, 0x30)` | idem — `e = buf + listed*0x30`, couvert par la même garde (et par `need <= buf_size`). |
| 862 | idem | `write(e, name.data(), ≤31)` | idem |
| 869 | idem | `write(e + 0x20, lp.data(), ≤8)` | idem |
| 1104 | `cellSaveDataGetListItem` | `fill(dir, 0, 0x38)` | **(a) gardé** — `CellSaveDataDirStat` = 0x38. Refus `ERR_PARAM`, le code que le handler rend déjà pour un nom de répertoire inutilisable. |
| 1105 | idem | `write64(dir+0x0, atime)` | idem |
| 1106 | idem | `write64(dir+0x8, mtime)` | idem |
| 1107 | idem | `write64(dir+0x10, ctime)` | idem |
| 1117 | idem | `write32(sys_file_param + 0x504, parental_level)` | **(a) gardé** — `fill_param` teste 0x610 puis **retourne** ; l'écriture à +0x504, hors de `fill_param`, se faisait donc même quand la garde de `fill_param` avait refusé. C'est le trou exact. |
| 1120 | idem | `write32(bind, 0)` | **(a) gardé** — u32. |
| 1127 | idem | `write32(size_kb, kbytes+35)` | **(a) gardé** — u32. |

### sceNpTrophy.cpp — 3 sites

| ligne | fonction | écrit | verdict |
|---|---|---|---|
| 740 | `sceNpTrophyGetTrophyUnlockState` | `write32(flags_ea + w*4, …)`, 4 mots | **(a) gardé** — `SceNpTrophyFlagArray` = 16 octets (`nptrophy_hle.h:161`, `static_assert` `:164`). Refus `ERR_INVALID_ARGUMENT`, celui que le fichier rend déjà pour un pointeur de sortie nul (`:302`, `:513`) et pour un pointeur non nul mais non mappé : la garde remplace `!flags_ea` par `!flags_ea || !range_mapped(...)`, donc l'ordre des réponses (pointeur avant `NOT_INITIALIZED`) est conservé. |
| 741 | idem | `write32(count_ea, n)` | idem (u32) |
| 774 | `sceNpTrophyGetGameProgress` | `write32(pct_ea, pct)` | **(a) gardé** — u32, même code. |

## Quatre sites de plus, que le détecteur ne voyait pas

Même classe, même fichier, découverts en lisant les appelants ; ajoutés pour ne pas
laisser une fonction réparée à côté de trois jumelles identiques.

| site | pourquoi le détecteur est muet | garde |
|---|---|---|
| `cellSaveData.cpp` `list_save_load_op` (ex-1318), `fixed_save_op` (ex-1416), `cellSaveDataListDelete` (ex-1637) | `buf = vm::read32(set_buf + 0x24)` : la règle « dérivé » du détecteur (`lhs = rhs`, `check-hle-guards.py:66-69`) voit `set_buf` déjà gardé dans le rhs et marque `buf` comme gardé. Lire un pointeur dans une structure mappée n'est pas une garde sur ce pointeur. | `range_mapped(buf, buf_size)` au moment du `fill` seulement |
| `cellL10n.cpp` `UTF16stoUTF8s` (le jumeau de 159-165) | l'écriture passe par `std::memcpy`, pas par `vm::write*`. | `range_mapped(dst_ea, dst_len)` |

Ces trois chemins de liste utilisent `count_listing()` : le `fill` n'a lieu que quand
`listing.clear_buffer` est vrai, la garde est donc dans cette branche — un titre dont
le tampon n'est jamais utilisé garde sa réponse.

## Trois sites arrivés après le début de l'audit

`cellGame.cpp` `write_size` (lignes 91-93 après le commit) écrit les 12 octets de
`CellGameContentSize` avec un simple test de nullité. Le commit `7ac8ad1b` (« cellGame:
BootCheck writes CellGameContentSize like the console ») y a **supprimé**
`if (!ea || !vm::range_mapped(ea, 12)) return;` et l'a remplacé par `if (!ea) return;`,
avec un A/B à l'appui : avec la garde, rien n'était écrit et le titre (spurs-rc2) prenait
un autre chemin et se parquait ; la console écrit la structure.

Ce n'est donc pas un oubli mais une décision mesurée, dans un fichier hors de mon
périmètre, prise pendant que j'auditais. Je ne la défais pas — la question qu'elle pose
(« range_mapped est plus strict que la mémoire réellement accessible ») mérite d'être
tranchée par celui qui a la mesure, pas par un patch de conformité. Elle est enregistrée
dans le budget (`MAX_WRITES = 20`, calcul explicite) et signalée ici pour que le
`FAIL: 41 … budget is 38` de l'arbre ne disparaisse pas par simple arithmétique.

Si la décision est de rétablir la garde, `MAX_WRITES` redescend à 17 et ces trois
lignes rejoignent le tableau ci-dessus.

## Preuve que les gardes se déclenchent

Les tests existants passent avant **et** après (c'est le but : pas de régression),
mais aucun ne fournit de pointeur invalide — une garde que personne ne voit refuser
est indiscernable d'une garde absente. Trois cas ont donc été ajoutés à une copie
jetable de trois tests (`/tmp/opencode/work/guards/proofs/`), compilés contre HEAD et
contre le patch :

```
HEAD      musicdecode_handlers  Segmentation fault (rc=139)
patché    musicdecode_handlers  musicdecode_handlers: 47 checks, 0 failures
          Read2 avec position / readSize / startTime non mappé -> PARAM

HEAD      l10n_convert          Segmentation fault (rc=139)
patché    l10n_convert          l10n_convert: 25 checks, 0 failures
          UTF8stoUTF16s et UTF16stoUTF8s, dst non mappé -> DSTExhausted (2)

HEAD      listsave2             Segmentation fault (rc=139)
patché    listsave2             listsave2: 54 checks, 0 failures
          GetListItem, dir / sysFileParam / bind non mappé -> PARAM
```

Les sorties sont dans `/tmp/opencode/work/guards/proofs.log` (rc=139 contre rc=0) et
les sources de ces trois tests dans `proofs/`.

`cellFiber` n'a **pas** de preuve de ce genre : `prepare_guest_stack` n'est atteint
qu'en basculant réellement sur une fibre (makecontext/swapcontext), et le test
`cellfiber_handlers` (237 checks, vert) ne démonte pas la pile d'une fibre créée.
La garde est compilée et sur le même chemin que le refus voisin, mais elle n'est pas
exercée. C'est la seule des 14 sans preuve d'exécution.

## Tests

18 exécutables compilés directement avec `g++` (le `cmake` complet refuse de
configurer sans les sources PPU liftées, `CMakeLists.txt:60-64` ; `PLATFORM_ONLY`
s'arrête avant les tests HLE). Les six demandés sont là, plus tous ceux qui
`#include` un des fichiers touchés.

```
PASS pad_handlers            63 checks     PASS musicdecode_handlers  44 checks
PASS pamf_handlers           76 checks     PASS cellfiber_handlers   237 checks
PASS sysutil_handlers       211 checks     PASS cellfiber_contract     6 checks
PASS savedata                91 checks     PASS nptrophy             216 checks
PASS np                     145 checks     PASS savedata_userdata      7 checks
PASS netctl (cellNetCtl)    141 checks     PASS savedata_arity          7 checks
PASS l10n_convert            23 checks     PASS listsave2              51 checks
PASS mic_handlers            44 checks     PASS savedata_guards     3 gardes
PASS mouse_handlers          13 checks     PASS savedata_scratch       28 checks
PASS savedata_sd4            36 checks
```

Identiques au baseline, ligne pour ligne (`base-tests.log` à 26c2926e,
`final-tests.log` sur l'arbre patché issu de `ae9eb09d`).

Scripts Python du dépôt, sur l'arbre patché :

```
check_hle_write_guards_selftest.py   ok: 4 checks
check_hle_read_guards_selftest.py    ok: 4 checks
check_guard_headers_used.py          ok: 14 checks (7 guards tied to their header)
check_hle_guard_budget.py            ok: reads 21/21, writes 20/20
check_stub_success.py                stub success handlers: 17 (budget 17), 2 justified
```

## Application

```
$ cd .agents/worktrees/hle-conformite && git apply --check /tmp/opencode/work/guards/guards.patch
Checking patch runtime/src/hle/cellFiber.cpp...
Checking patch runtime/src/hle/cellL10n.cpp...
Checking patch runtime/src/hle/cellMusicDecode.cpp...
Checking patch runtime/src/hle/cellSaveData.cpp...
Checking patch runtime/src/hle/sceNpTrophy.cpp...
Checking patch tests/check_hle_guard_budget.py...
(exit 0, HEAD ae9eb09d)
```

Vérifié aussi sur deux extractions vierges de `git archive HEAD` (26c2926e puis
ae9eb09d, même sortie), et le détecteur relancé sur celles-ci : 20 après application.

Contenu : 5 sources + `tests/check_hle_guard_budget.py`. 126 insertions, 6
suppressions — les 6 suppressions sont les 3 `if (...) pgw::fill(buf, ...)` d'une
ligne devenus des blocs gardés, les 2 tests de pointeur élargis (`flags_ea`/`count_ea`,
`pct_ea`) et le `MAX_WRITES = 38` remplacé par 20.

## Ce que la relecture du diff a attrapé

Mon premier passage sur `cellSaveDataGetListItem` a supprimé `pgw::fill(dir, 0,
0x38)` au lieu de l'encadrer : les trois `s64` et le `put_str` couvrent les 0x38
octets, donc aucun test ne l'aurait vu, et le handler aurait cessé de zéroter.
`git diff -U0 | grep '^-'` le montre en une ligne ; la relecture du diff est le seul
contrôle qui l'aurait attrapé. Le patch final ne supprime aucune ligne de code hors
les trois `if` transformés en blocs.

## Reste ouvert (hors périmètre, à ne pas perdre)

1. **Le détecteur sous-rapporte.** Sa règle `lhs = rhs` marque un pointeur comme
   gardé dès qu'il est *lu* dans une structure mappée (`buf = read32(set_buf+0x24)`).
   C'est ce qui cachait les trois chemins de liste ; il peut en cacher d'autres dans
   d'autres fichiers. La docstring dit « il sur-rapporte par construction » : c'est
   faux, et c'est la ligne à corriger avant de faire confiance au budget.
2. `UTF16stoUTF8s` et `L10nConvertStr` écrivent aussi par `memcpy`, que le détecteur
   ne voit jamais. Le premier est corrigé ici ; le second est déjà gardé (`:286`).
3. Les 17 restants sont justifiés par une garde dans l'appelant, pas dans la
   fonction qui écrit. Si un helper gagne un appelant non gardé, rien ne le
   signalera : soit le détecteur apprend à suivre les helpers, soit ils prennent la
   garde eux-mêmes (ils ne peuvent pas rendre de code d'erreur aujourd'hui, il
   faudrait leur donner un retour).

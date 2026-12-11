# Revue de cinq lots — hle-conformite

Auditeur : session séparée, documentaire. Aucun fichier du dépôt n'a été modifié.
Les mesures qui demandaient de compiler sont faites sur des copies jetables sous
`/tmp/opencode/audit` (archive de commit + contenu du dépôt) et sur la copie de
travail `/tmp/opencode/mut2-audit/tree` (mutation appliquée puis restaurée, comme
son propre `one.sh` le fait). Les artefacts cités sous `/tmp/opencode/work` et
`/tmp/opencode/dmux2` sont ceux des lots, relus tels quels.
Arbre audité : `/root/Dev/ps3/moteur/ps3base2/.agents/worktrees/hle-conformite`.
Référence : `/root/Dev/ps3/refs/rpcs3/rpcs3` (le lien `refs/` du worktree est absent).

## Avertissement : l'arbre a bougé pendant la revue

Les quatre commits nommés ne sont plus la pointe. À l'ouverture de la session la
branche était à `e2409868` (20:42) ; à la fin elle est à `b941dd8c` (20:53), soit
**huit commits de plus** — dont, à 20:52, `e216a20e` qui apporte précisément la
moitié manquante du lot 5 pendant que je l'auditais. Les quatre hashes nommés
appartiennent en outre à une généalogie qui a été rebasée :
leurs jumeaux sont `c8413eb0`, `501292a5`, `68135a79`, `9da44b96`, et le diff
entre chaque paire est **un seul fichier de doc** (`docs/unification/07-reprise.md`,
+32 lignes). Les constats ci-dessous valent donc pour les deux jeux de hashes.

```
$ git diff --stat 61d77426 c8413eb0 | tail -1
 docs/unification/07-reprise.md | 32 ++++++++
$ git log --oneline 9da44b96..HEAD | wc -l
8
$ git log --format="%h %ad %s" --date=format:"%H:%M" -4
b941dd8c 20:53 ecart 9.1 ferme par decision : le mode strict reste opt-in, et c'est mesure
e216a20e 20:52 outils: deux cles fantomes retirees du scan, et le vstubs lu cote Python
1edc9176 20:49 tests: le journal de refus de cellCelpEnc est lu, dernier trou de la revue par mutation
0008df8f 20:48 cellUsbd: RegisterExtraLdd valide son argument avant de refuser
```

« Le lot dmux en cours » n'existe pas comme commit : au moment où la tâche me
l'a désigné, c'était l'état de travail courant — la moitié Python des imports de
variable committée dans `1edc9176` et le lecteur `vstubs` de
`tools/inventory.py` encore non commité. C'est ce que j'audite au lot 5, et il a
été complété en `e216a20e` pendant la revue.

---

## Lot 1 — `61d77426` « sceNp2 : GetLocalNetInfo écrit ses trois champs, les trois autres valident »

### 1. Fait-il ce que le message dit ?

**Pour le contenu, oui ; pour le commit, non : il ne compile pas.**

Le code ajouté correspond exactement à la référence, vérifié ligne à ligne :

| élément | RPCS3 (`Modules/sceNp2.cpp`, `sceNp2.h`) | `runtime/src/hle/np.cpp` |
|---|---|---|
| ordre | init → argument → écriture (`:1832`, `:1839`) | idem (`np_hle.h:741-743`) |
| code non initialisé | `0x80022303` | `E_MATCH2_NOT_INITIALIZED` |
| taille exigée | `sizeof(SceNpMatching2SignalingNetInfo)` = 16 | `MATCH2_SIGNALING_NETINFO_SIZE` = 16 |
| champs écrits | offsets 4, 8, 12 (BE u32) | `vm::write32(netinfo+4/8/12)`, `memory.h:109` bswap |
| hors ligne | 0 / 0 / 2 | 0 / 0 / 2 |
| GetEventData | `not_an_error(bytes)`, 0 file vide | 0, rien écrit |
| ClearEventData | init puis CELL_OK | init puis CELL_OK |

La cohérence interne annoncée avec `cellNetCtl` est réelle :
`netctl_hle.h:162` `local_ip = 0`, `:341` `nat_type = 2`, `:344` `mapped_addr = 0`.

Mais `runtime/src/hle/np.cpp:410-411` appelle `np::MATCH2_SIGNALING_NETINFO_SIZE`
et `np::NetInfo`, qui **n'existent pas dans l'arbre de ce commit** : les 52 lignes
de `np_hle.h` (constantes, `NetInfo`, les trois fonctions de politique) ont été
committées dans `1da4f3dd`, le commit suivant, consacré aux imports de variable.

```
$ g++ -std=c++20 -fsyntax-only -I runtime/include -I runtime/src -I runtime/src/hle \
      -I third_party runtime/src/hle/np.cpp     # arbre de 61d77426
runtime/src/hle/np.cpp:410:64: error: 'MATCH2_SIGNALING_NETINFO_SIZE' is not a member of 'hle::np'
runtime/src/hle/np.cpp:411:15: error: 'NetInfo' in namespace 'hle::np' does not name a type
runtime/src/hle/np.cpp:426:27: error: 'match2_get_event_data' is not a member of 'hle::np'
runtime/src/hle/np.cpp:436:27: error: 'match2_clear_event_data' is not a member of 'hle::np'
```

`git grep signaling_local_net_info 61d77426` ne rend que `np.cpp`, `tests/np.cpp`
et la fiche d'audit — aucune déclaration. Le même défaut est dans le jumeau
rebasé `c8413eb0` (np_hle.h y compte 0 occurrence), donc **la branche porte un
commit non compilable dans son historique** : `git bisect` s'y arrête.

C'est la conséquence directe de l'inversion des deux lots : `1da4f3dd` porte,
en plus des imports de variable, les 52 lignes de `np_hle.h` **et** le passage de
`BUDGET` 17 → 13 de `tests/check_stub_success.py`, qui sont du lot 1.

### 2. Le test exerce-t-il le changement ?

**La politique, oui ; le handler, non.** `tests/np.cpp:471-508` appelle
`np::signaling_local_net_info`, `np::match2_get_event_data`,
`np::match2_clear_event_data` — les fonctions inline de `np_hle.h`. Ce qui n'est
exercé par personne :

- les trois `vm::write32` aux offsets 4/8/12 (le cœur du correctif) ;
- la lecture du champ `size` chez l'appelant et la garde `vm::range_mapped` ;
- le fait que `ret(ctx, …)` reçoive bien un code signé-étendu (le chemin
  handler → r3).

Or l'arbre a déjà le harnais exact pour ça : `tests/np3_handlers.cpp:33-110`
inclut `sceNp_3.cpp`, stube `hle::Reg` et `npdetail::np_state()`, et pilote le
handler avec un `ppu::Context` et de la mémoire guest réelle. Le même montage
était disponible pour les trois handlers de `np.cpp`. Le compte annoncé est
juste (`./np` → `np: 155 checks, 0 failures`), et `check_stub_success.py` rend
bien `13 handlers, 2 justified`.

### 3. Risque de régression

- **Écriture nouvelle** : oui, 12 octets guest, mais uniquement si `Matching2Init2`
  a réussi, et la sortie est bornée par `range_mapped(netinfo, 16)`. Aucun titre
  du dépôt n'est sur ce chemin aujourd'hui (voir plus bas), donc risque nul en
  pratique, positif en intention.
- **Changement de comportement par défaut** : réel, borné. `GetEventData` et
  `ClearEventData` rendaient 0 inconditionnellement ; ils rendent maintenant
  `0x80022303` avant `Matching2Init2` et `0x8002230a` sur `buf` nul. C'est ce que
  fait la console (règle AGENTS « an implemented syscall answers what the console
  answers »), mais un titre qui tolérait le 0 pour « pas d'événement » change de
  branche. Trois ports lifés importent ces deux exports (`out`, `out-mc` =
  Minecraft, `out-rdr` = RDR) ; deux importent `SignalingGetLocalNetInfo`.
  Aucun n'appelle `GetEventData` dans les journaux mesurés
  (`grep -c Matching2GetEventData gowa-runA/C/G.log` → 0).
- **Log par frame** : risque réel mais non mesuré. Les trois `LOG_INFO` sont
  émis **avant** le test d'init, et `LOG_INFO` est inconditionnel au niveau par
  défaut, avec mutex + `fflush` + `stderr` (`log.cpp:75-84`). `GetEventData` est
  typiquement sondé en boucle. Atténuation : tous les handlers NP2 de ce fichier
  logent déjà en `INFO` (68 occurrences), donc c'est cohérent avec le fichier —
  mais c'est le premier dont le motif d'appel est une boucle de polling.
- **Écart assumé et documenté** : pointeur non mappé → `INVALID_ARGUMENT` là où
  RPCS3 déréférence et faute. Convention du dépôt, et `tools/check-hle-guards.py`
  ne trouve aucune écriture non gardée dans `np.cpp` (17 ailleurs, aucune ici).

### 4. La dette nommée existe-t-elle ?

Le message ne nomme pas de dette ; il nomme deux faits. Les deux sont vrais :

- « `sys_net_finalize_network` importé par rc2 et ssx, servi en LLE » — vérifié :
  `/root/Dev/ps3/ports/ps3-port-rc2/lift/ppu/table.cpp:60310` et
  `ps3-port-ssx/lift/ppu/table.cpp:121241` l'importent, et `:61674` / `:122586`
  le résolvent en image 9 (`0x35021b0c`), donc jamais le handler HLE. (Lego
  l'importe aussi ; le message l'omet, sans conséquence.)
- « la référence implémente les quatre » — vérifié dans les quatre corps.

### Verdict lot 1 : **à corriger** — commit non compilable (moitié `np_hle.h` et
`BUDGET` dans le commit suivant), et test au niveau politique seulement alors que
le harnais handler existe.

---

## Lot 2 — `1da4f3dd` « runtime : un import de variable rend son ADRESSE, pas le premier mot de l'OPD »

### 1. Fait-il ce que le message dit ?

Oui pour le principe, et c'est un vrai défaut bien identifié :

- `ExportEntry.kind` en **fin** de structure, `ExportKind` 0/1/2/3
  (`image.h:73-115`). Conséquence assumée et chiffrée : `sizeof` passe de 32 à 40,
  soit +11,6 Ko sur 1457 entrées — la fiche le dit (`varimp-rapport.md:68`).
- `link_export()` (`export_link.h:60-80`) : fonction → `ld32(base, opd)`,
  variable → `opd` tel quel, TLS/inconnu → `CELL_ENOSYS` **nommé**.
- `call_import_inner` refuse un export non appelable au lieu d'appeler son
  premier mot (`ppu_runtime.cpp:1083-1100`).
- `link_variable_imports()` patché sur le seul entonnoir de chargement
  (`loader.cpp:134-141`), idempotent par `done[]`, avec refus nommés (image hors
  bornes, provider classé fonction, adresse non mappée, plage de refs hors
  bornes, type inconnu).
- `tools/inventory.py` émet aussi `kind` : la parité Python du *kind* est réelle
  (`tools/inventory.py:108-110`), pas seulement annoncée.

Deux défauts de fond, tous deux dans la partie **jamais exécutée** :

**a) Les refs de type 6 et 57 ne font pas ce que RPCS3 fait.** Le commentaire
d'en-tête (`ppu_runtime.cpp:270-277`) et la fiche (`varimp-rapport.md:117`)
affirment « encodage de `ppu_patch_refs` ». La référence dit autre chose :

```cpp
/* PPUModule.cpp:645-663 */
case 6:  value = (u16)(rdata >> 16) + (rdata & 0x8000 ? 1 : 0);   // arrondi
case 57: value = (u16)rdata >> 2;  // écrit dans ppu_bf_t<be_t<u16>,0,14>
```

`ppu_bf_t<T,I,N> = bf_t<T, 8*sizeof(T)-N-I, N>` (`PPUOpcodes.h:5`) : pour
`u16, I=0, N=14` le champ occupe les bits 15..2 et **les deux bits de poids
faible sont préservés**. Le code du dépôt (`ppu_runtime.cpp:372` et `:375`)
écrit `(value >> 16)` sans l'arrondi, et `(value - toc) & 0xFFFF` — une
soustraction de TOC qui n'existe nulle part dans la référence, qui écrase les
deux bits préservés (AA/LK d'un `bl`) et oublie le `>> 2`. Mesuré :

```
value=0x1000b8d8  t6 rpcs3=0x1001 ours=0x1000 DIFF
value=0x7fff8001  t6 rpcs3=0x8000 ours=0x7fff DIFF
value=0x7fff8001  t57 rpcs3=0x8000 ours=0x8001 DIFF
```

C'est exactement la faute que `AGENTS.md` interdit (« never transcribe a
structure, enum or table from memory ») : l'encodage a été décrit de mémoire, pas
relu. Inerte aujourd'hui (voir dette 3), faux le jour où un titre l'utilise.

**b) `if (!&image::import_var_count || !image::import_var_refs)` (`:292-293`)** :
la première moitié teste l'adresse d'un symbole faible non défini (0 → correct),
la seconde teste un tableau décayé — même chose, redondant mais pas faux. À
signaler seulement comme bruit.

### 2. Le test exerce-t-il le changement ?

**Non, pour l'essentiel.** `tests/var_import.cpp` (15 checks, exécuté :
`var_import: 15 checks, 0 failed`) couvre `link_export()` : classement, cas
« agrégat à cinq initialiseurs = fonction », refus nommés, journal. Il ne touche
**jamais** `link_variable_imports()` — les 111 lignes qui écrivent réellement
dans la mémoire guest : écriture BE, `addend`, les quatre types de ref,
l'idempotence, les cinq refus. Aucun test de l'arbre ne référence cette
fonction (`grep -rn link_variable_imports tests/` → rien).

La preuve apportée est un **diff de table générée** (16 lignes, uniquement les
variables — vérifié :
`diff dmux2/out/table.cpp work/varimp/dmux-new/table.cpp | wc -l` → 16, aucune
ligne de fonction). C'est une preuve sur le lifter, pas sur le runtime.

### 3. Risque de régression

- **Aucun changement pour les tables existantes** : `kind` absent = 0 = fonction,
  `ld32` inchangé. Le bloc `exports[]` d'une table non reliftée est identique à
  l'octet (vérifié sur l'A/B : sha256 du bloc identique entre `out-base` et
  `out-new`).
- **Nouveau coût** : `link_variable_imports()` à chaque `load_image`. Retour
  immédiat quand `import_var_count == 0` (cas de tous les ports actuels) ;
  O(imports × exports) au chargement sinon. Pas de coût par frame.
- **Nouveau comportement pour un port relifté** : un export classé variable
  appelé par un stub rend `CELL_ENOSYS` au lieu d'appeler un voisin — c'est le
  but, mais c'est un changement visible si le découpage `num_func/num_var` d'un
  firmware n'était pas celui attendu.
- **PE/COFF** : voir lot 3, le défaut y naît (émission conditionnelle).

### 4. La dette nommée existe-t-elle ?

Le message ne nomme pas de dette ; la fiche en nomme quatre. Trois sont vraies,
une est fausse :

1. « l'émission des tables est le lot suivant » — vrai, c'est `cca1d5a2`.
2. « relift obligatoire » — vrai, une table d'avant a `kind == 0` partout et le
   patch refuse explicitement.
3. « refs 4/6/57 implémentées mais non mesurées » — **demi-vrai** : non mesurées,
   oui ; « implémentées » au sens de la référence, non (défaut a ci-dessus).
   Vérifié sur les 142 PRX disponibles : `{1: 59}` — 59 refs, toutes de type 1.
   La branche est donc morte aujourd'hui.
4. « une ref visant du code échouerait au `pgw::write` » — **faux**.
   `vm::mark_immutable` (`memory.cpp:644-649`) n'est qu'un intervalle pour les
   diagnostics SPU ; rien ne protège la page, `pgw::write` réussit toujours. Une
   telle ref serait écrite sans bruit.

### Verdict lot 2 : **à corriger** — le code de patch des types 6 et 57 contredit
la référence (et son propre commentaire), et `link_variable_imports` n'est
exercé par aucun test.

---

## Lot 3 — `cca1d5a2` « lifter : les deux tables d'imports de variable, la moitié manquante du chaînon »

### 1. Fait-il ce que le message dit ?

Oui. `recomp/lift-rs/src/elf.rs:221-285` lit le champ `vstubs` à `0x20` — le bon
offset, vérifié contre la structure de RPCS3 (`PPUModule.cpp:677-699` :
`name 0x10`, `nids 0x14`, `addrs 0x18`, `vnids 0x1c`, `vstubs 0x20`) —, lit chaque
liste de refs terminée par `type == 0`, et `codegen.rs:902-926` émet
`import_var_refs[]` / `import_vars[]` après `export_count`, **seulement** si
l'image importe une variable. Le type émis est `ImportVarRef` comme annoncé
(`image.h:104-108`), et la table générée compile (`g++ -c` : rc=0).

J'ai vérifié la valeur produite **indépendamment** des deux lifteurs, en lisant
directement les octets du PRX :

```
$ python3 (lecture brute de reloc/libdmux.elf)
file 0x2660: type=1 addr=0x101025d8 addend=0
file 0x266c: type=0 addr=0x00000000 addend=0      <- terminateur
file 0x2678: type=1 addr=0x101025dc addend=0
file 0x2684: type=0 addr=0x00000000 addend=0
```

soit exactement les deux refs que la table générée contient. Les deux exports
fournisseurs (`g_cell_dmux_core_ops_pamf` 0x1000b8d8, `..._raw_es` 0x1000b910)
sont bien classés `1` dans `exports[]` et pointent dans l'image 0.

### 2. Le test exerce-t-il le changement ?

**Aucun test.** Ce commit n'ajoute pas une ligne de test : sa preuve est un A/B
manuel. Vérifié malgré tout :

- un seul fichier diffère entre `vstubs2/port/out-base` et `out-new` : `table.cpp`
  (`cmp` sur les cinq fichiers) ;
- le hunk est purement additif après `export_count` (12 lignes) ;
- le bloc `exports[]` est identique (même sha256 des deux côtés).

`recomp/lift-rs/check-parity.sh` existe mais n'est câblé à aucun `ctest`
(`grep -rn check-parity CMakeLists.txt tests/` → rien), et il **échoue déjà**
pour une raison antérieure : Python émet un bloc `inline_hook_sites[]` vide que
Rust n'émet pas. Lancé sur dmux avec l'arbre courant :

```
$ ./check-parity.sh /tmp/opencode/dmux2/images.json /tmp/opencode/nid_db.json …
python 7 file(s), rust 7 file(s)
differ (1): ppu/table.cpp          # 4 lignes : inline_hook_sites vide
```

Les blocs `import_var*` des deux sorties sont identiques (même md5). Donc la
parité de *ce* lot est réelle, mais le critère « parité » n'est pas vert et ne
peut pas l'être en l'état.

### 3. Risque de régression

- **Aucun pour un titre qui n'a pas de variable** : la table est identique à
  l'octet, ce que le `if !var_imports.is_empty()` garantit — au prix du défaut
  PE ci-dessous.
- **PE/COFF : régression réelle.** `image.h:130-145` dit que sur Windows les
  symboles de table sont des définitions **requises** (pas de données faibles en
  COFF) et que `tests/platform_image_table.cpp` ne sert qu'aux binaires de test
  (`CMakeLists.txt:103-126` : `PS3BASE_PLATFORM_IMAGE_TABLE` n'entre que dans les
  exécutables de test). Or c'est la **seule** table émise conditionnellement :
  `images[]`, `landmarks[]`, `function_spans[]`, `inline_hook_sites[]` sont
  toujours émis, même vides (`codegen.rs:834-880`). Un port Windows sans variable
  importée perdra donc `import_vars`, `import_var_count`, `import_var_refs`,
  `import_var_ref_count` à l'édition de liens.
- **Troncature silencieuse** : les deux listes de refs sont bornées à 64 sans
  message quand la borne est atteinte (`elf.rs:255`, `for k in 0..64`), alors que
  le message d'esprit « never a fake success » demande de nommer. Un ref list de
  plus de 64 entrées serait partiellement patché en silence.

### 4. La dette nommée existe-t-elle ?

« la parité Python n'est pas couverte, et elle divergerait sur une image qui
importe une variable » — **exacte à ce commit**, et même plus grave que dit : le
lifter Python ne lisait pas `vstubs` du tout, donc il n'émettait aucune table et
la sortie divergeait pour toute image à variable. Elle a été payée plus tard, en
deux morceaux (lot 5).

### Verdict lot 3 : **acceptable avec réserve** — le lifter fait ce qu'il annonce,
la preuve A/B est vérifiée ; mais émission conditionnelle = lien PE cassé, et
aucun test automatisé. À corriger : émettre les tables vides sur PE (ou définir
les quatre symboles ailleurs).

---

## Lot 4 — `e2409868` « tests : le troisième trou de la même famille »

### 1. Fait-il ce que le message dit ?

Oui : quatre ancrages littéraux ajoutés à `tests/reasons_test.cpp:100-120`
(`cellSail` doit contenir « absent », ne pas contenir « not loaded » ; `cellHttp`
doit contenir « not in this port », pas « not loaded »). Le trou décrit est
exactement celui que `mutations-tests.md:47-80` avait mesuré (94 checks, 0 échec
sur le texte faux).

### 2. Le test exerce-t-il le changement ?

**Oui, et je l'ai re-mesuré moi-même** sur `mut2-audit` (copie de travail, dépôt
intact) avec le texte mutant :

```
$ one.sh reasons_test reasons_text        # cellSail remis à « not loaded »
RESULT|reasons_test|reasons_text|build=ok|exit=1|fail_lines=2|reasons_test: 98 checks, 2 failed
[FAIL] the cellSail reason says the PRX is absent, the measured truth
[FAIL] and not the stale 'not loaded', which was false for three ports
$ ./reasons_test                          # arbre restauré
reasons_test: 98 checks, 0 failed
```

Le compte annoncé (98 / 0, 2 échecs sur le mutant) est donc exact, mesuré.

**Mais le trou n'est pas fermé pour tout.** Deux résidus, tous deux mesurés :

1. **Une valeur fausse dans la même raison passe encore 98/0.** J'ai remplacé
   « cellPamf 16 HLE » par « cellPamf 99 HLE » dans la raison `cellSail` :
   `reasons_test: 98 checks, 0 failed`. L'ancre épingle le *vocabulaire*
   (« absent » vs « not loaded »), pas les faits mesurés (48 imports, 16 HLE,
   21 bloqués) — qui sont précisément les chiffres qui vieilliront.
2. **`cellSsl` n'est pas ancré**, alors que `2bca3e0a` a corrigé trois entrées
   (cellHttp, cellSsl, cellSail) et que `mutations-tests.md:90-92` demande
   explicitement les trois. Et `cellHttpUtil` (`hle_unresolved.cpp:107`) porte
   toujours le texte que le lot précédent a déclaré faux : « libhttp.prx not
   loaded (LLE) » — deux diagnostics contradictoires dans la même table, l'un dit
   « absent de ce port », l'autre « pas chargé ». Ce n'est ni corrigé ni épinglé.

### 3. Risque de régression

Nul côté runtime : le commit ne touche que `tests/reasons_test.cpp` et une fiche.
Le seul risque est la fragilité : une reformulation de raison fera échouer le
test. C'est le prix voulu de l'ancrage.

### 4. La dette nommée existe-t-elle ?

Le message ne nomme pas de dette. Il affirme « Les trois sont fermes » à propos
des trois trous de la famille (BUDGET vs lui-même, expected_attr vs write_attr,
raisons vs elle-même) — les deux autres sont bien couverts (`mutations-tests.md`
les documente, et `spu91_test`/`vdec_codec` sont dans le tableau). Pour celui-ci,
la fermeture est partielle (voir 2). La fiche `mutations-tests.md` est honnête :
elle enregistre le trou *avant* correction, sans se réécrire après coup.

### Verdict lot 4 : **acceptable avec réserve** — le trou visé est fermé et
mesuré ; `cellSsl` non ancré et `cellHttpUtil` toujours faux.

---

## Lot 5 — le lot dmux en cours (parité Python des imports de variable)

État audité, et il a changé deux fois pendant la revue :

| instant | état | lifter Python sur dmux |
|---|---|---|
| `1edc9176` (20:49) | `analysis.py`/`codegen.py` committés, `inventory.py` non commité | `KeyError: 'refs'` |
| `e216a20e` (20:52) | `inventory.py` committé (lit `vstubs` à `0x20`) | table correcte, identique à Rust |
| `b941dd8c` (20:53) | idem | idem, re-mesuré |

Le commit `1edc9176` mélange deux lots : le journal de `celp_handlers` et la
parité Python du lifter. C'est lui qui laissait `analysis.py:99` lire
`v["refs"]` alors que `inventory.py` committé n'émettait pas cette clé.

### 1. Fait-il ce qu'il annonce ?

Oui maintenant. Le lecteur Python committé fait ce que le Rust fait, aux mêmes
offsets (`vstubs` à `0x20`, entrées de 12 octets, terminateur `type == 0`, borne
64, message si `vnids`/`vstubs` manquent). Exécuté sur l'archive de `b941dd8c` :

```
$ python3 codegen.py dmux2/images.json nid_db.json /tmp/out
variable imports 2 refs 2
```

et la table produite est identique à celle de Rust **et** à ce que j'ai lu dans
les octets du PRX (lot 3) :

```
const ImportVarRef import_var_refs[] = {
    {1, 0x101025d8, 0},
    {1, 0x101025dc, 0},
};
const ImportVarEntry import_vars[] = {
    {"cellDmuxPamf", 0x28B2B7B2u, "g_cell_dmux_core_ops_pamf", 1, 0, 1},
    {"cellDmuxPamf", 0x9728A0E9u, "g_cell_dmux_core_ops_raw_es", 1, 1, 1},
};
```

### 2. Le test exerce-t-il le changement ?

Non, et c'est ce qui reste : aucun test n'appelle le lifter Python sur une image
qui importe une variable. L'état intermédiaire le prouve a contrario — la branche
a porté pendant trois minutes un `HEAD` qui plantait sur la cible même du lot, et
`py_compile` ne pouvait pas le voir (mesuré sur l'archive de `1edc9176` :
`KeyError: 'refs'`). Le message de `1edc9176` l'annonçait à demi-mot (« sur une
image sans variable la sortie reste identique ») : la seule image vérifiée était
celle qui n'exerce pas le code.

### 3. Risque de régression

- Aucun sur les images sans variable (sortie identique).
- **Troncature silencieuse à 64** dans les deux implémentations : au-delà, les
  refs ne sont pas patchées et rien ne le dit. Même remarque qu'au lot 3.
- **`check-parity.sh` n'est pas un critère vert** : lancé sur dmux à `b941dd8c`,
  il diffère encore sur le bloc `inline_hook_sites[]` vide (Python l'émet, Rust
  non) — écart antérieur au lot, qui rend le script inutilisable comme gate ; il
  n'est d'ailleurs câblé à aucun `ctest`.

### 4. La dette nommée existe-t-elle ?

Oui : elle était réelle à `cca1d5a2` et elle est désormais payée. Le reproche
n'est pas la dette, c'est la découpe : `analysis.py` et `codegen.py` ont été
committés sans leur entrée, ce qui a laissé la branche non fonctionnelle pour la
cible du lot jusqu'à `e216a20e`.

### Verdict lot 5 : **acceptable** dans l'état actuel (`b941dd8c`) ; c'était
**à corriger** dans l'état où la tâche me l'a désigné (`1edc9176`). Reste à
traiter : la troncature à 64 non journalisée et le gate de parité rouge.

---

## Tableau de synthèse

| lot | le message dit vrai | le test exerce | risque titre | dette nommée réelle | verdict |
|---|---|---|---|---|---|
| `61d77426` sceNp2 | contenu oui, **commit non compilable** | politique seule, pas le handler | changement de code pour 3 ports, aucun sur chemin chaud ; log INFO par appel | pas de dette nommée ; les deux faits cités sont vrais | **à corriger** |
| `1da4f3dd` var import | oui pour le principe | **non** : `link_variable_imports` sans test | nul sur tables existantes ; ENOSYS sur variable appelée | 3 vraies, 1 fausse (« échouerait au pgw::write ») ; 6/57 faux vs RPCS3 | **à corriger** |
| `cca1d5a2` lifter | oui, vérifié sur les octets | **aucun test**, A/B manuel vérifié | **lien PE cassé** (tables conditionnelles) ; troncature 64 muette | oui, et plus grave que dit | **acceptable avec réserve** |
| `e2409868` raisons | oui | oui, mesuré (2 échecs sur mutant) | nul | « les trois sont fermés » : partiel (cellSsl, cellHttpUtil) | **acceptable avec réserve** |
| lot dmux en cours | oui sur le résultat | non (aucun test sur une image à variable) | nul désormais ; cassé (`KeyError`) jusqu'à `e216a20e` | oui, payée en deux morceaux mal découpés | **acceptable** (`b941dd8c`) ; **à corriger** dans l'état `1edc9176` |

## À corriger, par ordre de gravité

1. **`61d77426` / `c8413eb0` ne compile pas.** Le commit `np` doit porter ses
   `np_hle.h` et sa ligne de `BUDGET` ; le commit `varimport` ne doit pas les
   porter. Sinon `git bisect` est inutilisable sur cette branche.
2. **Un commit ne doit pas dépendre d'un fichier non commité.** `1edc9176` a
   laissé `HEAD` en `KeyError: 'refs'` sur toute image à variable, jusqu'à
   `e216a20e` trois minutes plus tard. C'est corrigé, mais c'est exactement ce que
   la règle « rebase, puis vérifie » du dépôt est censée empêcher.
3. **Refs de type 6 et 57** (`ppu_runtime.cpp:372`, `:375`) : réécrire contre
   `PPUModule.cpp:645-663` (arrondi du type 6 ; `(value & 0xFFFC)` avec les deux
   bits bas préservés pour le 57 — pas de soustraction de TOC), ou refuser le
   type par son nom tant qu'il n'est pas mesuré.
4. **`link_variable_imports` sans test** : le harnais existe
   (`tests/np3_handlers.cpp`, `tests/bgdl_handlers.cpp`), 111 lignes de patch
   mémoire guest le justifient.
5. **Émission conditionnelle des tables `import_var*`** : casser le lien PE d'un
   port sans variable. Émettre les tables vides, comme les quatre autres tables.
6. **Test du lot 1 au niveau du handler** : les trois `vm::write32` et la garde
   `range_mapped` ne sont exercés par rien.
7. **`cellSsl` non ancré, `cellHttpUtil` toujours au texte faux**, et les chiffres
   de la raison `cellSail` (48/16/21) non épinglés — une valeur fausse passe 98/0.
8. **Deux fiches à corriger sur un point de fait** : `varimp-rapport.md` §4.4
   (« une ref visant du code échouerait au `pgw::write` » : faux, rien ne
   l'empêche) et la troncature à 64 refs non journalisée dans les deux lifteurs.
9. Rappel de discipline, sans gravité de code : `1edc9176` porte deux lots
   (journal de cellCelpEnc + parité Python), et la parité n'est pas un critère
   vert (`check-parity.sh` diffère toujours sur `inline_hook_sites[]`, non câblé
   à `ctest`).

## Verdict

Deux lots sur cinq sont dans un état que je refuserais de merger tel quel :
un commit qui ne compile pas et dont la moitié est dans le commit suivant (lot 1),
et du code de patch qui contredit sa référence et n'est exercé par aucun test
(lot 2). Les trois autres tiennent : le diff de table du lot 3 est exact au byte
près — vérifié contre les octets du PRX, pas contre sa propre fiche —, le mutant
du lot 4 fait bien 2 échecs, et la parité Python du lot 5, cassée à l'instant où
la tâche me l'a désignée, est réparée à la pointe. Deux réserves de fond
subsistent sur ces trois-là : l'émission conditionnelle des tables casse le lien
PE, et la table de raisons garde `cellSsl` non ancré et `cellHttpUtil` au texte
faux. Ce sont les découpes de commits et deux transcriptions de mémoire (les refs
6/57, le « ça échouerait au pgw::write ») qui coûtent, pas les idées.

### Reproductibilité

```
# lot 1 : le commit ne compile pas
git archive 61d77426 | tar -x -C /tmp/x && cd /tmp/x
g++ -std=c++20 -fsyntax-only -I runtime/include -I runtime/src -I runtime/src/hle \
    -I third_party runtime/src/hle/np.cpp

# lot 2 : le test passe, mais ne touche pas le patch
/tmp/opencode/work/varimp/build-platform/var_import     # 15 checks, 0 failed
/tmp/opencode/audit/refcmp                               # types 6/57 vs RPCS3

# lot 3 : A/B (seul table.cpp bouge) et lecture des octets du PRX
for f in $(ls /tmp/opencode/work/vstubs2/port/out-base); do \
  cmp -s /tmp/opencode/work/vstubs2/port/out-base/$f \
         /tmp/opencode/work/vstubs2/port/out-new/$f || echo DIFF $f; done
python3 /tmp/opencode/audit/read_prx_vars.py /tmp/opencode/dmux2/libdmuxpamf.prx

# lot 3/5 : parité Python/Rust sur dmux (diffère sur inline_hook_sites, seul)
recomp/lift-rs/check-parity.sh /tmp/opencode/dmux2/images.json \
    /tmp/opencode/nid_db.json /tmp/opencode/audit/parity

# lot 4 : le mutant, mesuré (2 échecs / 98 checks)
cd /tmp/opencode/mut2-audit && sh one.sh reasons_test reasons_text

# lot 5 : l'état 1edc9176 plantait, l'état b941dd8c passe
git archive 1edc9176 | tar -x -C /tmp/h1 && cd /tmp/h1/recomp/ppu
python3 codegen.py …/dmux2/images.json …/nid_db.json /tmp/o1   # KeyError: 'refs'
git archive HEAD     | tar -x -C /tmp/h2 && cd /tmp/h2/recomp/ppu
python3 codegen.py …/dmux2/images.json …/nid_db.json /tmp/o2   # variable imports 2 refs 2
```

# Revue — cellUsbd, les neuf réponses mesurées

Auditeur. Rien modifié, aucun build, aucun jeu lancé.
Périmètre : `runtime/src/hle/cellUsbd.cpp` et `tests/refusal_handlers.cpp` du worktree
`/root/Dev/ps3/moteur/ps3base2/.agents/worktrees/hle-conformite`.

Vérification préalable de l'état : le HEAD du worktree est `8556e1c5`, mais
`59cb611c` en est un ancêtre et `git diff 59cb611c HEAD -- runtime/src/hle/cellUsbd.cpp
tests/refusal_handlers.cpp` est **vide** : les deux fichiers lus sont bien ceux du
commit annoncé. `docs/conformite/scan/usbd-impl.md` est identique à
`/tmp/opencode/fiches/usbd-impl.md` (312 lignes, diff vide hors espaces de fin).

Le prx n'est pas dans le worktree (`fw/` n'y est pas déployé) ; il est lu à
`/root/Dev/ps3/moteur/ps3base2/fw/4.91/libusbd.prx`, 47 296 octets, ELF64 MSB.
Segment texte : offset fichier `0xf0`, taille `0x9800`, vaddr = offset − `0xf0`.
Désassemblage complet par capstone 5.0.7 (`CS_ARCH_PPC`, `CS_MODE_64|CS_MODE_BIG_ENDIAN`),
9 500 instructions, adresses ci-dessous = vaddrs du prx. Les neuf stubs d'export sont
en `0x10`–`0xf60` et appellent l'implémentation interne par `bl`.

---

## 0. Verdict

Les six constantes sont **exactes**, vérifiées sur le prx et non sur un en-tête.
L'ordre « état, puis arguments » est **exact** pour les neuf, et même plus strict que
la fiche ne le dit : il y a **deux** portes, celle du stub d'export et celle de
l'implémentation.

`RegisterExtraLdd` refusé et `End` rendant `NOT_INITIALIZED` hors init sont
**défendables** ; le premier est même la seule réponse honnête.

En revanche **deux défauts réels** :

1. `cellUsbdScanStaticDescriptor` est soumis à la porte d'init alors que la console
   rend **0** avant `Init` (stub `0x380` : `li r10,0` … `bne 0x3bc` → retour par
   `0x3a8` qui rend `r10`, soit 0 ; interne `0x8c90` idem). L'implémentation rend
   `0x80110001` dans ce cas. Le test ne peut pas le voir.
2. `cellUsbdSetThreadPriority2` n'implémente que la **première** des deux
   comparaisons du firmware, et rend `0` sur le chemin de succès, ce qui est un faux
   succès au sens d'AGENTS.md. Le test **fige** d'ailleurs une valeur que la console
   ne rend pas.

---

## 1. Les constantes, une par une

Méthode : toutes les constantes du module sont construites en `lis rX,-0x7fef` +
`ori rX,rX,imm`. Balayage exhaustif du texte : **178 paires**, ensemble distinct
`{1,2,3,4,5,6,7,8,9,a,b,c,d,e,f,11,ff}`. Aucune autre constante `0x8011xxxx`
n'existe. En particulier **`0x80110010` n'est construite nulle part** : la
revendication de la fiche (§2) est juste, et l'implémentation a raison de ne pas la
déclarer « pour être complète ».

Corollaire utile : **aucune constante `0x8001xxxx` n'est construite dans ce module**.
L'affirmation de l'en-tête du fichier (« the console NEVER returns 0x80010002 here »)
est donc mesurée, pas rhétorique.

| constante de l'impl | valeur | sites dans le prx | verdict |
|---|---|---|---|
| `E_NOT_INITIALIZED` | `0x80110001` | 41 sites : chaque stub d'export (`0x48`, `0xb0`, `0x130`, `0x190`, `0x1e4`, … `0xf04`), `Init` `0x4d98`, `End` `0x48d0`, chaque porte interne | **exact** |
| `E_ALREADY_INITIALIZED` | `0x80110002` | **un seul** site, `0x4d9c` (branche « appelé deux fois » de `Init`) | **exact** |
| `E_INVALID_ARGUMENT` | `0x80110004` | 31 sites ; pertinents : `0x69ac` (`SetThreadPriority2`), `0x6c9c` (`RegisterExtraLdd`, pointeur NULL), `0x6aec` (`Register`, champ requis nul), `0x37a4` (`UnregisterExtraLdd`, descripteur invalide) | **exact** |
| `E_LDD_NOT_FOUND` | `0x80110009` | `0x350c`/`0x3528` et `0x37f4`/`0x3810` | **exact** — mais voir la note ci-dessous |
| `E_DEVICE_NOT_FOUND` | `0x8011000a` | `0x2f58` (`OpenPipe`, chemin d'échec `0x2f54`) ; `0x8c10`/`0x8c30` (`SetPrivateData`, `0x8c18`) | **exact** |
| `E_PIPE_NOT_FOUND` | `0x8011000d` | 10 sites : `0x9238`/`0x9254` (`ClosePipe` `0x9234`), `0x87f8`/`0x8818` (`Control`/`Interrupt`), plus la famille `0x79xx`/`0x7exx` | **exact** |

Note de fiche à corriger : la fiche §3.1 place le `0x80110009` de
`UnregisterExtraLdd` à `0x3520`. `0x3520` appartient à la fonction qui commence vers
`0x32c0` ; dans la fonction qui commence à `0x3598` (celle que les stubs appellent),
le site est `0x37f4`. Le **code** est juste, l'**adresse** de la preuve est fausse —
et la fiche est committée comme preuve, donc l'adresse compte.

Sur quoi je me fonde, sans ambiguïté : le prx lui-même. Les six valeurs sont celles
que le module construit, aux endroits où il les rend. Aucune ne vient de
`refs/rpcs3/.../cellUsbd.h` (dont la fiche a raison de dire que l'en-tête
`refs/ps3recomp/.../cellUsbd.h` est faux), et aucune n'est reprise de mémoire.

---

## 2. L'ordre des contrôles

**Exact, et il y a deux portes, pas une.** C'est le point où la fiche est en dessous
de ce que le prx montre.

**Porte du stub d'export** (tous les stubs, `0x38` … `0xf04`) :
`lwz r9,-0x8000(r2)` → `lbz r0,0(r9)` → `cmpwi` → si zéro, `r3 = 0x80110001` et
`blr` ; sinon `lwz r9,-0x7ffc(r2)` → si le pointeur d'instance est nul, encore
`0x80110001`. Tout cela avant de toucher le moindre argument : les seules
instructions exécutées avant le branchement sont des `mr` et des `std` de sauvegarde
de registres.

**Porte de l'implémentation interne** : `0x2ca0` (`OpenPipe`), `0x8ed0`
(`ClosePipe`), `0x8384` (transferts), `0x8a44` (`SetPrivateData`), `0x3598`
(`Unregister`), `0x6bd8` (`Register`), `0x8c3c` (`Scan`, l'exception). Chacune
commence par `lwz r9,-0x7fe8(r2)` puis `lbz r0,0(r9)` et rend `0x80110001` si zéro.
Exemple `OpenPipe` : `0x2ca0` charge le drapeau, `0x2cc0` compare, `0x2d14`
`bne 0x2d6c` ; le chemin non initialisé sort en `0x2d18` avec `r30 = 0x80110001`
posé en `0x2d08`. Les `mr r24,r4` / `mr r29,r5` de `0x2d04`/`0x2d00` sont des copies
de registres, pas des accès aux arguments.

**Le drapeau est bien le même des deux côtés** : `Init` l'écrit à 1 en
`0x5614`–`0x5620` (`li r0,1` ; `stb r0,0(r24)`), **après** avoir publié l'instance
(`0x4e38`, `stw r29,0(r28)`) et construit threads et files ; `End` l'efface en
`0x48f8` (`stb r0,0(r9)`, `r0=0`) **avant** `sys_usbd_finalize` (`sc 0x213`, `0x4ac0`)
et les jointures (`sc 0x8a`, `sc 0x2c`). Il n'existe donc aucun instant où le
drapeau est vrai avec un état à moitié construit.

Réserve honnête : les deux emplacements de TOC (`-0x8000` pour les stubs, `-0x7fe8`
pour les internes) ne se résolvent pas en adresse depuis le fichier — ils sont
relogés au chargement. Je conclus qu'ils désignent le même octet **par contradiction** :
rien d'autre dans le module n'écrit ce drapeau, donc s'ils étaient distincts aucun
export ne verrait jamais « initialisé » et le module serait mort. Ce n'est pas une
lecture de la table de relocation, c'est un raisonnement ; je le signale comme tel.

Conséquence pour l'implémentation : une seule `bool` au lieu des deux portes est
**observablement équivalent** (même code, même antériorité), et c'est acceptable.

---

## 3. Les deux décisions

### (i) `SetThreadPriority2` — comparaison juste, succès faux

Ce que fait le prx, instructions à l'appui :

- `0x696c` : `cmpw cr7,r5,r4` puis `bgt 0x69dc`, sinon `0x69a8` `lis r31,-0x7fef`
  / `0x69ac` `ori r31,r31,4` → `0x80110004`. Le stub `0xdd0` a passé
  `r3` = instance, `r4` = argument 1, `r5` = argument 2, `r6` = argument 3, tous
  `extsw` (donc signés). La comparaison de l'implémentation, `arg2 <= arg1`, est
  **exacte**.
- **Deuxième comparaison, absente de l'implémentation** : `0x69dc`
  `cmpw cr7,r5,r6` ; `0x69e0` `bge 0x69a8` → si `arg2 >= arg3`, encore
  `0x80110004`. La plage valide est donc `arg1 < arg2 < arg3`, pas `arg2 > arg1`.
- Chemin de succès : `sc 48` (`0x69ec`), puis `sc 47` sur `instance+8` (`0x6a08`),
  `sc 47` sur `instance+0x10` (`0x6a24`), avec un `sc 47` de restauration
  (`0x6a3c`) si le second échoue. Ce sont **deux** threads, ceux qu'`Init` crée.
  Le retour est le statut du dernier `sc`, 0 en cas de succès.

Jugement, franchement. La comparaison est défendable : c'est la branche du firmware,
elle ne dépend d'aucun état, et la reproduire est exactement « un syscall implémenté
répond ce que répond la console ». Le `ret(ctx, … : 0)` ne l'est pas : il dit à
l'appelant que les priorités des deux threads ont été changées alors qu'aucun thread
n'existe et qu'aucun `sc` n'a tourné. C'est la définition du faux succès que
`AGENTS.md` interdit, et c'est précisément la forme de panne que ce projet a déjà
payée (le `CELL_OK` d'un `sys_net` non implémenté, 7081 frame flips → zéro). La règle
applicable est la première — « Reserve explicit refusals for what genuinely is not
implemented, and name it in the log » — parce que la seconde ne peut pas être
satisfaite : nous n'avons pas les threads qui produisent la réponse.

Les deux issues acceptables : implémenter `Init` avec ses deux threads et les
`sc 47`/`48` (alors `0` est légitime), ou garder `0x80110004` pour la plage et rendre
un refus nommé et journalisé sur le chemin de succès. Ce qui n'est pas acceptable,
c'est `0` aujourd'hui.

Note pour le test : à cause de la comparaison manquante, l'assertion
`(1, 2, 0, 0) → 0` de la ligne 153 est une valeur que la console **ne rend pas**
(2 ≥ 0 → `0x80110004`).

### (ii) `RegisterExtraLdd` — défendable

`0x6bd8` : porte (`0x80110001`), puis `0x6c94` `cmpwi r4,0` → `0x6c9c`
`0x80110004` si le pointeur est nul, `0x6ca8`–`0x6cbc` les champs requis nuls →
encore `0x80110004`, puis `0x6e2c` `li r11,0x22f` (= 559) `sc`, puis 0 sur succès
(et `0x6fa8` sur échec du `sc`).

`sys_usbd_register_extra_ldd` (559) est déclaré dans `runtime/src/lv2/syscall_table.h`
avec `implemented = 0`. Rendre `0` depuis le HLE affirmerait qu'un LDD est enregistré
que rien ne détient : faux succès caractérisé. Le refus explicite et nommé est la
seule réponse honnête, et il est conforme au texte d'`AGENTS.md`. **Défendable.**

Un détail à corriger tant qu'on y est : le refus est placé **avant** la validation
d'argument, donc un pointeur NULL reçoit `ENOSYS` là où la console rend
`0x80110004`. Comme on refuse de toute façon, ce n'est pas dangereux, mais un refus
qui reste exact là où il peut l'être vaut mieux : valider (`0x6c94`) puis refuser.
Même remarque pour `UnregisterExtraLdd`, qui rend `0x80110009` pour **tout**
argument alors que `0x3640`–`0x3674` renvoie `0x80110004` quand le pointeur est nul
ou quand les champs `0/4/8/c` du descripteur sont nuls, et `0x37f4` (`0x80110009`)
seulement quand la recherche dans la liste échoue. Le test passe un tampon rempli
de `0xEE`, donc il atteint bien `0x80110009` ; c'est correct pour un descripteur
bien formé, pas pour tous.

---

## 4. `cellUsbdEnd` hors init

Défendable, et mieux établi que la fiche ne le dit (elle ne le mesure pas).

- Stub `0x180` : drapeau nul → `r3 = 0x80110001` (`0x190`/`0x198`) et retour ;
  instance nulle → encore `0x80110001` (`0x1c0`/`0x1c4`).
- Interne `0x48ac` : `r28 = 0x80110001` posé en `0x48bc`/`0x48d0`, `0x48e8`
  `beq 0x4b4c` quand le drapeau est nul, et l'épilogue `0x4b4c` rend `r28`.
- Succès : efface le drapeau (`0x48f8`), puis `sc 0x8a` (138), `sc 0x2c` (44,
  jointure), `sc 0x213` (531, `sys_usbd_finalize`), libère l'instance ; `r28`
  cascade sur les statuts, donc 0 si tout réussit.

Donc oui : la console rend `0x80110001` hors init, et `0` après init, et elle remet
l'état à zéro. L'implémentation reproduit exactement ce contrat observable. Rien à
changer, sauf que la fiche devrait citer `0x48b0`/`0x48e8` pour la lecture du
drapeau et `0x4b4c` pour le retour — `0x48f8` seul est l'effacement, pas la preuve du
refus.

---

## 5. Le test peut-il passer sur une faute ?

**Les codes sont comparés à l'identique**, pas à une plage ni à « non nul » : chaque
`CHECK` est un `==` contre un littéral hexadécimal (`0x8011000a`, `0x8011000d`,
`0x80110009`, `0x80110001`, `0x80110002`, `0x80110004`). `ret()` signe-étend en 64
bits (`gpr[3] = 0xFFFFFFFF8011000a`) et le helper tronque en `uint32_t` ; le prx fait
lui aussi `extsw r3,r31`, donc la comparaison porte bien sur la valeur de la console.
Ce point est bon.

`arg2 > arg1 → 0` : **oui, la branche est exercée** (ligne 153, `(1,2,0,0) → 0`) —
mais avec `gpr[5] = 0` comme troisième argument, et la console répond alors
`0x80110004` (2 ≥ 0). Le test ne se contente pas de manquer la comparaison
absentem, il **inscrit comme attendue une valeur fausse**. C'est le pire des deux
cas : un futur correcteur devra contredire un test vert.

Autres trous, par ordre de gravité :

- **`ScanStaticDescriptor` avant `Init` n'est pas testé.** Le seul appel du test est
  après `Init` et attend `0`, valeur que rendent aussi bien l'implémentation correcte
  que la fautive. Le défaut du §6 est donc invisible.
- **Une seule des neuf portes est testée avant `Init`** (ligne 131, `OpenPipe`). Si
  les huit autres passaient à `0` ou à un code du module, le test resterait vert.
- Après `End`, le test vérifie que la porte se referme (ligne 160) mais pas un second
  `End` (`0x80110001`) ni une ré-`Init` après `End` (`0`).
- `RegisterExtraLdd` est testé avec un tampon valide : le chemin « pointeur NULL →
  `0x80110004` » du firmware reste non couvert (cf. §3.ii).
- Le bloc `cellUsbd` n'appelle pas `untouched()` ; c'est justifiable (ces exports
  n'écrivent rien) mais alors un commentaire devrait le dire, sinon on croit à un
  oubli.

---

## 6. À corriger maintenant

1. **`cellUsbdScanStaticDescriptor` : retirer la porte.** Le stub `0x380` rend `0`
   quand le drapeau est nul (`li r10,0` en `0x390`, `bne` en `0x3a4`, retour en
   `0x3a8`) et `0` aussi quand l'instance est nulle (`0x3d8` → `0x3a8`) ; l'interne
   fait de même (`0x8c90`). L'implémentation actuelle rend `0x80110001` avant `Init`
   et contredit la fiche qu'elle cite. Ajouter l'assertion **avant** `Init`.
2. **`cellUsbdSetThreadPriority2` : deux corrections.** Ajouter `arg2 >= arg3 →
   0x80110004` (`0x69dc`/`0x69e0`) ; et remplacer `: 0` par un refus nommé et
   journalisé tant que `Init` ne crée pas ses deux threads (`sc 47`/`48` sur
   `instance+8` et `+0x10`), ou implémenter ces threads. Mettre le test à jour :
   `(2,1,·)` → `0x80110004`, `(1,2,0)` → `0x80110004`, plage valide → le refus.
3. **Test :** porter la porte avant `Init` sur les neuf (boucle sur une table),
   ajouter `Scan` avant `Init` → `0`, `End` deux fois → `0x80110001`, `Init` après
   `End` → `0`.
4. **Validation d'argument avant le refus** pour `RegisterExtraLdd` (`0x6c94` :
   NULL ou champ requis nul → `0x80110004`) et `UnregisterExtraLdd` (`0x3640`–
   `0x3674` → `0x80110004`, puis `0x80110009` seulement si la recherche échoue).
5. **Commentaires périmés :** l'en-tête du fichier dit encore « Two stay refused »
   comme si c'était la ligne de partage, et `CMakeLists.txt:828` annonce « the 19
   named refusals of cellUsbd and cellAdec » — deux affirmations fausses depuis ce
   commit.
6. **Fiche :** remplacer `0x3520` par `0x37f4` pour le `0x80110009` de
   `UnregisterExtraLdd`, et citer `0x48e8`/`0x4b4c` pour le refus de `End`.

## Acceptable

- Les six constantes : exactes, fondées sur le prx, et aucune n'est transcrite
  d'un en-tête.
- L'ordre « état puis arguments » pour les neuf, y compris la double porte ; une
  seule `bool` au lieu des deux portes est observablement équivalente.
- `RegisterExtraLdd` refusé avec un nom dans le log : seule réponse honnête tant que
  559 est absent.
- `End` rendant `0x80110001` hors init et `0` après : c'est ce que fait la console,
  aux deux niveaux (stub et interne).
- `Init` → `0` puis `0x80110002`, `OpenPipe`/`SetPrivateData` → `0x8011000a`,
  `ClosePipe`/transferts → `0x8011000d`, `UnregisterExtraLdd` → `0x80110009` sur un
  descripteur bien formé : conformes.
- La forme du test (codes exacts, tampon inviolé pour `cellAdec`) : bonne ; ce sont
  les cas choisis qui manquent, pas la méthode.

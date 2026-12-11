# `cellL10n::L10nConvertStr` — note de lecture (NID 931FF25A)

Référence lue : `refs/rpcs3/rpcs3/Emu/Cell/Modules/cellL10n.cpp` et `cellL10n.h`.
Runtime concerné : `runtime/src/hle/cellL10n.cpp` (worktree `hle-conformite`).
Aucun build, aucune modification du dépôt.

---

## Ce qu'il faut écrire pour que rc2 fonctionne

1. **Enregistrer le nom, pas le NID.** Le runtime résout par `(module, imp.name)`
   (`runtime/src/ppu_runtime.cpp:194-203`) et `imp.name` vient de l'image levée. Le titre
   importe `cellL10n` / `L10nConvertStr` / `931FF25A` ; il suffit donc d'ajouter
   `HLE_FUNC(cellL10n, L10nConvertStr)` dans `runtime/src/hle/cellL10n.cpp`. Tant que ce nom
   manque, `hle::find` rend null et le loader loggue `unresolved cellL10n::L10nConvertStr
   (0x931ff25a)`, puis la fonction est un stub qui ne fait rien.

2. **Six arguments, pas cinq.** `f(src_code, src, src_len, dst_code, dst, dst_len)` : deux
   identifiants de code page explicites, un pointeur de longueur source et un pointeur de
   longueur destination. L'actuel `l10n_convert_str` du runtime est une **autre** fonction
   (`A298CAD2`, 5 arguments, `cd = src<<16|dst`) : elle ne doit pas servir de modèle pour
   l'ordre des arguments.

3. **La conversion doit être pilotée par les deux code pages.** Le `l10n_convert_str` actuel
   ignore complètement `cd` : il lit toujours des unités UTF-16 et écrit de l'UTF-8. Écrire
   `L10nConvertStr` en dupliquant cette boucle donnerait un handler qui « réussit » pour
   n'importe quelle paire, y compris celles que rc2 demande réellement. Il faut une table
   code page → nom d'encodage et un convertisseur commun aux deux entrées.

4. **`*dst_len` en sortie = nombre d'octets effectivement écrits**, pas la taille requise, pas
   le nombre d'unités UTF-16, et **sans NUL terminal**.

5. **`dst == NULL` ne doit pas être passé tel quel à iconv.** Le mode « mesure » de la
   référence est cassé : glibc fait `abort()` (mesuré, §2 cas C). Si rc2 demande la taille
   requise, il faut compter dans un tampon local et rendre le compte.

6. **Quatre codes de retour** : 0 succès, 1 source illégale, 2 buffer trop petit, 3 code page
   inconnue. Une paire inconnue sort **avant** toute écriture, donc `*dst_len` est laissé
   intact.

7. **`src_len` et `dst_len` ne sont pas testés** par la référence (`*dst_len` et `*src_len`
   déréférencés en clair, §5). À nous de décider quoi faire d'un pointeur null : le lire
   donnerait une lecture à l'adresse invitée 0.

---

## 1. Signatures exactes

```
cellL10n.cpp:1693
s32 L10nConvertStr(s32 src_code, vm::cptr<void> src, vm::ptr<u32> src_len,
                   s32 dst_code, vm::ptr<void> dst, vm::ptr<u32> dst_len)

cellL10n.cpp:267
s32 _L10nConvertStr(s32 src_code, vm::cptr<void> src, vm::cptr<u32> src_len,
                    s32 dst_code, vm::ptr<void> dst, vm::ptr<u32> dst_len)

cellL10n.cpp:189   (le moteur commun, hors espace invité)
s32 _ConvertStr(s32 src_code, const void *src, s32 src_len, s32 dst_code,
                void *dst, s32 *dst_len, bool allowIncomplete)
```

Ordre des six arguments, position par position :

| # | registre | type invité | contenu |
|---|---|---|---|
| 0 | r3 | `s32` | code page source (`L10N_*`, §4) |
| 1 | r4 | pointeur invité | octets source |
| 2 | r5 | pointeur invité vers `u32` | longueur source **en octets** |
| 3 | r6 | `s32` | code page destination |
| 4 | r7 | pointeur invité | buffer destination, **peut être null** |
| 5 | r8 | pointeur invité vers `u32` | capacité en entrée / **octets écrits en sortie** |

`L10nConvertStr` (931FF25A) est un wrapper d'une ligne : il loggue puis appelle
`_L10nConvertStr` (lignes 1693-1697). `_L10nConvertStr` n'est **jamais enregistrée**
(aucun `REG_FUNC` la concernant, cf. `cellL10n.cpp:2789` pour la seule entrée publique) :
c'est un helper interne, pas un NID.

**La seule différence entre les deux déclarations est le `const` du 3e argument** :
`ptr<u32>` (inscriptible) pour `L10nConvertStr`, `cptr<u32>` (lecture seule) pour
`_L10nConvertStr`. C'est ABI-identique — deux adresses invitées de 32 bits — et
`_L10nConvertStr` ne réécrit pas `*src_len`. Une déclaration `ptr<u32>` est donc un
mensonge de typage, pas un contrat : **ne pas écrire `*src_len` en sortie** sans preuve
que rc2 l'attend.

`_ConvertStr` reçoit `dst_len` par valeur de pointeur hôte (`s32*`) et `src_len` par
valeur (`s32`) : à l'intérieur, seule la longueur destination est un paramètre d'entrée-
sortie.

---

## 2. Contrat de sortie de `*dst_len`

Le seul écrivain est `_L10nConvertStr` (ligne 269−272) : il lit `*dst_len` dans un local,
appelle `_ConvertStr`, puis réécrit le local dans `*dst_len` — **toujours**, quel que soit
le code de retour. Dans `_ConvertStr`, chemin non-Windows (lignes 213-263), la valeur
écrite est `capacité_entrée − espace_restant`, c'est-à-dire **les octets produits**.

### Cas A — conversion réussie (`dst` non null, tout tient)

- `*dst_len` = nombre d'octets écrits dans `dst`.
- Aucun terminateur n'est ajouté : le buffer n'est pas une chaîne C. Si l'appelant veut
  un NUL, c'est à lui de réserver la place et de l'écrire.
- Retour `ConversionOK` (0).
- `*src_len` n'est pas modifié.

### Cas B — buffer trop petit

- iconv renvoie `E2BIG` → `DSTExhausted` (2).
- `*dst_len` = octets écrits **avant** l'épuisement (`capacité − restant`). Le restant
  n'est pas nul en général : iconv n'écrit que des caractères entiers, donc il peut rester
  1 à 3 octets inutilisés. Autrement dit **`*dst_len` en échec n'est ni 0 ni la capacité**.
- Le buffer contient un préfixe valide de la sortie, tronqué sur une frontière de
  caractère.
- La source a été consommée partiellement et **personne ne le dit** : `src_len` est
  `cptr` et n'est pas réécrit. Un appelant qui veut reprendre la conversion là où elle
  s'est arrêtée ne peut pas le savoir par cette API.
- Capacité d'entrée à 0 : même chemin, `E2BIG` immédiat, `*dst_len = 0`, retour 2.

### Cas C — `dst` NULL

Deux choses distinctes :

- **L'intention déclarée** : mesurer. Le commentaire du code et la ligne 240
  (`char buf[16]`, avec `bufPtr` commenté) montrent que l'auteur voulait compter la sortie
  dans un tampon local et rendre la taille requise dans `*dst_len`, sans rien écrire chez
  l'appelant. `_L10nConvertStr` teste bien `dst` (`dst ? dst.get_ptr() : nullptr`, ligne
  270), donc le cas est prévu.
- **Le comportement réel sur Linux** : la branche passe `&dst` — c'est-à-dire le pointeur
  null — comme `outbuf` d'iconv (ligne 245). glibc ne renvoie pas d'erreur dans ce cas, il
  **abort** :

  ```
  Fatal glibc error: gconv.c:70 (__gconv): assertion failed: outbuf != NULL && *outbuf != NULL
  exit=134
  ```

  Vérifié sur cette machine avec un `iconv()` dont `*outbuf == NULL`. Le `char buf[16]`
  n'est jamais utilisé : c'est un bug de la référence, pas une subtilité de contrat.

**Conséquence pour nous** : implémenter le mode mesure nous-mêmes (compter dans un
tampon local, rendre le total) et ne jamais transmettre un buffer null au convertisseur
hôte. Si rc2 appelle avec `dst = NULL`, la référence RPCS3 mourrait sur cet appel ; rc2
survit donc soit parce qu'il ne le fait pas, soit parce qu'il ne l'a jamais fait sur
console. Le handler doit répondre sans tuer le processus.

Sur le chemin Windows (lignes 201-212) le contrat est différent : `DSTExhausted` sort
**avant** d'écrire et `*dst_len` n'est pas mis à jour du tout dans ce cas. Comme on
compile sur Linux, c'est le comportement iconv qui fait foi.

---

## 3. Codes de résultat

`cellL10n.h:6-12`, énumération anonyme, donc valeurs par ordre de déclaration :

| code | valeur | produit par |
|---|---|---|
| `ConversionOK` | 0 | iconv sans erreur ; **et** tout `errno` qui n'est ni `EILSEQ`, ni `E2BIG`, ni `EINVAL` (voir piège 4) |
| `SRCIllegal` | 1 | `EILSEQ` (séquence multioctet invalide **ou** caractère non représentable dans la code page cible) ; `EINVAL` quand `allowIncomplete == false` (séquence tronquée en fin de source). `L10nConvertStr` passe `false` (ligne 270) |
| `DSTExhausted` | 2 | `E2BIG` : le buffer destination ne peut pas recevoir le prochain caractère complet |
| `ConverterUnknown` | 3 | l'un des deux identifiants n'est pas dans la table : `_L10nCodeParse` rend `false` **et** laisse le code à sa valeur initiale 0 (lignes 191-199). Sortie avant `iconv_open`, donc rien n'est lu ni écrit |

Détails qui comptent :

- Le test d'inconnu est `(!parse_ok && code == 0)`, pas `!parse_ok`. Sur Linux tous les
  cas reconnus rendent `true` et l'échec laisse `retCode` intact : la variable étant
  initialisée à 0 aux lignes 191-192, le test équivaut à « parse a échoué ». Sur Windows
  la distinction sert à séparer « reconnu mais pas une code page OEM » (`retCode = 65001`
  et `return false`) de « inconnu » (`retCode = 0`). Reproduire la condition telle quelle,
  pas la simplifier en `!parse_ok`, sinon UTF-8/UTF-16/UTF-32/UCS-2/UCS-4 changeraient de
  camp selon la plateforme.
- `ConverterUnknown` est le seul code où `*dst_len` garde sa valeur d'entrée, et il est
  aussi le seul qui sorte sans avoir touché au buffer.
- `EINVAL` avec `allowIncomplete == true` (utilisé seulement par `_L10nConvertChar`, pas
  par `_L10nConvertStr`) écrit `*dst_len = -1`. Hors périmètre, mais ne pas confondre les
  deux chemins si la table est factorisée : le `-1` ne doit pas fuiter dans
  `L10nConvertStr`.
- Il n'existe **aucun** code « argument null » ni « non implémenté » : les quatre valeurs
  ci-dessus sont tout l'espace de retour.

---

## 4. Code pages

`cellL10n.h:30-105`, énumération anonyme, valeurs consécutives à partir de 0, avec
`_L10N_CODE_` comme sentinelle (= 52). La colonne « iconv » est le nom que
`_L10nCodeParse` construit (`cellL10n.cpp:86-145`, branche non-Windows) et la colonne
« dispo » est **mesurée sur cette machine** (`iconv -f <nom> -t UTF-8 </dev/null`).

| val | nom PS3 | chaîne iconv | dispo |
|---|---|---|---|
| 0 | `L10N_UTF8` | `UTF-8` | oui |
| 1 | `L10N_UTF16` | `UTF-16` | oui, **mais BOM** |
| 2 | `L10N_UTF32` | `UTF-32` | oui, **mais BOM** |
| 3 | `L10N_UCS2` | `UCS-2` | oui |
| 4 | `L10N_UCS4` | `UCS-4` | oui |
| 5..15 | `L10N_ISO_8859_1` … `_11` | `ISO-8859-1` … `ISO-8859-11` | oui |
| 16..19 | `L10N_ISO_8859_13` … `_16` | `ISO-8859-13` … `ISO-8859-16` | oui (pas de `-12`, elle n'existe pas) |
| 20 | `L10N_CODEPAGE_437` | `CP437` | oui |
| 21 | `_850` | `CP850` | oui |
| 22 | `_863` | `CP863` | oui |
| 23 | `_866` | `CP866` | oui |
| 24 | `L10N_CODEPAGE_932` = `L10N_SHIFT_JIS` | `CP932` | oui |
| 25 | `_936` = `L10N_GBK` | `CP936` | oui |
| 26 | `_949` = `L10N_UHC` | `CP949` | oui |
| 27 | `_950` = `L10N_BIG5` | `CP950` | oui |
| 28 | `_1251` | `CP1251` | oui |
| 29 | `_1252` | `CP1252` | oui |
| 30 | `L10N_EUC_CN` | `EUC-CN` | oui |
| 31 | `L10N_EUC_JP` | `EUC-JP` | oui |
| 32 | `L10N_EUC_KR` | `EUC-KR` | oui |
| 33 | `L10N_ISO_2022_JP` = `L10N_JIS` | `ISO-2022-JP` | oui |
| 34 | `L10N_ARIB` | `ARABIC` | oui (alias glibc) |
| 35 | `L10N_HZ` | `HZ` | **NON** |
| 36 | `L10N_GB18030` | `GB18030` | oui |
| 37 | `L10N_RIS_506` = `L10N_MUSIC_SHIFT_JIS` | `Shift_JIS` | oui |
| 38..51 | `CP852, CP1250, CP737, CP1253, CP857, CP1254, CP775, CP1257, CP855, CP858, CP860, CP861, CP865, CP869` | mêmes noms | oui |
| 52 | `_L10N_CODE_` | — | sentinelle de borne, rejetée |

**Paires qui marchent réellement** : sur cette machine, 51 des 52 identifiants ont un nom
iconv résolvable, donc *toutes* les paires entre ces 51 noms s'ouvrent (iconv fait la
composition interne). La seule paire impossible est celle qui touche `HZ` (35), et le
résultat n'est pas une erreur : voir piège 4. Aucune conversion n'est donc à écrire à la
main — sauf le mode mesure (§2 cas C).

Attention : les tables RPCS3 notent elles-mêmes `L10N_ARIB` → `ARABIC` comme un TODO et
`L10N_RIS_506` → `Shift_JIS` comme une approximation. La disponibilité d'un nom ne
prouve pas que la sémantique PS3 est respectée ; elle prouve seulement que l'appel
n'échoue pas.

---

## 5. `src_len` ou `dst_len` NULL

**Aucun test.** Les trois lignes du helper, `cellL10n.cpp:269-272` :

```c
	s32 dstLen = *dst_len;
	s32 result = _ConvertStr(src_code, src.get_ptr(), *src_len, dst_code, dst ? dst.get_ptr() : nullptr, &dstLen, false);
	*dst_len = dstLen;
```

`*dst_len` (269), `*src_len` (270) et `*dst_len =` (271) sont des déréférencements
inconditionnels. Le seul argument testé est `dst` (270). `src` non plus n'est pas testé :
`src.get_ptr()` rend null et c'est iconv qui lit à l'adresse 0.

Dans l'espace invité de RPCS3, `vm::ptr::operator*` sur null ne lève pas : il rend une
référence à l'offset 0 de la base mémoire invitée. Un `dst_len` null donne donc une
capacité lue dans les premiers octets de la mémoire invitée (généralement l'en-tête ELF)
et une écriture au même endroit. C'est silencieux et faux, pas un plantage.

Pour nous : garde explicite, log nommant l'argument null, et pas de conversion avec une
longueur fantôme. Choix retenu pour la fiche — `src_len` null : log + `SRCIllegal` (1),
rien n'est écrit, aucune lecture invitée ; `dst_len` null : conversion normale si `src_len`
est valide, écriture dans `dst` si non null, et pas de write-back (log une fois). Divergence
assumée et commentée, parce que la référence n'offre pas de contrat utilisable ici.

Comparer avec le voisin : `UTF16stoUTF8s` fait un `ensure(src_len && dst_len)` explicite
(`cellL10n.cpp:2350`) — un `ensure`, pas un refus propre. La bibliothèque n'est pas
cohérente sur ce point.

---

## 6. Ce que rc2 importe réellement

Sources : `docs/conformite/data/console-map.json` (clé `modules.cellL10n`) et
`/tmp/opencode/inv/{rc2,gta,lego,ssx}.json`.

| module | nom | NID | jeux |
|---|---|---|---|
| cellL10n | `L10nConvertStr` | `931FF25A` | **rc2 seulement** |

C'est tout. Le module `cellL10n` n'est importé par aucun autre titre des relevés
(`gta` : 0, `lego` : 0, `rc2` : 1, `ssx` : 0 occurrences du module), et rc2 n'importe
qu'une fonction de ce module. Le bloc complet, dans `rc2.json` :

```
{"module": "cellL10n",
 "functions": [{"nid": "931FF25A", "name": "L10nConvertStr",
                "stub_slot": "0x12e1a30", "stub_target": "0x1225b9c"}],
 "variables": [], "tls": 0}
```

Donc : **rc2 n'importe ni `l10n_get_converter` (`CC1633CC`) ni `UTF16stoUTF8s`
(`E6F5711B`) ni `l10n_convert_str` (`A298CAD2`)**. Les handlers déjà écrits pour ces
trois noms ne sont jamais atteints par ce titre — ce sont les fonctions d'un autre titre
(celui dont l'UI sortait sans libellés). Le seul handler qui compte pour rc2 est celui qui
manque.

Pour référence, ce que la table RPCS3 déclare sur les voisins, tous marqués
`implemented` dans `console-map.json` (`modules.cellL10n.rows`) :
`L10nConvertStr` `931FF25A`, `l10n_convert_str` `A298CAD2`, `l10n_get_converter`
`CC1633CC`, `UTF16stoUTF8s` `E6F5711B`, `L10nConvert` `1AC0D23D` (celui-là en `stub`).

Détail utile : `l10n_get_converter` (`cellL10n.cpp:2149-2160`) a un `return` avant son
test de borne, donc le `0xffffffff` annoncé pour un code page hors table est du code
mort ; le runtime actuel fait la même chose (`(src << 16) | dst`), et c'est cohérent.

---

## 7. Cinq pièges

**1. `*dst_len` est un compte d'octets écrits, jamais une taille requise.**
La lecture naturelle — « capacité en entrée, taille nécessaire en sortie » — est fausse :
en succès c'est le nombre d'octets déposés dans `dst`, en `DSTExhausted` c'est le nombre
d'octets déposés **avant** l'épuisement (avec 1 à 3 octets de capacité gâchés), et en
`SRCIllegal` c'est ce qui avait été converti avant la séquence fautive. La taille requise
n'est rendue que par le mode mesure, et ce mode est cassé. Corollaire : ne jamais
concaténer deux appels en réutilisant `*dst_len` comme « reste de capacité » ; et se
souvenir que le voisin `UTF16stoUTF8s` écrit, lui, des **octets** dans `*dst_len` **et**
les unités consommées dans `*src_len` (`cellL10n.cpp:2374,2385,2399`) — notre runtime y
écrit des unités, divergence à corriger le jour où un appelant s'en sert.

**2. `dst = NULL` tue le processus si on recopie la référence.**
Ce n'est pas une erreur de conversion, c'est un `abort()` de glibc (`gconv.c:70`,
`outbuf != NULL && *outbuf != NULL`) parce que la branche « mesure » passe le pointeur
null à iconv au lieu du `char buf[16]` qu'elle déclare. Une réimplémentation qui
« suit la référence » transforme un appel de mesure en arrêt du jeu. Compter soi-même.

**3. Les deux fonctions ne sont pas interchangeables : 6 arguments contre 5.**
`L10nConvertStr` (`931FF25A`) : `(src_code, src, src_len, dst_code, dst, dst_len)`.
`l10n_convert_str` (`A298CAD2`) : `(cd, src, src_len, dst, dst_len)` avec
`cd = src_code<<16 | dst_code`. Router l'un vers l'autre sans adapter les arguments
décale tout d'un cran : `dst_code` est lu dans `src_len`, `dst` dans `dst_code` (donc
l'adresse destination devient un entier de code page, typiquement 24 ou 0), et `dst_len`
dans `dst` — c'est-à-dire une écriture de longueur dans le buffer de sortie. Le symptôme
est une corruption silencieuse, pas un refus. rc2 appelle la version **6 arguments**.

**4. `iconv_open` n'est pas vérifié : un nom manquant produit un faux succès.**
Ligne 215, le handle n'est jamais comparé à `(iconv_t)-1`. Mesuré avec `HZ` (code page
35, absent de glibc) : `iconv_open` rend `-1`, `iconv` rend `(size_t)-1` avec
`errno = EBADF`, aucun des trois cas testés ne correspond, donc `_ConvertStr` retourne
`ConversionOK` **avec zéro octet écrit et `*dst_len` inchangé**. Un appelant reçoit
« réussi » et convertit ensuite une mémoire non initialisée. Vérifier le handle et, si
l'ouverture échoue, choisir explicitement : `ConverterUnknown` est le seul code qui
décrive « cette paire n'existe pas ici ». Cela vaut pour toute machine dont l'iconv
diffère du glibc de développement.

**5. UTF-16/UTF-32/UCS-2/UCS-4 : BOM et boutisme ne sont pas ceux de la console.**
Mesuré ici : `UTF-8 → UTF-16` émet `FF FE` en tête (BOM, 2 octets) **et** le BOM est
compté dans `*dst_len` ; `UTF-8 → UTF-32` émet `FF FE 00 00` (4 octets) ; `UCS-2` et
`UCS-4` n'émettent aucun BOM. En entrée, `UTF-16` **sans** BOM est lu en little-endian par
ce glibc (octets `41 00` → `A`), ce que POSIX ne garantit pas ; `UCS-2` est fixed-width
2 octets natif. Une conversion demandée par un titre qui stocke de l'UCS-2LE doit donc
passer par `UCS-2LE` / `UTF-16LE` explicites : laisser la table envoyer `UTF-16` ajoute un
préfixe invisible de 2 octets qui décale toute la suite et fait échouer le rendu, sans
aucun code d'erreur.

**Bonus — le log est au niveau `error`, à chaque appel.** Ligne 1695, `L10nConvertStr`
loggue en `error` **avant** de convertir, inconditionnellement. Recopier ce niveau noie
le journal de rc2 sous des erreurs qui n'en sont pas ; loguer en `info`/`trace` et garder
`error` pour un code page inconnu ou un argument null.

---

## Preuves exécutées (lecture seule, pas de build)

```
# disponibilité des noms iconv de la table, boucle sur les 37 noms distincts
FAIL HZ        (tous les autres OK : UTF-8, UTF-16, UTF-32, UCS-2, UCS-4,
                ISO-8859-*, CP437/850/863/866/932/936/949/950/1251/1252,
                EUC-CN/JP/KR, ISO-2022-JP, ARABIC, GB18030, Shift_JIS, CP852...)

# handle invalide, exactement ce que fait _ConvertStr
iconv_open(HZ) = -1 errno=22
iconv on bad handle r=-1 errno=9 (Bad file descriptor) ol=16   -> ConversionOK, 0 octet

# mode mesure, outbuf null
Fatal glibc error: gconv.c:70 (__gconv): assertion failed: outbuf != NULL && *outbuf != NULL
exit=134

# BOM en sortie
printf 'A' | iconv -f UTF-8 -t UTF-16  -> fffe 4100
printf 'A' | iconv -f UTF-8 -t UTF-32  -> fffe 0000 4100 0000
printf 'A' | iconv -f UTF-8 -t UCS-2   -> 4100
printf 'A' | iconv -f UTF-8 -t UCS-4   -> 0000 0041

# E2BIG : caractère de 3 octets, buffer de 2
r=-1 errno=7 (E2BIG) il=3 ol=2 wrote=0 consumed=0   -> DSTExhausted, *dst_len = 0
```

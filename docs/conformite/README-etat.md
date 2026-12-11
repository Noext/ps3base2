# Chantier conformite HLE -- etat pour reprendre

Branche `hle-conformite`, HEAD `e2409868`, **22 commits devant `unifie`** et **3
derriere** (`e27c21c3`, `e741eb33`, `b7556bab`, dont un commit et son revert),
arbre propre (4 journaux non suivis : `bgdl_test.log`, `reasons_test.log`,
`rsx2_test.mirror.log`, `unresolved_import.log`). Date : 2026-12-11.

## 1. Ferme, et sa preuve

| quoi | chiffre | preuve |
|---|---|---|
| imports des 4 jeux | **558 distincts, 0 sans reponse** : 277 corps, 20 refus nommes, 261 servis par une image liftee (registre 560 cles) | `docs/conformite/data/console-map.json` ; compte du code au tip dans `docs/progress.md` |
| ecarts | **62 lignes, 60 soldees, 2 ouvertes** (3.1 cxml, 10.4 cellFont ; 9.1 SPU ferme par decision le 2026-12-11) | `01-ecarts.md`, `audit/correspondance-finale.md` |
| LLE des 3 ports | 6 modules, chaque NID importe resout vers un OPD dont le corps est lifte ; 1 342 exports | `audit/lle-apres-lifts.md`, `audit/lle-trois-ports.md` |
| tests | np **155**, reasons **98**, var_import **15**, spu91 76, vdec 82, savedata 33, unresolved 24 -- 0 echec | `ctest -R` sur ces sept cibles, sortie de chacune dans son en-tete |

Passe globale : sandbox `hle-conformite-xl`, 133 cibles, 129 vertes, 0 echec
d'assertion, 4 sans verdict pour dependance absente ; releve anterieur aux lots
ci-dessous.

## 2. Les cinq lots depuis cette page

**5 modules medias verifies port par port** (`58b928a8` ; le lift est dans le
port lego, `b5455d1`). Six points PASS : `port.json` 18 entrees avec les 5
nouvelles en fin, 5 ELF64 BE PRX dans `Game/fw`, `table.cpp` image_count 19 et
1457 exports avec les bases 0x3f000000 a 0x43000000, couverture 25/25 18/18 7/7
6/6 3/3, 0 chevauchement entre les deux bandes. Imports morts de libsail :
**48 -> 21**, exactement cellDmux 13 + cellAdec 8. `audit/ports-verif.md`.

**Les quatre `ret(ctx,0)` de `np.cpp` tranches** (`61d77426`). Un seul faux
succes au sens plein : `sceNpMatching2SignalingGetLocalNetInfo` ecrit desormais
`localAddr`/`mappedAddr`/`natStatus` a 0/0/2 hors ligne. Les trois autres sont
des no-ops legitimes auxquels manquaient des controles d'argument ; aucun
`CELL_ENOSYS` invente, la reference les implemente tous les quatre.
`audit/ret0-trancher.md`.

**Import de variable, cote runtime** (`1da4f3dd`). `ExportEntry.kind` en fin de
structure, donc les 1457 lignes existantes restent byte-identiques ;
`link_export()` rend l'adresse de la donnee pour une variable et le code de
l'OPD pour une fonction ; `link_variable_imports()` patche les refs au
chargement. Preuve : re-lift de libdmuxpamf, 16 lignes de diff, les 6 variables
seules. `audit/varimp-rapport.md`.

**Import de variable, cote lifter** (`cca1d5a2`). Les tables
`import_var_refs[]` et `import_vars[]` sont emises apres `export_count`, typees
`ImportVarRef` (le nom de `runtime/image.h` ; `ImportRef` ne compilerait pas).
A/B sur le port dmux : seul `table.cpp` change, hunk additif, `exports[]`
identique a l'octet. `audit/vstubs2-rapport.md`.

**Troisieme trou de test ferme** (`e2409868`). `reasons_test` comparait la table
de raisons a elle-meme : remettre le texte faux de `2bca3e0a` laissait 94
checks, 0 echec. Deux ancrages litteraux desormais (cellSail dit « absent » et
pas « not loaded » ; cellHttp dit « not in this port »). 98 checks sur l'arbre,
2 echecs sur le mutant. Les trois trous de la famille (BUDGET, `expected_attr`
contre `write_attr`, table de raisons) sont fermes. `audit/mutations-tests.md`.

## 3. Ce qui reste

- **Les 2 ecarts ouverts**, tous hors parc et mesures a 0 import : 3.1 `cxml`
  (35 symboles), 10.4 `cellFont`/`cellFontFT`/`cell_FreeType2` (85+43+155
  fonctions). 9.1 (commande/canal SPU inconnus) est **ferme par decision**
  depuis le 2026-12-11 : aucune trace sur les titres dont on garde le journal,
  aucun lift ne touche le canal 9, le defaut journalise et compte,
  `PS3BASE_SPU_STRICT_CHANNELS=1` reproduit l'arret de la reference.
- **Les 21 imports medias de libsail** : cellDmux 13 + cellAdec 8. La chaine de
  liaison des variables est complete depuis `1da4f3dd` et `cca1d5a2` ; il reste
  a lifter `libdmuxpamf` (59 fonctions, 21 imports servis) et a decider
  `cellAdec` (26 variables sur 23 modules de codec, dont 9 sans fournisseur).
  `audit/data-import-lifter.md`, `audit/adec-faisabilite.md`.
- **Dette de parite Python** : `recomp/ppu/codegen.py` emet le `kind` mais pas
  les deux tables de variables ; elle divergerait sur toute image qui importe
  une variable. Aucun port actuel n'en lifte, d'ou la dette differee.
- **`celp_handlers`** : ne lit toujours pas le journal de refus, un budget de
  log a zero n'est pas distingue ; l'audit par mutation ne l'a pas re-teste.
- **La capture SPU** : la table AOT est l'instantane d'une session a une seed
  (1199 blocs captures, interpretes 74,55 % -> 0,00 %). La boucle
  `GOWA_SPU_RECORD` -> `recomp/spu/codegen.py` -> rebuild reste a reconduire
  jusqu'a convergence. `docs/findings/spu-aot.md`.
- Hors perimetre, inchange : AVC reel = lot separe (la table de version vit
  dans `libavcdec`).

## 4. Fusion

Rebaser d'abord (la branche est **3 commits derriere** `unifie`), puis
`git merge --ff-only` ; jamais de merge commit. **22 commits** a fusionner,
0 en retard apres rebase. Reserve : `0908c791` ne compile pas seul -- son
`cellVdec.cpp` inclut `runtime/include/runtime/vdec_codec.h`, livre par le
commit suivant `1832ef1c` -- donc fusionner le bloc, pas de cherry-pick ni de
bisect commit par commit. Les hashes cites dans certaines fiches viennent
d'histoires reecrites (`d0d73f71`, `d4a62e5d`) ; `b5455d1` est un commit du
port lego. Seuls `git log unifie..HEAD` font foi.

## Deux commits ne construisent pas seuls, et voici la sortie

`git bisect` s'arrete sur deux commits intermediaires, mesures par `g++
-fsyntax-only` sur une archive fraiche de chacun :

| commit | erreur |
|---|---|
| `0f9d99d0` (sceNp2 GetLocalNetInfo) | `MATCH2_SIGNALING_NETINFO_SIZE` n'est pas un membre de `hle::np` -- il arrive avec `d0c3e7cc` |
| `2ac04ff6` (cellVdec, huit codecs) | `runtime/vdec_codec.h` n'existe pas encore -- il arrive avec `ae8de865` |

Les deux blocs ont ete replies sur une branche de travail `hle-fold` (30 commits
reecrits, chacun des deux verifie : `rc=0` sur l'archive du commit seul), mais elle
n'a pas ete fusionnee : `unifie` contient deja ces commits, donc la replier
demande de reecrire l'histoire de l'agent unif, ce qui est exclu.

**En pratique** : `git bisect --skip` sur ces deux hashes, ou cherry-pick du bloc
de deux commits. Le contenu du tip est correct et construit.


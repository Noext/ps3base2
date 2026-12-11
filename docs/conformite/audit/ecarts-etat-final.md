# Écarts : état final après les lots

> **Mis a jour le 2026-12-11 (HEAD `2bca3e0a`)** : deux des cinq ouverts listes
> ci-dessous sont fermes depuis ce releve, qui est celui de `d4a62e5d` (19:42).
> 10.1 ne tient plus : `d59122e4` (20:11) supprime l'override `libsmvd2`
> (`cellVdec.cpp:580-597`), le PRX repasse en LLE. 10.2 non plus : `d0d73f71`
> (20:01) refuse les codecs non implementes en `CELL_ENOSYS` sans ecrire `attr`
> (`cellVdec.cpp:436-482`), la ou la ligne decrit `VDEC_ERROR_ARG` et
> `attr[0]=0`. Il reste **trois** ouverts : 3.1 (cxml), 9.1 (commandes MFC/SPU),
> 10.4 (cellFont/cellFontFT/cell_FreeType2).
> Source : `git log --oneline d0d73f71 d59122e4`, `runtime/src/hle/cellVdec.cpp`.

Rôle : vérificateur. Document seulement — aucun code modifié, aucun build, aucun jeu lancé.
Arbre : `/root/Dev/ps3/moteur/ps3base2/.agents/worktrees/hle-conformite`.

**HEAD vérifié : `d4a62e5d` (2026-12-11 19:42:49), arbre propre** (trois logs non suivis :
`bgdl_test.log`, `rsx2_test.mirror.log`, `unresolved_import.log`).

Deux précautions de lecture, parce qu'elles changent ce que « code actuel » veut dire :

- La fiche `correspondance-finale.md` est datée de `2c8f23ce`. Au début de cette
  vérification, HEAD était `b3b93408` ; il a avancé **pendant** la lecture, et le commit
  `10.6` (`d4a62e5d`) est arrivé à 19:42:49. Tout ce qui suit est lu à `d4a62e5d`.
- Pendant la lecture, l'arbre a brièvement été en merge non résolu (`UU
  runtime/src/spu/thread.cpp`) ; le merge est passé (`822fa89a`) et l'arbre est propre.
  Les fichiers cités ci-dessous ont été relus après, à HEAD.
- `refs/` est un lien mort dans cet environnement (`/root/Dev/ps3base/refs` est vide).
  Je n'ai donc **pas** pu rouvrir les sources RPCS3 : les affirmations « ce que fait la
  console » sont celles des commits et des citations déjà présentes dans le code, pas
  une re-dérivation.

---

## 1. Ce qui a atterri depuis la fiche (18 commits non-merge, `2c8f23ce..HEAD`)

| commit | sujet | lignes de la table |
| --- | --- | --- |
| `d4a62e5d` | import non résolu → `CELL_ENOSYS` nommé, plus `0x8001003F` | **10.6** |
| `b3b93408` | codes d'erreur : 8 constantes fausses, vérificateur réparé | aucune (voir §5) |
| `cd6f81b4` | carte : « un refus nommé est une réponse », 0 import absent | **6.4, 6.5, 6.6** (preuve) |
| `26c2926e` | RSX : méthode inconnue plus lâchée en silence | **8.5** |
| `d3802eb1` | cellSaveData : overlay, hddFreeSizeKB, délais | **1.6, 1.8, 1.9, 1.10** |
| `ebf1870c` | cellSysutil : file bornée, arrêt avec le processus | **3.5** |
| `d6756a55` | cellVideoOutGetDeviceInfo : 4 valeurs inversées | **8.2, 7.1** |
| `deb43d5d` | sys_fs : utime, chmod, fsync, block_size | aucune (voir §5) |
| `d9325c24` | cellOskDialog : PARAM avant BUSY, deux codes | **10.3** |
| `2a3b3dd2` | sceNp : les trois derniers imports | aucune (10.5 déjà conforme) |
| `7ac8ad1b` | cellGame : BootCheck écrit CellGameContentSize | aucune (voir §5) |
| `7992edc0` | `_sys_process_get_paramsfo` sur le SFO patché | aucune |
| 6 commits de docs | GTA in-game, R&C 2, spurs-rc2 | aucune |

---

## 2. Les cinq ouverts

| # | classe | écart en une ligne | fichier | pourquoi encore ouvert | coût |
| --- | --- | --- | --- | --- | --- |
| **3.1** | bloquant probable | toute la bibliothèque **cxml** (31 symboles C++) est absente ; un titre qui lit son XML au boot continue sur des valeurs par défaut | `runtime/src/hle/support.cpp:49` (seule mention ; aucun handler, aucun parseur) | le lot n'a jamais été ouvert. Depuis `d4a62e5d` l'import rend `CELL_ENOSYS` **nommé**, donc la panne est lisible — mais la fonction n'existe pas. 0/4 titres ; RDR en fait 230 appels (fiche) | **lot** : 31–35 symboles + un parseur XML borné écrivant dans le tampon de `cxmlutil::FixedMemory`. Seul bloquant restant, hors parc |
| **9.1** | douteux | variantes « S », `SDCRS/SDCRF` et WRCH canal 9 (`MFC_WrMSSyncReq`) sont **avalés** au lieu de lever, là où RPCS3 lève (`throw_exception("Unknown command")`) et arrête le thread | `runtime/src/spu/thread.cpp:1933` (commande inconnue : log + `break`), `:853-857` (canaux 9/69/70/71 : `return` muet), `:654`/`:859` (canal inconnu : log + `return`) | la levée n'a pas été portée ; le log existe, l'arrêt non. Aucun des 4 titres n'est identifié comme empruntant ces chemins (ligne « sans objet » côté jeu) | **petit** : ~20 lignes + 3 cas de test (commande inconnue, canal 9, canal 23) |
| **10.1** | cosmétique | `libsmvd2.sprx` est **forcé en HLE** alors qu'aucun handler n'existe pour ses exports ; le firmware qui décode n'est jamais chargé | `runtime/src/hle/cellVdec.cpp:547` (`g_smvd2_override`) | l'override est toujours là. Depuis `d4a62e5d` l'import rend `CELL_ENOSYS` nommé au lieu de `0x8001003F` : ce n'est plus un faux succès, mais le décodeur reste absent | **1 ligne** : retirer l'override (le PRX firmware repasse en LLE), ou 21 refus nommés. 0/4 |
| **10.2** | douteux | `cellVdec` ne connaît que MPEG-2 ; AVC est **déclaré** (`CODEC_AVC`) et refusé en `VDEC_ERROR_ARG`, et `QueryAttr` écrit `attr[0]=0` **avant** d'échouer | `runtime/src/hle/cellVdec.cpp:431` (`codec_ok`), `:437` (`write32(attr, 0)`), `:33` (`CODEC_AVC`) | le refus nommé par codec n'a pas été écrit ; le vrai décodeur AVC/MPEG-4 est un lot séparé. 0/4 | **court** pour le refus nommé (`CELL_ENOSYS` par codec, sans écrire `attr`) ; **lot** pour AVC réel |
| **10.4** | douteux | `cellFont` / `cellFontFT` / `cell_FreeType2` absents (85 + 43 + 155 fonctions) ; le texte hors GCM n'existe pas | aucun fichier (`runtime/src/hle/cellFont*.cpp` n'existe pas) ; recensé `docs/conformite/00-inventaire.md:84-85` | le lift n'a pas été fait, et c'est **conditionnel** : aucun des 4 titres ne l'importe ; l'import rend `CELL_ENOSYS` nommé | **lift** `libfont`/`libfontFT`/`libfreetype`. À ne pas faire tant qu'aucun titre n'importe |

Les cinq sont hors du parc des quatre titres : **aucun n'est un bloquant d'un des
quatre**. 3.1 l'est pour RDR, qui n'est pas dans le dossier de conformité.

---

## 3. Les treize lignes qui ont changé de verdict (OUVERT → fermé)

| # | écart | nouveau verdict | commit de fermeture | preuve |
| --- | --- | --- | --- | --- |
| 1.6 | overlay : setter sans mémoire, getter absent | corrigé | `d3802eb1` | `savedata::overlay_enabled()`, setter stocke, getter relit ; `tests/savedata_sd4.cpp` (37 CHECK) |
| 1.8 | NOSPACE/SIZEOVER/NOTSUPPORTED jamais rendus | **clos par décision** | `d3802eb1` | commentaire `savedata_hle.h:44-50` : la référence ne les rend sur aucun chemin ; **aucun code ajouté** (voir réserve §4) |
| 1.9 | `hddFreeSizeKB` faux de 256 Kio | corrigé | `d3802eb1` | `HDD_FREE_SIZE_KB = 40*1024*1024 - 256`, utilisé par `StatGet` **et** `DoneGet` (`fill_stat` écrivait 40 GiB) ; `savedata_sd4` |
| 1.10 | délais 200/630 ms absents | corrigé | `d3802eb1` | `STAT_DELAY_US 200'000`, `STAT_DELAY_NEW_US 80'000`, `SAVE_DELAY_BASE_US 630'000` (+550 modifié, 50/fichier, 280/sécurisé), bornes mesurées depuis l'appel ; `savedata_sd4` |
| 3.5 | file de callbacks non bornée, dispatchers absents | corrigé | `ebf1870c` | `SYSUTIL_QUEUE_MAX = 64`, post refusé/compté quand pleine, `sysutil_stop()` ; `tests/syscb.cpp` (30 CHECK, appelle vraiment `cellSysutilCheckCallback`) |
| 6.4 | `cellHttp` : 123 squelettes `CELL_OK` | **LLE prouvé** | `cd6f81b4` (preuve) + lifts des ports (hors dépôt, 19:10–19:19) | `libhttp` 181 exports + `cellHttpUtil` 20 ; 2/6/20 NID importés couverts (rc2/ssx/lego) ; carte : `cellHttpInit → LLE` chez les trois |
| 6.5 | `cellSsl` : 85/99 `UNIMPLEMENTED` | **LLE prouvé** | idem | `libssl` 114 exports, 3/3 NID importés couverts ; carte : `cellSslInit → LLE` |
| 6.6 | `EscapeUri` n'échappe rien | **LLE prouvé** | idem | `cellHttpUtilParseUri` 1/1 (lego) servi par `libhttp` ; carte : `LLE` |
| 7.1 | `cellPad` : `len`, repos, en-tête | corrigé (déviation `len=0` figée) | `d6756a55` | `data_len(port_setting)` (8/20/24), repos Y = **399** (`cellPad.cpp:237`), `len` figé par test (8/20/24, `NO_DEVICE` laisse `len` intact) ; `tests/pad_handlers.cpp` (64 CHECK) |
| 8.2 | `GetDeviceInfo` : valeurs non prouvées | corrigé | `d6756a55` | `state=1`, `scanMode=1`, aspects 2/1/1, `refreshRates=0x0005` ; test champ par champ des 0x1C8 + non-écriture au-delà ; `tests/sysutil_handlers.cpp` (158 CHECK) |
| 8.5 | NV4097 : méthode hors table ignorée | corrigé | `26c2926e` | table générée des méthodes connues, méthode inconnue comptée + loggée (`note_unknown_method`), drop du paquet en opt-in ; `tests/rsx_method_audit.cpp` (51 CHECK) |
| 10.3 | `Msg`/`OskDialog` : mauvais code BUSY | corrigé | `d9325c24` | `CELL_SYSUTIL_ERROR_BUSY = 0x8002b105`, PARAM validé **avant** BUSY, `0x8002b502` banni ; `tests/osk2_handlers.cpp` (56 CHECK) |
| 10.6 | PRX/LLE : `0x8001003F` au lieu de `CELL_ENOSYS` | corrigé | `d4a62e5d` | `hle::unresolved_import()` : `CELL_ENOSYS` signé dans r3, une ligne par slot avec ordinal, compteur + synthèse à la sortie ; `tests/unresolved_import.cpp` (24 checks annoncés) |

Aucun autre commit de la plage ne ferme une ligne : `2a3b3dd2`, `7992edc0`, `7ac8ad1b`
et les six commits de docs ne touchent que des points hors table (§5).

---

## 4. Fermetures avec réserve (à écrire noir sur blanc dans la doc)

Ces lignes sont fermées, mais pas « comme neuves ». La réserve est dans le code ; elle
doit être dans la fiche, sinon le prochain lecteur rouvrira la ligne.

- **1.8** — fermée par **décision**, pas par code. Rien ne rend NOSPACE/SIZEOVER/
  NOTSUPPORTED, ici ni chez la référence (`savedata_hle.h:44-50`). Mais le commentaire
  s'appelle encore « *a named open gap* » : le mot `open` doit disparaître, sinon le
  compte des ouverts reste ambigu.
- **1.10** — les valeurs viennent de la référence (mesure Jak II citée), pas d'un run sur
  cette machine ; le test fige les budgets et l'arithmétique, pas une durée observée.
  La borne 200 ms est **réservée à Auto** (`if (op.is_auto)`, comme sa citation
  `:1687-1690`) ; la borne 630 ms s'applique à toute sauvegarde. La ligne 1.10 de
  `01-ecarts.md` dit « Auto/LIST » : à préciser.
- **6.4** — la ligne est fermée (les squelettes HLE ne sont plus atteints), mais
  `cellHttpInit` n'est pas fonctionnel pour autant : `sys_net_bnet_*` (700–716) sont à
  `0` dans `runtime/src/lv2/syscall_table.h:377-393`, donc une transaction réseau
  obtiendra `ENOSYS` au niveau syscall. C'est le milestone suivant, pas cette ligne.
- **7.1** — la déviation « `len` n'est jamais 0 » est **assumée et figée** par un test
  (`data_len(0) != PAD_LEN_NO_CHANGE`), pas corrigée : sans cache d'état, un pad neutre
  rapporterait « rien » à chaque frame. La ligne doit dire « figée », pas « corrigée ».
- **8.5** — l'équivalent de `recover_fifo()` (jeter le reste du paquet) est **opt-in**
  (`PS3BASE_RSX_UNKNOWN=drop`), pas le défaut : il change ce qui atteint le fichier de
  registres et aucun run de jeu ne l'a mesuré. Fermé pour « plus silencieux », ouvert
  pour « récupération par défaut ».
- **8.2** — sRGB (primaires réelles) et gamma 2200 sont une **déviation assumée** face
  aux `0xFFFF`/gamma 100 de la référence, épinglée par le test.

---

## 5. Corrections qui n'ont aucune ligne dans la table

Quatre commits de contenu de cette plage n'ont aucune ligne dans la table (le précédent
du dépôt était `6a031dcc`, `cellGameGetSizeKB`). Ils ne changent pas le compte des 62,
mais ils doivent apparaître dans `00-inventaire.md` ou `01-ecarts.md` §0, sinon ils sont
invisibles pour la prochaine passe :

| commit | module | ce qui était faux | preuve |
| --- | --- | --- | --- |
| `deb43d5d` | `sys_fs` | `utime` (précision/échec), `chmod` (refusait un mode que la console ignore), `fsync` (retour), `block_size` (valeur) | `tests/fs4_handlers.cpp` (399 lignes) |
| `b3b93408` | codes d'erreur | `CELL_ENOTDIR`, `ENOTEMPTY`, `EROFS`, `ENAMETOOLONG`, PRX `NOT_STARTED`/`ALREADY_STOPPED`, `ECHILD`→`ENOCHILD` ; et le vérificateur qui cherchait la référence dans un chemin inexistant et rendait toujours vert | `tests/error_codes.cpp`, 206 couples générés depuis les headers |
| `7ac8ad1b` | `cellGame` | `cellGameBootCheck` n'écrivait pas `CellGameContentSize` | A/B spurs-rc2 |
| `2a3b3dd2` | `sceNp` | les trois derniers imports du module | 10.5 était déjà « conforme » ; la ligne ne bouge pas |

---

## 6. Ce que la documentation doit corriger

1. **`docs/conformite/audit/correspondance-finale.md` (dans l'arbre) est périmé** : c'est
   la copie exacte de la fiche de `2c8f23ce`, elle annonce 18 ouverts. Il faut la
   remplacer par ce document, ou la marquer « superseded » — sinon la prochaine passe
   rouvrira 13 lignes fermées.
2. **`01-ecarts.md:166` (10.6)** est faux deux fois : « l'import pointe l'entrée 0 et
   rend `r3=0` » — il rend `CELL_ENOSYS` nommé, une fois par slot, avec un compteur. La
   ligne devrait passer en §0 comme correction, pas rester une description d'écart.
3. **`01-ecarts.md:46` (1.8)** garde « jamais renvoyés » comme un défaut ; le code dit
   maintenant que la référence ne les renvoie pas non plus. À requalifier en écart de
   référence.
4. **`01-ecarts.md:48` (1.10)** dit « 200 ms / 630 ms » sans distinguer Auto et LIST.
5. **`01-ecarts.md:76` (chiffres de cxml)** : 31 dans la fiche, 35 dans la
   correspondance. Trancher au moment d'écrire le lot, pas avant.
6. La fiche `correspondance-finale.md` classe 10.1 en cosmétique et 9.1 en douteux :
   c'est cohérent avec la table ; ne pas les remonter sans mesure.

---

## 7. Compte final

Sur les 62 lignes, **5 restent ouvertes** ; les 57 autres ont un verdict fermé (corrigé,
clos, refus nommé, LLE prouvé ou conforme).

| | corrigé | clos (décision/réf.) | refus nommé | LLE prouvé | conforme | OUVERT | total |
| --- | --- | --- | --- | --- | --- | --- | --- |
| **bloquant probable** | 8 | 0 | 3 | 2 | 1 | **1** | 15 |
| **douteux** | 12 | 1 | 8 | 4 | 12 | **3** | 40 |
| cosmétique | 2 | 0 | 1 | 1 | 1 | **1** | 6 |
| non tranchée (4.4) | 1 | 0 | 0 | 0 | 0 | 0 | 1 |
| **total** | **23** | **1** | **12** | **7** | **14** | **5** | **62** |

Réponse directe :

- **bloquants ouverts : 1** — 3.1 (cxml), et il est hors du parc des quatre titres.
- **douteux ouverts : 3** — 9.1 (SPU), 10.2 (cellVdec), 10.4 (cellFont).
- **cosmétique ouvert : 1** — 10.1 (`g_smvd2_override`).

Lesquels méritent un lot :

1. **3.1 — lot**, le seul. Rien de moins ne ferme 31 symboles + un parseur. À planifier
   si RDR entre dans le périmètre ; sinon il reste ouvert sans conséquence pour les 4.
2. **10.2 — petit lot** (refus nommé par codec, sans écrire `attr`, 1 constante + 1
   branche) ; le décodeur AVC réel est un lot séparé, à n'ouvrir que si un titre le
   demande.
3. **10.4 — lift conditionnel**, à ne pas lancer : 0/4 titres, et O4 suffit.
4. **10.1 — une ligne**, pas un lot ; à faire avec n'importe quel passage sur `cellVdec`.
5. **9.1 — petit**, pas un lot ; 3 cas de test, aucun titre du parc concerné.

Le reste des 18 ouverts de la fiche est soldé : 13 fermés (§3), dont **9 par un commit
de code**, **1 par décision** (1.8) et **3 par le lift** des ports (6.4, 6.5, 6.6). La
prévision de la fiche (« commencer par 10.6, qui rend tous les autres refus lisibles »)
s'est vérifiée : `d4a62e5d` a bien été le premier de la série, et les lignes laissées
ouvertes (3.1, 10.1, 10.2, 10.4) échouent maintenant en `CELL_ENOSYS` nommé au lieu d'un
code inventé.

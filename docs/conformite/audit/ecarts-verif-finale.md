# Vérification finale des écarts — HEAD `f3b909eb`

Rôle : vérificateur. Document seulement — aucun code modifié, aucun build, aucun jeu lancé.
Arbre : `/root/Dev/ps3/moteur/ps3base2/.agents/worktrees/hle-conformite`.
Point de départ : `docs/conformite/audit/ecarts-etat-final.md`.
Objet : vérifier chaque ligne marquée ouverte contre le code **actuel**, compter, chiffrer.

```
$ git log --oneline -1
f3b909eb audit: le blocage du lift des imports de donnee, chiffre
$ git log --format='%ad' --date=iso -1
2026-12-11 20:24:58 +0100
$ git status --short
?? bgdl_test.log
?? reasons_test.log
?? rsx2_test.mirror.log
?? unresolved_import.log
```

Arbre propre : seuls quatre logs de test non suivis, aucun fichier modifié.

---

## 0. Une correction de traçabilité avant de lire les verdicts

`ecarts-etat-final.md` a été écrit à `d4a62e5d` et sa note de tête parle de
`d59122e4` et `d0d73f71`. **Ces trois hashes ne sont pas dans l'histoire de HEAD** :

```
$ for c in d4a62e5d d0d73f71 d59122e4 b3b93408 d3802eb1 deb43d5d 2c8f23ce; do
    printf "%-10s " $c; git merge-base --is-ancestor $c HEAD && echo ancestor || echo NOT-ancestor; done
d4a62e5d   NOT-ancestor
d0d73f71   NOT-ancestor
d59122e4   NOT-ancestor
b3b93408   ancestor
d3802eb1   ancestor
deb43d5d   ancestor
2c8f23ce   ancestor
```

L'arbre a été rebasé entre l'écriture de la fiche et HEAD ; les trois commits
cités ont changé d'identité, les autres non. Correspondance, même titre, même
horodatage, mêmes diffs :

| cité dans la fiche | hash à HEAD | date | sujet |
| --- | --- | --- | --- |
| `d4a62e5d` (10.6) | `e43b6400` | 19:42:49 | import non résolu → `CELL_ENOSYS` nommé |
| `d0d73f71` (10.2) | `0908c791` | 20:01:50 | les huit codecs non implémentés refusent par leur nom |
| `d59122e4` (10.1) | `ce72260a` (+ `f80ab8a5` 19:46:50) | 20:11:46 | l'override `libsmvd2` est supprimé, pas neutralisé |

Conséquence pour le reste de ce document : les **verdicts** de la fiche tiennent,
mais ses **numéros de ligne** pour 9.1 sont ceux d'avant `dc9c7195` (19:53:38).
Ils sont corrigés ci-dessous.

Une seconde différence avec la fiche : elle notait que `refs/` était un lien mort
et qu'elle n'avait donc pas pu rouvrir RPCS3. Cette passe l'a rouvert par son
chemin absolu (`/root/Dev/ps3/refs/rpcs3/rpcs3/Emu/Cell/`), donc les
affirmations « ce que fait la console » citées plus bas ont été **re-dérivées**,
pas recopiées.

---

## 1. Les lignes ouvertes, une par une

La fiche (§2) en listait cinq ; sa note de tête en compte trois après les lots
10.1/10.2. Vérification à HEAD : **trois**, et ils sont bien ceux qu'elle nomme.

### 3.1 — cxml — **OUVERT** (bloquant probable)

Le code à HEAD :

```
$ grep -rn "cxml" runtime/src/hle/support.cpp
49: * cxml::Document, sysutil_cxmlutil::FixedMemory, cellSysutilPacketBegin/End --
$ ls runtime/src/hle/ | grep -i -E "cxml|xml"
(rien)
$ grep -n "cxml" runtime/src/hle_unresolved.cpp
128:    {"cxml", "cxml is C++ in cellSysutil; no header in refs, names and sizes unverifiable"},
```

C'est exactement ce que la fiche décrit : une seule mention en commentaire, aucun
handler, aucun parseur, et depuis `e43b6400` un refus **nommé** (`CELL_ENOSYS`,
une ligne par slot) au lieu de `0x8001003F` ou d'un faux `CELL_OK`. L'écart
fonctionnel est intact : la fonction n'existe pas.

Coût réel, mesuré dans `audit/hors-perimetre.md` : ce n'est pas « 31 handlers ».
Les 31 symboles de `cellSysutil.cpp:1026-1206` sont chez RPCS3
`UNIMPLEMENTED_FUNC` + `CELL_OK` (31/31), les 4 Packet des `todo()`, il n'existe
**aucun en-tête** `cxml` dans les 28 refs, et l'objet manipulé est un conteneur
binaire à en-tête (`SetHeaderMagic`, `RegisterFile`, arène `FixedMemory`), pas du
texte XML. Le seul contrat complet est `fw/4.91/libsysutil.prx` (35/35 exports),
dont le lift est classé risque maximal (225 exports, 53 handlers `cellSysutil`
morts d'un coup). Donc : **un lot neuf, ou un lift de moteur — pas une ligne**.
0 import sur les quatre jeux (242/336/281/116 imports testés par NID et par nom).

### 9.1 — commandes MFC et canaux SPU — **OUVERT, mais réduit** (douteux)

C'est ici que la fiche est la plus périmée, et il faut être précis sur ce qui
reste. `dc9c7195` (19:53:38, antérieur aux commits qu'elle cite) a fait passer
les refus de « silence » à « état observable » :

```
$ grep -n "CHANNEL_FAULT_WRCH_MSSYNC\|CHANNEL_FAULT_MFC_UNKNOWN\|CHANNEL_FAULT_WRCH_UNKNOWN" runtime/src/spu/thread.cpp
339:  case 9:  note_channel_fault(CHANNEL_FAULT_RCHCNT_UNKNOWN, ...)   (RCHCNT)
723:  case 9:  note_channel_fault(CHANNEL_FAULT_WRCH_MSSYNC, ...)      (WRCH 9, chemin rapide)
897:  case 9:  note_channel_fault(CHANNEL_FAULT_WRCH_MSSYNC, ...)      (WRCH 9, chemin verrouillé)
910:  default: note_channel_fault(CHANNEL_FAULT_WRCH_UNKNOWN, ...)     (canal inconnu)
2024: default: note_channel_fault(CHANNEL_FAULT_MFC_UNKNOWN, 21, cmd, ...)  (MFC inconnue)
```

Trois corrections à la ligne de la fiche :

1. **Les canaux 69/70/71 ne sont pas un écart.** La fiche les cite comme
   « return muet ». Chez RPCS3 (`SPUThread.cpp:6622-6624`) ils retournent `true`
   sans toucher d'état ; le `return` muet est la bonne réponse. Le code le dit
   maintenant en commentaire (`thread.cpp:903-907`). Seuls le canal 9 et le canal
   inconnu sont des deltas.
2. **`SDCRS`/`SDCRF` sont couverts par le même `default`.** Ce sont `0x8D`/`0x8F`
   (`/root/Dev/ps3/refs/rpcs3/rpcs3/Emu/Cell/MFC.h:34-35` — `refs/` est un lien
   mort dans ce worktree, la référence a été lue par son chemin absolu), sans
   `case` dans `process_mfc_cmd` → `throw_exception` à `:5135` ; à HEAD ils
   tombent dans `CHANNEL_FAULT_MFC_UNKNOWN` (comptés + loggés). Les variantes
   `0x44/0x45/0x46` sont, elles, traitées en DMA de liste (`thread.cpp:1848`),
   pas avalées.
3. **Ce qui reste ouvert est le comportement par défaut.** La fiche dit « le log
   existe, l'arrêt non » — c'est toujours vrai, et c'est délibéré :

```
runtime/src/spu/thread.cpp:1509  static const bool g_strict_channels =
                                     std::getenv("PS3BASE_SPU_STRICT_CHANNELS") != nullptr;
runtime/src/spu/thread.cpp:1520  if (g_strict_channels && channel_fault_fatal(kind)) { ... halt(pc, value); }
runtime/include/spu/channel_state.h  channel_fault_fatal : tous sauf RCHCNT
```

Par défaut : compter + logger + continuer. Sous `PS3BASE_SPU_STRICT_CHANNELS=1` :
arrêt du thread, comme le `throw` de RPCS3. Les tests `tests/spu91_test.cpp`
(66 appels `check`, 75 checks au relevé de `scan/spu91-rapport.md` ;
`CMakeLists.txt:1245-1248`) épinglent les cinq motifs fatals et l'exclusion de
RCHCNT — mais **pas** que le défaut soit fatal, qui ne l'est pas.

Donc l'écart restant n'est plus « avalé » : il est « observable mais non fatal
par défaut ». Le fermer est un **choix d'une ligne** (rendre le strict par
défaut) + une mesure sur les quatre titres ; le mécanisme, les compteurs et les
tests existent déjà. Aucune preuve qu'un des quatre titres emprunte ces chemins
(« sans objet » côté jeu, §2 de la fiche).

### 10.4 — `cellFont` / `cellFontFT` / `cell_FreeType2` — **OUVERT** (douteux)

```
$ ls runtime/src/hle/ | grep -i -E "font|freetype"
(rien)
$ grep -rn "cellFont" runtime/src/ | wc -l
0
```

Aucun handler, aucun fichier. L'import rend `CELL_ENOSYS` nommé (donc O4 suffit
pour ne pas mentir), mais les 283 fonctions n'existent pas. 0 import sur les
quatre jeux (`hors-perimetre.md` §3 : 0/85, 0/43, 0/155, par NID et par nom,
seconde source `console-map.json` d'accord). Coût : **lift conditionnel** — les
trois PRX sont déjà déchiffrés sur le disque (88/102/249 exports couvrant
85/43/155), il faut trois lignes dans `files.firmware`, `layout_for.py` +
`prx_relocate.py`, risque moyen, zéro handler à retirer.

**Note de lecture** : `00-inventaire.md:84-85` dit `cellFont | implemented | 85 |
69` — c'est le statut chez **RPCS3** (69 stubs), pas dans ce runtime. La colonne
prête à confusion et mérite un mot dans la doc.

---

## 2. Les deux lignes fermées depuis `d4a62e5d`

### 10.1 — `libsmvd2` forcé en HLE — **FERMÉ**

Fermé en deux temps : `f80ab8a5` (19:46:50) neutralise, `ce72260a` (20:11:46)
supprime. Preuve à HEAD :

```
$ grep -rn "ModuleOverride" runtime/src/hle/cellVdec.cpp
579: static ModuleOverride g_vdec_override("libvdec.sprx", hle_enabled);
598:  * before them. There is deliberately NO ModuleOverride object here ...
$ grep -n "smvd2" runtime/src/hle/*.cpp   → commentaires seulement
tests/vdec_codec.cpp:303-316  ovs.find("libsmvd2.sprx") == end &&
                              !hle::module_overridden("libsmvd2.sprx")
```

Le PRX repasse en LLE, comme RPCS3 (`g_prx_list` flag 0). Le test `8485b049`
épingle désormais son **absence** ; `f80ab8a5` avait déjà été complété par
`ce72260a` parce qu'un override à prédicat toujours faux était du code mort.
Coût résiduel : **zéro**.

### 10.2 — `cellVdec` : codecs non MPEG-2 — **FERMÉ**

Fermé par `0908c791` (20:01:50). Le contrat est extrait dans un en-tête, et la
décision est par codec :

```
runtime/include/runtime/vdec_codec.h:118-122
  query_verdict : type invalide → ArgZero ; MPEG2+level ok → Ok ; sinon → Refused
runtime/src/hle/cellVdec.cpp:443-465  (QueryAttr)
  Refused  → LOG_WARN nommé + ERR_NOSYS, écriture dans attr = AUCUNE
  ArgZero  → memSize = 0 puis VDEC_ERROR_ARG (ordre de la référence :1214-1217)
runtime/src/hle/cellVdec.cpp:466-482  (Open)
  Refused  → ERR_NOSYS, aucun handle écrit
```

Les huit types légaux non MPEG-2 (AVC, MPEG-4, VC-1, DivX, JVT, DivX 3.11, MVC,
MVC2) refusent par leur nom ; l'ancien `attr[0]=0` avant échec a disparu. Test
`tests/vdec_codec.cpp` (325 lignes) ; `00-inventaire` et la fiche étaient en
retard d'un commit. Coût résiduel : le vrai décodeur AVC reste un **lot séparé**,
à ouvrir si un titre le demande (0/4 aujourd'hui) — ce n'est plus la ligne 10.2.

---

## 3. Compte final

Les 62 lignes de `correspondance-finale.md` (15 bloquants probables, 40 douteux,
6 cosmétiques, 1 non tranchée) :

| classe | total | fermés | ouverts | restant ouvert |
| --- | ---: | ---: | ---: | --- |
| bloquant probable | 15 | 14 | **1** | 3.1 cxml |
| douteux | 40 | 38 | **2** | 9.1 commandes MFC/canaux SPU, 10.4 cellFont |
| cosmétique | 6 | 6 | **0** | — (10.1 fermé) |
| non tranchée (4.4) | 1 | 1 | 0 | — |
| **total** | **62** | **59** | **3** | |

Vérification des fermetures non listées en §2 par un point de code :

| ligne | preuve à HEAD |
| --- | --- |
| 1.6 | `savedata::overlay_enabled()` stocké/relu (`cellSaveData.cpp:1182-1194`) |
| 1.9 | `HDD_FREE_SIZE_KB = 40*1024*1024 - 256` (`savedata_hle.h:318`) |
| 1.10 | `STAT_DELAY_US 200'000`, `SAVE_DELAY_BASE_US 630'000`, garde `if (op.is_auto)` (`:524`) |
| 3.5 | `SYSUTIL_QUEUE_MAX`, post refusé à la borne, `sysutil_stop()` (`cellSysutil.cpp:54-99`) |
| 4.1 | aucun handler `cellFsStRead*`/`cellFsAio*` en HLE : `libfs` LLE |
| 6.4/6.5/6.6 | `libssl` 114, `libhttp` 181+20, `librtc` 40 exports (`audit/lle-apres-lifts.md`) |
| 7.1 | `sysio::PadState::data_len(...)` (`cellPad.cpp:357,366`), `PAD_LEN_NO_CHANGE` (`sysio_hle.h:290`) |
| 7.4 | `cellSpurs` HLE = code mort, `cellSpursJq` LLE 47/47 |
| 8.2 | `refresh_bits`, `scanMode`, aspects (`cellSysutil.cpp:812-905`) |
| 8.5 | `gpu::rsx::note_unknown_method` (`rsx_method.cpp:82`) |
| 10.3 | `ERR_BUSY = su::SYSUTIL_ERR_BUSY /* 0x8002b105 */` (`cellOskDialog.cpp:57`) |
| 10.6 | `hle::unresolved_import()` → `CELL_ENOSYS` nommé (`hle_unresolved.cpp`) |

Coût des trois ouverts :

1. **3.1 (cxml)** — **un lot**, pas une ligne : 35 points d'entrée, un conteneur
   binaire à en-tête, 0 référence et 0 en-tête, donc rien à transcrire sans
   deviner ; l'alternative est le lift `libsysutil` (225 exports, risque
   maximal). Hors parc : 0 import sur les quatre.
2. **9.1 (SPU)** — **un choix d'une ligne** : rendre `PS3BASE_SPU_STRICT_CHANNELS`
   le défaut, puis mesurer ; compteurs, journal et 75 checks déjà en place. Hors
   parc : aucun titre identifié sur ces chemins.
3. **10.4 (polices)** — **un lift conditionnel** : trois PRX déjà sur le disque,
   trois lignes `files.firmware`, risque moyen, 0 handler à retirer. Hors parc :
   0 import.

Réserves de la fiche §4 qui **tiennent encore** à HEAD, et qui doivent rester
écrites sinon la ligne se rouvre :

- **1.8** : le commentaire dit toujours « *Kept as a named open gap* »
  (`savedata_hle.h:44-50`). C'est le mot qui rend le compte ambigu, pas le code.
- **1.10** : la borne 200 ms est réservée à `is_auto` ; 630 ms pour toute
  sauvegarde. Les valeurs viennent de la référence, pas d'un run d'ici.
- **6.4** : `sys_net_bnet_*` sont à `0` dans `syscall_table.h:377-393` (seul
  `sysctl` est à 1) : une transaction réseau rendra `ENOSYS` au niveau syscall.
  Le lift ferme la ligne de conformité, pas la capacité réseau.
- **7.1** : `len` jamais 0 est une **déviation figée par test**, pas une
  correction.
- **8.2** : sRGB/primaires réelles et gamma 2200 sont assumés contre les
  `0xFFFF`/100 de la référence.
- **8.5** : le drop du paquet est **opt-in** (`PS3BASE_RSX_UNKNOWN=drop`).
- **9.1 (nouvelle)** : le défaut n'est pas fatal ; c'est le delta qui reste.
- **3.1** : la fiche dit 31 symboles, la correspondance 35 (31 + 4 Packet).
  Trancher à l'ouverture du lot, pas avant.

---

## 4. Phrase de rapport

« sur les 62 ecarts, 59 sont fermes, 3 restent, et les 3 sont hors du parc des quatre jeux / coutent un lot cxml sans reference (ou le lift de libsysutil), un choix d'une ligne sur les canaux SPU, et un lift conditionnel de trois PRX de police. »

---

Aucun fichier du dépôt n'a été modifié ; aucun test n'a été exécuté (rôle
documentaire). Les tests cités existent et sont enregistrés dans `CMakeLists.txt`
(`unresolved_import` :1230-1240, `spu91_test` :1241-1248, `vdec_codec` :1847-1859),
mais leur exécution n'est pas une preuve de cette passe.

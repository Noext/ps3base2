# Vérification indépendante de la carte — 0 écart non expliqué

Vérificateur final. Aucune fiche n'est prise pour preuve : tout ce qui suit est
relu dans la source (`runtime/src/hle`, `runtime/src/lv2`, tables générées) ou
recompté depuis les inventaires des quatre EBOOT. Les chiffres de la carte sont
comparés aux miens ligne par ligne, pas cités.

- Arbre : `/root/Dev/ps3/moteur/ps3base2/.agents/worktrees/hle-conformite`
- `HEAD` au moment de la mesure : `2bca3e0a` (11 commits au-dessus de
  `origin/unifie` = `ff316cf0`) ; `HEAD` a bougé à `17c42a33` pendant la
  vérification, et le seul fichier qui diffère est `tests/vdec_codec.cpp` :
  ni `runtime/src/hle`, ni `runtime/src/lv2`, ni `tools/conformite_map.py` ne
  changent. Les comptes ci-dessous valent donc pour `17c42a33` aussi.
- Table LLE mesurée : `ports/ps3-port-lego-avengers/lift/ppu/table.cpp`,
  md5 `a91063fc42ae2a35977c4f551cb4da55`, mtime 19:10:23. Un lift
  (`lift5 lego: 5 modules libsail`) tournait sous `/var/lock/ps3-machine.lock`
  pendant la passe ; il n'avait pas réécrit la table. Si elle change, relancer
  la commande du §1 puis le script du §4.
- Aucune mesure de performance n'est faite ici ; les comptes sont des analyses
  statiques, insensibles à la charge (loadavg 10 pendant la passe, pour mémoire).

## 0. Ce que j'ai régénéré, et comment j'ai isolé l'arbre

`conformite_map.py` écrit `docs/conformite/data/console-map.json` et
`docs/conformite/00-inventaire.md` **dans** `--tree`. Pour ne pas modifier le
worktree, j'ai monté une surcouche :

```
/tmp/opencode/verif-tree/runtime                      -> worktree/runtime
/tmp/opencode/verif-tree/docs/conformite/scan         -> worktree/docs/conformite/scan
/tmp/opencode/verif-tree/docs/conformite/data         (répertoire réel)
```

Le code lu est celui du worktree ; les sorties vont dans `/tmp`. `git status`
est resté identique avant et après (seuls les quatre journaux non suivis
préexistants apparaissent).

## 1. Régénération de la carte : 558 imports, 0 absent

Commande exacte, sortie brute :

```
python3 tools/conformite_map.py --tree /tmp/opencode/verif-tree \
  --lle-table /root/Dev/ps3/ports/ps3-port-lego-avengers/lift/ppu/table.cpp \
  --game rc2=/tmp/opencode/inv/rc2.json --game ssx=/tmp/opencode/inv/ssx.json \
  --game lego=/tmp/opencode/inv/lego.json --game gta=/tmp/opencode/inv/gta.json

modules 153 functions 3823 stubs 2046 ours_hle 561
real 1m25.086s
```

Compte des imports, recalculé depuis `console-map.json` (clé
`(module, nom|NID)`, variables exclues — il n'y en a aucune dans les quatre
inventaires) :

| jeu | lignes de fonctions | LLE | corps | refus |
|---|---:|---:|---:|---:|
| rc2 | 242 | 131 | 111 | 0 |
| ssx | 336 | 125 | 195 | 16 |
| lego | 281 | 173 | 108 | 0 |
| gta | 116 | 52 | 64 | 0 |
| **somme des lignes** | **975** | | | |
| **imports distincts** | **558** | **253** | **289** | **16** |

Contrôles de robustesse sur le 558 :

- 558 en `(module, NID)` **et** 558 en `(module, nom|NID)` : aucun nom porté par
  deux NID, aucun NID sous deux modules. Le dédoublonnage ne dépend pas de la
  clé choisie.
- Périmètre : fonctions seulement. Zéro import de variable dans les quatre
  JSON (rc2 21 modules / 242 f, ssx 25 / 336, lego 22 / 281, gta 12 / 116).
- quintessence : `absent = 0` au sens de la carte, c'est-à-dire ni export LLE,
  ni handler HLE, ni refus.

**Résultat : 558 imports distincts, 0 absent.** Conforme à la carte.

## 2. Refus nommés : 60 dans la source, 20 atteints par nos imports

### 2.1 Ce que la source contient

Cinq macros, dont le module est lu sur la ligne d'enregistrement (`hle::Reg`
ou le `HLE_FUNC` interne du `#define`), jamais sur le texte du log :

| macro | module enregistré | invocations | fichier |
|---|---|---:|---|
| `ADEC_REFUSAL` | `cellAdec` | 10 | cellAdec.cpp |
| `CELP_REFUSAL` | `cellCelpEnc` | 10 | cellCelpEnc.cpp |
| `FIBER_REFUSAL` | `cellFiber` | 19 | cellFiber.cpp |
| `PAMF_REFUSAL` | `cellPamf` | 7 | cellPamf.cpp |
| `COM2_REFUSAL` | `sceNpCommerce2` | 10 | sceNpCommerce2.cpp |
| **total** | | **56** | |

Plus quatre `HLE_FUNC` dont le corps rend `CELL_ENOSYS` **sans aucun chemin de
succès** (pas un `ret(ctx, 0)` ni `CELL_OK` dans le corps) :

| handler | fichier | corps |
|---|---|---|
| `cellGame::cellGameDeleteGameData` | cellGame.cpp | `LOG_WARN(... not implemented -> CELL_ENOSYS); ret(ctx, 0x80010003);` |
| `cellUsbd::cellUsbdSetThreadPriority2` | cellUsbd.cpp | valide, puis `LOG_WARN` + `USBD_ENOSYS` |
| `cellUsbd::cellUsbdRegisterExtraLdd` | cellUsbd.cpp | `LOG_WARN` + `USBD_ENOSYS` |
| `cellBGDLUtility::cellBGDLGetInfo2` | cellBGDL.cpp | `LOG_WARN` + `BGDL_ENOSYS` |

Soit **60 refus nommés** dans la source. Les `ENOSYS` conditionnels restent des
corps partiels et ne sont pas comptés ici : `cellMic::cellMicGetSignalState`
(a un chemin de succès), `cellVdec::QueryAttr/Open` (MPEG-2 passe, les autres
codecs refusent) — mais aucun des quatre jeux n'importe `libvdec`/`cellVdec`.

### 2.2 Confrontation à la carte

J'ai relancé `scan_ours_hle` du tool et comparé sa table à ma lecture
indépendante :

```
tool:        561 entrées = 56 refused + 505 implemented
indépendant: 560 entrées = 56 refused + 504 implemented
écart:       ('cellCelpEnc', 'export') — présent chez le tool, absent chez moi
désaccords d'état sur les 560 communes : 0
```

- **Les 56 refus de macro sont bien dans la carte à l'état `refused`** : 56/56,
  aucun désaccord. C'est la vérification demandée, et elle passe.
- Seuls **16** de ces 56 sont importés par nos titres (les 8 `cellAdec` + les 8
  `cellCelpEnc`, tous par ssx) ; ce sont les 16 lignes `refused` du tableau §1.
  Les 40 autres (cellFiber 19, cellPamf 7, sceNpCommerce2 10, plus
  `cellAdecOpenEx/OpenExt`, `cellCelpEncOpenEx/OpenExt`) n'apparaissent dans
  aucun artefact de la carte : `console-map.json` et `00-inventaire.md`
  n'énumèrent que les imports. Ce n'est pas une erreur de compte — c'est la
  portée de la carte — mais « chacun est dans la carte comme refused » n'est
  vrai que pour les 16 importés.
- **Défaut réel : les 4 refus en corps de `HLE_FUNC` sont dans la carte à
  l'état `implemented`.** Les quatre sont importés :
  `cellGameDeleteGameData` (lego), `cellUsbdSetThreadPriority2` (lego),
  `cellUsbdRegisterExtraLdd` (lego), `cellBGDLGetInfo2` (ssx). Ils sont donc
  comptés comme corps dans les 289, alors qu'ils ne peuvent pas réussir.

**Refus atteints par les quatre jeux : 16 (macros) + 4 (corps) = 20.**

## 3. Corps réels : 285 parmi les imports, 504 dans le runtime

### 3.1 Le registre

| | tool | lecture indépendante |
|---|---:|---:|
| `HLE_FUNC` réels | 504 | 504 |
| placeholders de macro comptés à tort | 1 (`cellCelpEnc::export`) | 0 |
| refus de macro | 56 | 56 |
| alias `hle::Reg` de np.cpp (`sys_net::socket`, `bind`, `setsockopt`, `socketclose`) | 0 | 4 |
| **entrées d'enregistrement** | **561** | **564** |

Deux erreurs de sens opposé, qui se compensent presque :

1. **Entrée fantôme.** `CELP_REFUSAL` contient littéralement
   `HLE_FUNC(cellCelpEnc, export)` ; `HLE_FUNC_RE` du tool l'attrape comme un
   handler nommé `export`, ce qui gonfle `ours_hle` de 1 (561 au lieu de 560).
   Sans effet sur les imports (aucun import ne s'appelle `export`).
2. **Quatre handlers manqués.** `np.cpp:80-83` enregistre `sys_net::socket`,
   `bind`, `setsockopt`, `socketclose` par `hle::Reg` sur des fonctions
   nommées : ni `HLE_FUNC_RE` ni `scan_refusals` ne les voient. Les quatre
   imports sont résolus `LLE` dans la carte, donc le verdict des lignes ne
   change pas, mais le registre en perd quatre.

### 3.2 Le détecteur de stub de notre HLE est inerte

`BodyIndex.body(name)` cherche `\bname\s*\(` ; or `HLE_FUNC(module, name)`
s'expanse en `hle_##module##_##name(...)` (runtime/include/runtime/hle.h:57-60).
Le motif ne peut donc **jamais** matcher un handler de notre arbre : le corps
rendu est `""` et l'état vaut `implemented` par construction. Preuve : la carte
ne produit **aucun** état `stub` chez nous (0 sur 561), alors que le vocabulaire
existe. Conséquence : « 289 corps » signifie « 289 enregistrements », pas
« 289 corps qui font quelque chose ».

Ce que cela masque, mesuré sur les imports uniquement : 12 handlers dont le
corps est un seul `ret(ctx, ...)`. Quatre délèguent à du code réel
(`cellSearchStart*`, `cellMsgDialogAbort`, `cellSaveDataAuto*`,
`sceNpDrmIsAvailable*`, `sys_lwmutex_*`). Huit rendent un succès constant :

| import | corps |
|---|---|
| `cellGcmSys::_cellGcmInitBody` | `ret(ctx, 0)` (commenté : « sans GPU, il suffit de rapporter le succès ») |
| `cellSpurs::cellSpursEventFlagDetachLv2EventQueue` | `return ret(ctx, CELL_OK_)` |
| `sys_net::sys_net_finalize_network` | `ret(ctx, 0)` |
| `sys_net::sys_net_initialize_network_ex` | `NET_ENTER` + `ret(ctx, 0)` |
| `cellSysutil::cellWebBrowserConfig2` | `LOG_INFO` + `ret(ctx, 0)` |
| `cellSysutil::cellWebBrowserConfigSetFunction2` | `LOG_INFO` + `ret(ctx, 0)` |
| `cellUsbd::cellUsbdScanStaticDescriptor` | `LOG_INFO` + `ret(ctx, 0)` |
| `sceNpCommerce2::sceNpCommerce2DestroyGetProductInfoListResult` | `COM2_LOG` + `ret(ctx, 0)` |

Ils restent des « corps » au sens de la question (ce ne sont pas des refus) et
la carte ne peut pas les distinguer ; `01-ecarts.md` ne les liste pas non plus.
Un contrôle futur devrait corriger `BodyIndex.body` (chercher
`hle_<module>_<name>(`), sans quoi la colonne `stub` de notre côté restera
toujours à zéro.

### 3.3 Compte

- Runtime : **504 corps** réels (`HLE_FUNC`), + 56 refus + 4 alias = 564
  enregistrements.
- Parmi les 558 imports : **289 étiquetés `implemented` par la carte, dont 4
  sont des refus** → **285 corps**, 20 refus, 253 LLE.

## 4. Aucun import sans réponse : vérifié sans la carte

J'ai reconstruit le registre depuis la source (504 `HLE_FUNC` + 56 refus +
4 alias), lu moi-même les exports des tables générées, et résolu chaque import
dans l'ordre de `ppu_runtime.cpp::resolve` : export de l'image chargée, puis
handler HLE, puis rien.

```
HLE registry: 560 entries = 504 bodies + 56 named refusals
unique imports across the four: 558
rc2   242 imports  {'LLE': 131, 'implemented': 111}  unresolved=0
ssx   336 imports  {'implemented': 195, 'LLE': 125, 'refused': 16}  unresolved=0
lego  281 imports  {'LLE': 173, 'implemented': 108}  unresolved=0
gta   116 imports  {'LLE': 52, 'implemented': 64}  unresolved=0
rows where map and independent resolution disagree: 0
```

Points de méthode :

- **Chaque titre est résolu contre sa propre table** quand elle existe
  (`ps3-port-rc2`, `ps3-port-ssx`, `ps3-port-lego-avengers`). rc2 et ssx ont des
  tables identiques (1205 exports) ; lego = rc2 + 137 exports de `cellSail`.
  gta n'a pas de `lift/ppu/table.cpp` sur cette machine : il est résolu contre
  la table lego, et ses seuls modules LLE (`cellGcmSys`, `cellSysmodule`,
  `sysPrxForUser`, `sys_fs`) sont dans son manifeste `images-grove.json`.
- **Chaque module LLE est adossé à une image déclarée** par le port du titre :
  `cellSpurs`/`cellSync` ← libsre, `cellGcmSys` ← libgcm_sys, `sysPrxForUser` ←
  liblv2, `sys_fs` ← libfs, `sys_net` ← libnet, `cellHttp`/`cellHttpUtil` ←
  libhttp, `cellSsl` ← libssl, `cellRtc` ← librtc, `cellSysmodule` ←
  libsysmodule, `cellSail` ← libsail (lego seulement, et lego est le seul à
  importer cellSail). Vérifié pour les quatre : aucun module LLE hors
  manifeste.
- `cellSail` n'est importé que par lego, dont le `port.json` liste bien
  libsail ; rc2/ssx ne le listent pas et ne l'importent pas. La table lego
  utilisée pour tous ne crée donc pas de faux LLE chez les autres.
- Aucun `ModuleOverride` actif sur ces douze modules : seuls `libfiber.sprx`
  (cellFiber.cpp:874) et `libvdec.sprx` (cellVdec.cpp:579) en ont un, et aucun
  des quatre jeux n'importe `cellFiber` ni `libvdec`/`cellVdec`.
- La seule hypothèse non statique est celle de la carte elle-même : l'image
  exportatrice doit être chargée au premier appel (`loader::image_loaded`,
  ppu_runtime.cpp:250). Le manifeste la déclare ; le run la charge. Ce n'est pas
  prouvé par un lancement ici — aucun jeu n'a été démarré, le lift tenait le
  verrou machine.

**La liste des imports sans aucune réponse est vide, pour les quatre titres et
par les deux chemins (carte et résolution indépendante).**

## 5. Contexte : les 62 écarts

Recompté dans `docs/conformite/01-ecarts.md` : 68 lignes de tableau, dont 6 dans
la section 0 (« corrections déjà posées ») → **62 écarts de comportement**,
classés 15 `bloquant probable`, 40 `douteux`, 6 `cosmétique`, plus une ligne de
correction d'affirmation en §4. Les deux hors périmètre annoncés sont bien la
ligne cxml (§3) et la ligne `cellFont` (§10), justifiées dans
`/tmp/opencode/fiches/hors-perimetre.md` (35 symboles cxml dont 31 nommés + 4
`cellSysutilPacket*`, 0 import sur les quatre jeux ; `cellFont`/`cellFontFT`/
`cell_FreeType2` = 3 modules, importés par aucun des quatre).

## 6. Tableau final

| | carte (regénérée) | vérification indépendante | verdict |
|---|---:|---:|---|
| imports distincts des 4 jeux | 558 | 558 | identique |
| imports servis par le LLE | 253 | 253 | identique, adossé aux manifestes |
| imports servis par un corps HLE | 289 | **285** | 4 refus comptés comme corps |
| imports à refus nommé | 16 | **20** | idem, 4 en corps de `HLE_FUNC` |
| imports sans aucune réponse | 0 | 0 | identique, 0 par titre |
| handlers HLE dans le runtime | 561 | **564** | +1 fantôme, −4 alias np.cpp |
| dont corps réels | 505 (annoncés) | **504** | détecteur de stub inerte |
| refus nommés dans la source | 56 vus par le tool | **60** | +4 en corps de `HLE_FUNC` |
| refus de macro à l'état `refused` | 56 | 56 | 56/56 |

**Sur 558 imports, 285 corps, 20 refus, 253 LLE, 0 sans réponse.**

Les écarts entre les deux colonnes sont tous expliqués et aucun ne change la
conclusion : la carte ne rate aucun import, mais elle surestime les corps de 4
(les refus en corps de `HLE_FUNC`) et son registre est faux de +1/−4 entrées ;
son détecteur de stub ne peut pas fonctionner tant que `BodyIndex.body` cherche
`name(` au lieu de `hle_<module>_<name>(`.

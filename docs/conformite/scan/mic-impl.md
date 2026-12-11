# `cellMic` — fiche d'implémentation des 9 imports de `ssx`

Rôle : lecteur (clean room). Aucun code recopié, aucun dépôt modifié, aucun build,
aucun lancement. Tout ce qui suit est **décrit** depuis la référence et cité par
ligne.

Sources lues (lecture seule) :

| source | ce qu'on y prend |
|---|---|
| `refs/rpcs3/rpcs3/Emu/Cell/Modules/cellMic.h:10-51` | les deux tables `CELL_MICIN_ERROR_*` |
| `refs/rpcs3/rpcs3/Emu/Cell/Modules/cellMic.h:53-141` | `CellMicSignalState`, `CellMicCommand`, `CellMicDeviceAttr`, `CellMicSignalAttr`, `CellMicSignalType`, `CellMicType`, constantes |
| `refs/rpcs3/rpcs3/Emu/Cell/Modules/cellMic.h:143-182` | les 4 structures `CellMic*` (formats, statut) |
| `refs/rpcs3/rpcs3/Emu/Cell/Modules/cellMic.h:185-421` | l'état interne (`microphone_device`, `mic_context`) |
| `refs/rpcs3/rpcs3/Emu/Cell/Modules/cellMic.cpp` | les 42 handlers, l'ordre des contrôles, les écritures |
| `refs/rpcs3/rpcs3/Emu/system_config.h:280-281` | le réglage `Microphone Type` / `Microphone Devices` et **ses valeurs par défaut** |
| `refs/rpcs3/rpcs3/Emu/system_config_types.h:180-188` | l'énumération `microphone_handler` |
| `refs/rpcs3/rpcs3/Emu/Cell/Modules/cellAvconfExt.cpp:515-542` | la 2ᵉ voie d'enregistrement d'un micro (`cellAudioInRegisterDevice`) — **non importée par `ssx`** |
| `.agents/worktrees/hle-conformite/docs/conformite/data/console-map.json` (`games.ssx.rows`) | les NID **du binaire du jeu**, pas une dérivation |
| `.agents/worktrees/hle-conformite/runtime/src/hle/` | l'état du port : **rien** |
| `.agents/worktrees/hle-conformite/runtime/src/hle/cellVoice.cpp`, `voice_hle.h` | le précédent maison dans notre arbre : même famille « périphérique absent » |
| `.agents/worktrees/hle-conformite/runtime/src/hle/common.h:14-17` | `a32` / `a64` / `s32` / `ret` |

---

## 0. État du port : zéro handler

```
$ rg -n "cellMic" runtime/src/hle/
(rien)
$ rg -ni "mic" runtime/src/hle/ runtime/src/
... uniquement "microseconds", "atomic", "dynamic" — aucune occurrence de cellMic
```

`docs/conformite/00-inventaire.md` le dit déjà : `cellMic | implemented | 42 fns |
22 stubs | 0/9 chez nous | 1 jeu | bloquant probable`.

Deux points à ne pas confondre :

- `runtime/src/hle/cellVoice.cpp` existe (13/17, RDR) mais c'est **`cellVoice`**,
  le service de voix sortante — module différent, NID différents, état différent.
  Il ne sert pas `cellMic` et ne doit pas être étendu pour le faire.
- `runtime/src/hle/cellAudio.cpp` gère la **sortie** audio uniquement ; `rg -n
  "AudioIn" runtime/src/` ne rend rien. Il n'existe aucune voie d'entrée audio
  dans le port, donc aucun dispositif ne peut être enregistré pour `cellMic`.

L'enregistrement des handlers est **par nom** (`runtime/include/runtime/hle.h:22-27`) :
un `HLE_FUNC(cellMic, cellMicInit)` suffit à rendre le nom résolvable, le NID
venant de la table d'imports du titre. Un refus nommé est donc visible tout de
suite dans le journal ; un `CELL_OK` fabriqué, non.

---

## 1. Les 9 imports de `ssx`

NID lus dans `console-map.json` (table d'imports du binaire), pas dérivés du nom :

| NID | nom | état RPCS3 (carte) | ligne RPCS3 | ce que `ssx` obtient sans micro |
|---|---|---|---|---|
| `8325E02D` | `cellMicInit` | implemented | `:842-855` | `CELL_OK` (0) |
| `C6328CAA` | `cellMicEnd` | partial | `:857-872` | `CELL_OK` |
| `DD1B59F0` | `cellMicOpen` | implemented | `:899-904` → `:876-897` | `0x8014010e` |
| `8D229F8E` | `cellMicClose` | implemented | `:937-955` | `0x8014010e` |
| `1B42101B` | `cellMicIsAttached` | partial | `:929-935` | **1** (constante) |
| `DD724314` | `cellMicStart` | implemented | `:986-990` → `:959-984` | `0x8014010e` |
| `07E1B12C` | `cellMicRead` | implemented | `:1376-1380` → `:1340-1368` | `0x8014010e` |
| `B30780EB` | `cellMicGetSignalState` | partial | `:1157-1206` | `0x8014010e` (pointeur non nul) |
| `323DEB41` | `cellMicSetSignalAttr` | **stub** au sens de la carte | `:1133-1155` | `0x8014010e` (pointeur non nul) |

Sur le label `stub` de `cellMicSetSignalAttr` : le corps de RPCS3 **fait** les
quatre contrôles puis rend `CELL_OK` avec un `// TODO` à la place de l'écriture
(`:1149-1154`). Ce n'est pas un `UNIMPLEMENTED_FUNC`. La carte classe par
présence de TODO, pas par présence de corps — se fier aux lignes, pas au label.

Les 33 autres fonctions du module (`OpenEx`, `OpenRaw`, `IsOpen`, `Stop`,
`GetDeviceAttr`, `SetDeviceAttr`, `GetSignalAttr`, `GetFormat*`, `ReadRaw`,
`ReadDsp`, `Reset`, `GetType`, `GetStatus`, `GetDeviceGUID`,
`GetDeviceIdentifier`, `SetNotifyEventQueue`, `SetNotifyEventQueue2`,
`RemoveNotifyEventQueue`, `StartEx`, `StopEx`, `SysShare*`, `Command`) ne sont
**pas** importées par `ssx`. Elles sont traitées plus bas parce que trois d'entre
elles sont le vrai corps des imports (`OpenEx`, `StartEx`, `cell_mic_read`) et
parce que le lot suivant d'un autre titre les prendra.

---

## 2. Sémantique commune : l'état et l'ordre canonique

Tout passe par un objet unique (`mic_context`, `cellMic.h:388-419`) protégé par
un `shared_mutex`, avec :

| champ | type | sens | défaut |
|---|---|---|---|
| `init` | `atomic<u8>` | `cellMicInit` a tourné | `0` |
| `event_queue_key` | `u64` | file d'évènements de notification | `0` |
| `event_queue_source` | `u64` | source des évènements | `0` |
| `mic_list[8]` | `array<microphone_device, 8>` | `CELL_MAX_MICS = 8` (`cellMic.h:126`) | 8 devices « nuls » |

Un `microphone_device` (`cellMic.h:274-386`) porte trois booléens d'état et rien
d'autre ne décide du comportement :

| champ | défaut | qui le met à vrai |
|---|---|---|
| `mic_registered` | `false` | `register_device` (config RPCS3 ou `cellAudioInRegisterDevice`) |
| `mic_opened` | `false` | `open_microphone` en fin de course (`:501`) |
| `mic_started` | `false` | `start_microphone` (`:549`) |

**`check_device(dev_num)` (`:254-262`) est le seul portier** : il rend
`dev_num < 8 && mic_registered`. Aucun handler ne teste `dev_num` contre autre
chose ; un `dev_num` négatif devient un `u32` énorme et rend `false`.

L'ordre canonique, presque partout le même, et c'est lui qui compte :

```
verrou → !init ? NOT_INIT → [pointeurs de sortie ?] → !check_device ? DEVICE_NOT_FOUND
       → état (already_open / not_open / not_started) → paramètres → travail
```

Deux exceptions à cet ordre, qui sont les pièges de §8 : `GetSignalState` et
`SetSignalAttr` testent le **pointeur avant** `init`, et `GetDeviceGUID` **écrit
avant** de tester `init`.

Tous les codes d'erreur et le relevé de ceux qui sont réellement rendus : §10.

Les attributs par défaut d'un device (`cellMic.h:328-333`) sont posés à la
construction, donc valables même pour un device nul : `gain=3`, `volume=145`,
`agc=0`, `chanvol={100,100}`, `led=0`, `dsptype=0`. C'est ce qui explique que
`GetDeviceAttr` puisse rendre `CELL_OK` sans qu'aucun micro existe (§4.3).

---

## 3. Un tableau par fonction importée

Convention des tableaux : les contrôles sont listés **dans l'ordre du code** ;
« écrit » = ce qui atterrit chez l'appelant ; « état » = ce qui change chez nous.

### 3.1 `cellMicInit` — NID `8325E02D`, `cellMic.cpp:842-855`

| # | contrôle | condition | retour |
|---|---|---|---|
| 1 | `mic_thr.init` déjà vrai | 2ᵉ `Init` sans `End` | `0x80140101` `ALREADY_INIT` |
| 2 | — | sinon | `CELL_OK` |

Signature : `error_code cellMicInit(void)` — aucun argument. Écrit : rien.
État : `init = 1`, puis `load_config_and_init()` (`:152-181`) qui **remet
`mic_list = {}`** (les 8 devices redeviennent nuls) et ré-enregistre depuis
`g_cfg.audio.microphone_devices`.

`load_config_and_init` avec la configuration **par défaut** de RPCS3
(`microphone_devices = "@@@@@@@@@@@@"`, `microphone_type = null`,
`system_config.h:280-281`) : la chaîne ne contient que des `@`, le découpage
sur `@@@` rend donc des morceaux **vides** mais une liste non vide ; on appelle
`register_device("")`, qui tombe dans
`case microphone_handler::null: break;` (`:227-229`) — **aucun device
n'est enregistré**. `init` vaut 1 et les 8 cases restent `mic_registered=false`.

### 3.2 `cellMicEnd` — NID `C6328CAA`, `cellMic.cpp:857-872`

| # | contrôle | condition | retour |
|---|---|---|---|
| 1 | `!init` | `End` sans `Init` | `0x80140103` `NOT_INIT` |
| 2 | — | sinon | `CELL_OK` |

Signature : `error_code cellMicEnd(void)`. Écrit : rien.
État : `init = 0`, `event_queue_key = 0`, `event_queue_source = 0`. **Rien
d'autre** : les devices ne sont pas fermés (le `close_microphone()` de nettoyage
n'est appelé qu'à l'arrêt du thread, `:138-142`), donc `mic_opened`/`mic_started`
survivent à `End`. Un `End` puis `Init` retrouve des devices ré-enregistrés mais
un état « ouvert » fantôme si le titre n'a pas fermé — d'où le `mic_list = {}`
de `Init` qui remet tout à zéro.

### 3.3 `cellMicOpen` — NID `DD1B59F0`, `cellMic.cpp:899-904` → `cellMicOpenEx:876-897`

`cellMicOpen(dev, rate)` n'a pas de corps propre : il appelle
`cellMicOpenEx(dev, rate, /*rawChannel*/ 1, rate, /*bufferSizeMS*/ 0x80,
CELLMIC_SIGTYPE_DSP)`. Il faut donc lire `OpenEx` :

| # | contrôle | condition | retour |
|---|---|---|---|
| 1 | `!init` | | `0x80140103` `NOT_INIT` |
| 2 | `!check_device(dev)` | slot vide / `dev` hors `[0,8)` | `0x8014010e` `DEVICE_NOT_FOUND` |
| 3 | `device.is_opened()` | déjà ouvert | `0x80140106` `ALREADY_OPEN` |
| 4 | ouverture réelle | ALSA refuse **tous** les taux | `0x80140110` `DEVICE_NOT_SUPPORT` |
| 5 | — | sinon | `CELL_OK` |

Signature : `error_code cellMicOpen(s32 dev_num, s32 sampleRate)` ; l'Ex prend
`(s32 dev_num, s32 rawSampleRate, s32 rawChannel, s32 DSPSampleRate, s32
bufferSizeMS, u8 signalType)`.

Écrit : rien chez l'appelant. État, dans `open_microphone` (`:319-506`) :
`signal_types = signalType` (donc **1 = DSP** pour `Open`), `dsp_samplingrate`,
`raw_samplingrate`, `num_channels = rawChannel` (**1**, pas 2, pour `Open`),
puis en cas de succès `mic_opened = true`, `sample_size = 2 * num_channels`.
Les buffers circulaires font `inbuf_size = 400000` octets et
`float_buf_size = inbuf_size * 4/2 = 800000` (`cellMic.h:380-381`).

Détail qui décide du taux rendu : la liste essayée est
`{raw_samplingrate, 48000, 32000, 24000, 16000, 12000, 8000}` (`:436`), et seuls
les six taux de queue sont acceptés — un taux demandé hors liste est **ignoré**
et remplacé par le premier taux de la liste qui ouvre, sans erreur. Le taux
réellement retenu est celui que `cellMicGetStatus`/`GetFormat` rendront ensuite.

### 3.4 `cellMicClose` — NID `8D229F8E`, `cellMic.cpp:937-955`

| # | contrôle | condition | retour |
|---|---|---|---|
| 1 | `!init` | | `0x80140103` `NOT_INIT` |
| 2 | `!check_device(dev)` | slot vide | `0x8014010e` `DEVICE_NOT_FOUND` |
| 3 | `!device.is_opened()` | ouvert jamais | `0x80140107` `NOT_OPEN` |
| 4 | — | sinon | `CELL_OK` |

Signature : `error_code cellMicClose(s32 dev_num)`. Écrit : rien.
État (`close_microphone:508-532`) : si `mic_started`, `stop_microphone()`
d'abord ; fermeture de chaque device ALSA ; buffers vidés ; `mic_opened = false`.
`mic_registered` reste **vrai** — donc `IsOpen` rend 0 mais `IsAttached` et
`Open` restent possibles sans ré-enregistrement.

### 3.5 `cellMicIsAttached` — NID `1B42101B`, `cellMic.cpp:929-935`

| # | contrôle | condition | retour |
|---|---|---|---|
| — | **aucun** | toujours | `1` |

Signature : `s32 cellMicIsAttached(s32 dev_num)`. Le corps est
`cellMic.trace(...)` puis `// TODO` puis `return 1;`. Il ne prend ni le verrou,
ni `init`, ni `dev_num` : `IsAttached(-7)`, `IsAttached(200)`,
`IsAttached` **avant `Init`** rendent tous 1. Écrit : rien. État : rien.

C'est le seul handler du module qui ne consulte aucun état, et c'est une
constante assumée comme fausse par son propre commentaire. Voir §7 et §8.1.

### 3.6 `cellMicStart` — NID `DD724314`, `cellMic.cpp:986-990` → `cellMicStartEx:959-984`

`cellMicStart(dev)` = `cellMicStartEx(dev, /*iflags*/ 0)` :

| # | contrôle | condition | retour |
|---|---|---|---|
| 0 | `iflags & 0xfffffffc` | seulement pour l'Ex | `0x80140104` `PARAM` |
| 1 | `!init` | | `0x80140103` `NOT_INIT` |
| 2 | `!check_device(dev)` | slot vide | `0x8014010e` `DEVICE_NOT_FOUND` |
| 3 | `!device.is_opened()` | pas ouvert | `0x80140107` `NOT_OPEN` |
| 4 | échec ALSA au démarrage | | `0x8014010f` `FATAL` |
| 5 | — | sinon | `CELL_OK` |

Note d'ordre : le contrôle de `iflags` est **avant** `init` (`:963-964`), donc
`StartEx(dev, 4)` avant `Init` rend `PARAM`, pas `NOT_INIT`. `cellMicStart`
passant 0, `ssx` ne peut pas le voir.

Signature : `error_code cellMicStart(s32 dev_num)`. Écrit : rien.
État : `mic_started = true` (`:549`). Un `Start` sur un device déjà démarré
**réussit** (aucun contrôle `is_started`), ce qui n'est pas le cas de `Stop`.

### 3.7 `cellMicRead` — NID `07E1B12C`, `cellMic.cpp:1376-1380` → `cell_mic_read:1340-1368`

`cellMicRead(dev, data, max_bytes)` = `cell_mic_read(dev, data, max_bytes,
CELLMIC_SIGTYPE_DSP)`.

| # | contrôle | condition | retour |
|---|---|---|---|
| 1 | `!init` | | `0x80140103` `NOT_INIT` |
| 2 | `!check_device(dev)` | slot vide | `0x8014010e` `DEVICE_NOT_FOUND` |
| 3 | `!is_opened() \|\| !(signal_types & type)` | pas ouvert, ou ouvert sans le type demandé | `0x80140107` `NOT_OPEN` |
| 4 | `!data` | pointeur nul | **`0`** (succès, 0 octet) |
| 5 | — | sinon | **nombre d'octets copiés** |

Signature : `error_code cellMicRead(s32 dev_num, vm::ptr<void> data, u32
max_bytes)` — **trois** arguments (les variantes `Raw`/`Aux`/`Dsp` prennent un
`s32 max_bytes`, même registre, même ABI).

Le retour n'est pas un code : `not_an_error(n)` (`:1363-1365`) place `n` dans le
même `r3`. Sur un device ouvert en DSP, `Read` rend le nombre d'octets float
big-endian effectivement extraits du buffer circulaire — 0 quand le buffer est
vide, jamais d'erreur. `r3` doit être **signé-étendu** sur 64 bits comme tout
retour `s32`/`error_code` du dispatcher.

Écrit : `max_bytes` octets au plus à `data`, en `be_f32` normalisés dans
`[-1,1]` (`:282-305`, conversion `s16 → f32` divisée par `32767`).
État : consommation du buffer `rbuf_dsp` (`m_tail`, `m_used`,
`cellMic.h:185-272`).

### 3.8 `cellMicGetSignalState` — NID `B30780EB`, `cellMic.cpp:1157-1206`

| # | contrôle | condition | retour |
|---|---|---|---|
| 1 | `!value` | pointeur nul | `0x80140104` `PARAM` (**avant** `init`) |
| 2 | `!init` | | `0x80140103` `NOT_INIT` |
| 3 | `!check_device(dev)` | slot vide | `0x8014010e` `DEVICE_NOT_FOUND` |
| 4 | `!is_opened()` | pas ouvert | `0x80140107` `NOT_OPEN` |
| 5 | `sig_state` hors table | | `0x80140104` `PARAM` |
| 6 | — | sinon | `CELL_OK` |

Signature : `error_code cellMicGetSignalState(s32 dev_num, CellMicSignalState
sig_state, vm::ptr<void> value)`.

Écrit, selon `sig_state` (`:1183-1202`), **toujours 4 octets** :

| `sig_state` | valeur | type écrit |
|---|---|---|
| `CELLMIC_SIGSTATE_LOCTALK` (0) | `9` | `be_u32` |
| `CELLMIC_SIGSTATE_FARTALK` (1) | `1` | `be_u32` |
| `CELLMIC_SIGSTATE_NSR` (3) | `0.0f` | `be_f32` |
| `CELLMIC_SIGSTATE_AGC` (4) | `1.0f` | `be_f32` |
| `CELLMIC_SIGSTATE_MICENG` (5) | énergie calculée, bornée `[40,90]` | `be_f32` |
| `CELLMIC_SIGSTATE_SPKENG` (6) | `10.0f` | `be_f32` |
| autre | — | `PARAM` |

Les valeurs 2 et 7..∞ ne sont pas définies : `2` tombe dans `default` et rend
`PARAM`. État : rien (sauf lecture du buffer pour `MICENG`,
`calculate_energy_level:604-624`).

### 3.9 `cellMicSetSignalAttr` — NID `323DEB41`, `cellMic.cpp:1133-1155`

| # | contrôle | condition | retour |
|---|---|---|---|
| 1 | `!value` | pointeur nul | `0x80140104` `PARAM` (**avant** `init`) |
| 2 | `!init` | | `0x80140103` `NOT_INIT` |
| 3 | `!check_device(dev)` | slot vide | `0x8014010e` `DEVICE_NOT_FOUND` |
| 4 | `!is_opened()` | pas ouvert | `0x80140107` `NOT_OPEN` |
| 5 | — | sinon | `CELL_OK` |

Signature : `error_code cellMicSetSignalAttr(s32 dev_num, CellMicSignalAttr
sig_attrib, vm::ptr<void> value)`.

Écrit : **rien**, ni chez l'appelant ni en interne — la valeur est lue par
personne, `sig_attrib` n'est même pas comparé aux constantes
`CELLMIC_SIGATTR_*`. Le corps est littéralement les quatre contrôles puis
`// TODO` puis `CELL_OK` (`:1149-1154`). `GetSignalAttr` est le miroir exact,
mêmes contrôles, même absence d'écriture.

Conséquence pour `ssx` : appeler `SetSignalAttr(0, X, &v)` avec un micro absent
rend `0x8014010e`, donc le titre ne peut pas régler un attribut de signal — mais
un port qui rendrait `CELL_OK` sans rien écrire ne lui mentirait pas sur grand
chose, l'écriture n'existant pas non plus chez RPCS3. La différence est
visible : un titre qui teste le retour prend deux chemins différents.

---

## 4. Les voisines non importées, pour le lot suivant

### 4.1 `cellMicStop` — `:992-1017`

| # | contrôle | condition | retour |
|---|---|---|---|
| 1 | `!init` | | `0x80140103` |
| 2 | `!check_device` | | `0x8014010e` |
| 3 | `!is_opened()` | | `0x80140107` |
| 4 | `!is_started()` | ouvert mais pas démarré | **`CELL_OK`** (pas `NOT_RUN`) |
| 5 | — | | `CELL_OK`, `mic_started = false` |

`CELL_MICIN_ERROR_NOT_RUN` (`0x80140108`) existe dans l'énumération et n'est
rendu par **aucun** handler. Idem `DEVICE` `PORT_FULL` `TRANS_EVENT` `OPEN`
`SHAREDMEMORY` `MUTEX`, et les 16 `DSP_*`.

### 4.2 `cellMicIsOpen` — `:913-927`

`s32` : `!init ? 0 : (!check_device ? 0 : is_opened())`. Aucune erreur, jamais.

### 4.3 `cellMicGetDeviceAttr` — `:1019-1065`

Ordre : `init` → `dev_num < 0 ? PARAM` → `check_device` → si `arg1` non nul,
`switch (deviceAttributes)`. C'est, avec `GetStatus`, **l'une des deux seules
fonctions du module** à contrôler explicitement le signe de `dev_num`, et elle
rend `PARAM` là où `check_device` aurait rendu `DEVICE_NOT_FOUND`.

Écritures (`arg1` non nul) :

| `deviceAttributes` | écrit | où |
|---|---|---|
| `CHANVOL` (301) | `*arg1` doit être `<= 2` et `arg2` non nul, sinon `PARAM` ; `*arg2` = moyenne des 2 canaux si `*arg1 == 0`, sinon `chanvol[*arg1 - 1]` | `s32` |
| `LED` (9) | `*arg1 = attr_led` (0) | `s32` |
| `GAIN` (10) | `*arg1 = attr_gain` (3) | `s32` |
| `VOLUME` (201) | `*arg1 = attr_volume` (145) | `s32` |
| `AGC` (202) | `*arg1 = attr_agc` (0) | `s32` |
| `DSPTYPE` (302) | `*arg1 = attr_dsptype` (0) | `s32` |
| autre | `PARAM` | — |

`arg1` nul : **aucun** contrôle d'attribut, retour `CELL_OK` sans rien écrire.
Donc `GetDeviceAttr(0, 9999, NULL, NULL)` rend `CELL_OK` — piège de validation.

### 4.4 `cellMicSetDeviceAttr` — `:1067-1107`

`init` → `check_device` → `switch`. Pas de contrôle `dev_num < 0`. Écrit dans
les mêmes champs internes ; `CHANVOL` avec `arg1 == 0` remplit les **deux**
canaux à `arg2`, `arg1 == 1|2` écrit un canal, `arg1 > 2` rend `PARAM`.

### 4.5 `cellMicGetFormatEx` / `GetFormat*` — `:1208-1261`

Ordre : `!format ? PARAM` → `init` → `check_device` → `!is_opened ? NOT_OPEN`.
Écrit les **5 champs** de `CellMicInputFormatI` (§5) :

| champ | valeur |
|---|---|
| `subframeSize` | `bit_resolution / 8` = **2** |
| `bitResolution` | `bit_resolution` = **16** |
| `sampleRate` | taux **raw** retenu à l'ouverture |
| `channelNum` | `num_channels` (1 pour `cellMicOpen`, `maxChannels` pour `OpenRaw`) |
| `dataType` | `1` (BE) sauf singstar → `0` |

`type` n'est **pas** lu : `GetFormat`, `GetFormatRaw`, `GetFormatAux`,
`GetFormatDsp` rendent tous le même contenu, celui du device. Une seule
structure écrite, quel que soit le format demandé.

### 4.6 `cellMicReset` — `:1396-1416`

`init` → `check_device` → `!is_opened ? NOT_OPEN` → `CELL_OK`, `// TODO` : ne
remet **rien** à zéro.

### 4.7 `cellMicGetType` — `:1454-1478`

`!ptr_type ? PARAM` → `init` → puis **pas** de `check_device` : si
`dev_num < 8`, `*ptr_type = device.get_mic_type()` ; sinon
`*ptr_type = CELLMIC_TYPE_UNDEF` (`-1`). `get_mic_type` (`cellMic.h:314-322`)
rend `EYETOY1`(1) / `EYETOY2`(2) pour ces deux types et **`USBAUDIO`(3) pour
tout le reste**, y compris un device nul. Donc un port qui copie RPCS3 rend
`3` = « USB audio » alors qu'aucun périphérique n'existe. Un `dev_num` négatif
satisfait aussi la condition `dev_num < 8` et `::at32` sort alors des bornes du
tableau : c'est un défaut de RPCS3, à ne pas reproduire (borner à
`0 <= dev_num < 8`). `ssx` n'importe pas cette fonction, mais c'est une
divergence console à garder en tête.

### 4.8 `cellMicGetStatus` — `:1480-1509`

`init` → `(dev_num < 0 || !status) ? PARAM` → puis **pas** de `check_device`,
et le bloc d'écriture est gardé par `dev_num < mic_list.size()` (= 8, toujours
vrai pour un `dev_num` valide). Donc `GetStatus(0, &st)` **sans aucun micro**
rend `CELL_OK` et remplit `CellMicStatus` avec les valeurs par défaut du device
nul : `raw_samprate = dsp_samprate = 48000`, `isStart = 0`, `isOpen = 0`,
`dsp_volume = 5`, `local_voice = 10`, `remote_voice = 0`,
`mic_energy = 60`, `spk_energy = 60`. `CellMicStatus` est écrite en entier
(36 octets, §5) : c'est la seule structure de sortie « riche » du module.

### 4.9 `cellMicGetDeviceGUID` / `GetDeviceIdentifier` — `:1418-1452`

`GUID` : `!ptr_guid ? PARAM` → `*ptr_guid = 0xffffffff` → `!init ? NOT_INIT`.
Il **écrit avant** de tester `init`, donc sur un appel avant `Init` l'appelant
reçoit `0xffffffff` **et** `0x80140103`. `Identifier` : écrit `0` si
`ptr_id` non nul, puis `init`, puis `CELL_OK` ; `dev_num` n'est jamais lu.

### 4.10 `cellMicSetNotifyEventQueue` / `…2` / `Remove` — `:1264-1338`

Voir §6. `0x8014010d` `EVENT_QUEUE` quand `lv2_event_queue::find(key)` échoue.

### 4.11 Les 9 refus nommés — `:1511-1564`

`StopEx`, `SysShareClose`, `SetMultiMicNotifyEventQueue`, `SysShareStop`,
`SysShareOpen`, `Command`, `SysShareStart`, `SysShareInit`, `SysShareEnd` :
`UNIMPLEMENTED_FUNC(cellMic)` puis **`return CELL_OK;`**. C'est exactement ce que
la règle du projet interdit : un `UNIMPLEMENTED_FUNC` suivi d'un succès. Si un
jour un titre les importe, ils doivent rendre un refus nommé, pas `CELL_OK`.
`cellMicStopEx` en plus journalise en `fatal`.

---

## 5. Structures : tailles, champs, offsets, preuve

**Preuve disponible : aucune.** `rg -n "CHECK_SIZE|static_assert"` sur
`cellMic.cpp` et `cellMic.h` ne rend qu'un `static_assert` sur
`float_buf_size % sizeof(f32)` (`:284`), sans rapport. Il n'y a **pas** de
`CHECK_SIZE_ALIGN` pour ces structures dans RPCS3 : les tailles ci-dessous sont
la **somme des champs** avec l'alignement naturel, et c'est tout ce qu'on a. Un
`static_assert` chez nous, contre la taille écrite, est la seule protection
possible — et il faut le mettre, cf. §8-2.

### 5.1 `CellMicInputFormatI` — `cellMic.h:143-150` — **8 octets**

| offset | champ | type | taille |
|---|---|---|---|
| 0 | `channelNum` | `u8` | 1 |
| 1 | `subframeSize` | `u8` | 1 |
| 2 | `bitResolution` | `u8` | 1 |
| 3 | `dataType` | `u8` | 1 |
| 4 | `sampleRate` | `be_u32` | 4 |

8 octets, alignement 4, pas de trou. C'est **la seule** des quatre structures
que des handlers écrivent en dehors de `CellMicStatus`.

### 5.2 `CellMicInputStream` — `cellMic.h:152-157` — **12 octets**

`uiBufferBottom` @0, `uiBufferSize` @4, `uiBuffer` @8 — trois `be_u32`.
**Aucun handler ne l'écrit** : elle n'existe que comme membre de la suivante.

### 5.3 `CellMicInputDefinition` — `cellMic.h:159-166` — **40 octets**

| offset | champ | type | taille |
|---|---|---|---|
| 0 | `uiDevId` | `be_u32` | 4 |
| 4 | `data` | `CellMicInputStream` | 12 |
| 16 | `aux_format` | `CellMicInputFormatI` | 8 |
| 24 | `raw_format` | `CellMicInputFormatI` | 8 |
| 32 | `sig_format` | `CellMicInputFormatI` | 8 |

40 octets, alignement 4. **Aucun handler ne l'écrit ni ne la lit** dans RPCS3 :
c'est le descripteur que le firmware passe à la couche DSP, absent de l'émulateur.

### 5.4 `CellMicStatus` — `cellMic.h:168-179` — **36 octets**

| offset | champ | type | valeur sans micro (RPCS3) |
|---|---|---|---|
| 0 | `raw_samprate` | `be_s32` | 48000 |
| 4 | `dsp_samprate` | `be_s32` | 48000 |
| 8 | `dsp_volume` | `be_s32` | 5 |
| 12 | `isStart` | `be_s32` | 0 |
| 16 | `isOpen` | `be_s32` | 0 |
| 20 | `local_voice` | `be_s32` | 10 |
| 24 | `remote_voice` | `be_s32` | 0 |
| 28 | `mic_energy` | `be_f32` | 60.0 |
| 32 | `spk_energy` | `be_f32` | 60.0 |

36 octets : 7 × 4 + 2 × 4, les `f32` n'ajoutent aucun trou puisque l'offset 28
est déjà aligné sur 4. **La question « 36 ou 40 » est le piège n°2** : une
transcription qui arrondit à 40 (ou qui ajoute un `padding` après `spk_energy`)
écrit 4 octets chez l'appelant au-delà de sa structure. C'est exactement la
forme du bug `CellVideoOutDeviceInfo` (0x3A0 au lieu de 0x1C8) décrit dans
`AGENTS.md`.

Point d'honnêteté : `CellMicInfo` et `CellMicInput` figurent dans la commande,
mais ces deux noms **n'existent nulle part dans cette arborescence** — ni dans
`cellMic.h/.cpp` de RPCS3, ni dans `ps3recomp`, ni ailleurs sous `refs/`
(`grep -rl "CellMicInfo|CellMicInputDefinition" refs/` ne rend que les deux
fichiers RPCS3). Il n'y a donc **rien à décrire** pour `CellMicInfo` : la seule structure
de statut qu'un handler remplit est `CellMicStatus`, et la seule structure de
format est `CellMicInputFormatI`. Inventer `CellMicInfo` serait la faute que
`AGENTS.md` interdit.

### 5.5 Ce qui n'est **pas** une structure : `CellMicDeviceAttr`

`CellMicDeviceAttr` est une **énumération de sélecteurs d'attribut**, pas un
type de données (`cellMic.h:86-94`) : `LED=9`, `GAIN=10`, `VOLUME=201`,
`AGC=202`, `CHANVOL=301`, `DSPTYPE=302`. La valeur est passée en argument
(`a1`), jamais pointée.

`refs/ps3recomp/libs/audio/cellMic.h:40-44` la déclare comme une **structure**
`{u32 sampleRate; u32 channels; u32 reserved[4];}` et fabrique en plus une table
de codes `CELL_MIC_ERROR_*` qui **contredit** la vraie (`0x80140101` y est
`NOT_INITIALIZED`, alors que c'est `ALREADY_INIT`). Ce header est une invention
d'un autre port : ne pas le lire comme une source. `ps3recomp` définit aussi
`cellMicRead(devNum, data, maxBytes, readBytes)` — **quatre** arguments et un
`readBytes` de sortie, alors que la vraie fonction en prend **trois** et rend le
compte dans `r3`. Deux pièges ABI dans un seul fichier de 74 lignes.

---

## 6. Évènements et callbacks

Il n'y a **aucun callback** dans `cellMic` : pas de `vm::ptr<func>` dans un
handler, pas de `call_guest`. Le seul canal est la file d'évènements lv2.

Évènements, avec leur code numérique = ordinal de `CellMicCommand`
(`cellMic.h:63-84`) :

| nom | `data1` (code) | `data2` | `data3` | émis quand | ligne |
|---|---|---|---|---|---|
| `CELLMIC_ATTACH` | 2 | `dev_num` | 0 | à l'enregistrement d'un device **si** une file est déjà posée | `:221` |
| `CELLMIC_DETACH` | 3 | `dev_num` | 0 | au désenregistrement (jamais pour `dev_num == 0`) | `:250` |
| `CELLMIC_DATA` | 5 | `dev_num` | 0 | à chaque pas de temps où le device a des octets en buffer | `:133` |

Le schéma d'envoi est `queue->send(source, code, dev_num, 0)`, donc côté
invité : `source` = `event_queue_source` (ou `0` pour
`SetNotifyEventQueue`), `data1` = code, `data2` = `dev_num`, `data3` = 0.

Cadence de `CELLMIC_DATA` : `TIMESTEP = 256 * 1e6 / 48000 = 5333 µs`
(`:95-96`), et l'envoi n'a lieu que si `mic_registered && mic_opened &&
mic_started && (rbuf_raw || rbuf_dsp a des données)` (`has_data:599-602`). Sans
micro : **aucun évènement, jamais**, et le thread se met en attente infinie
(`timeout = umax` quand aucun device n'est enregistré, `:109-113`).

Le thread s'appelle `Microphone Thread` (`cellMic.h:408`) et tourne dès le
premier accès à `mic_context` ; il n'est pas créé par `cellMicInit`.

Enregistrement de la file :

| fonction | `init` exigé | échec file absente | source utilisée | effet |
|---|---|---|---|---|
| `SetNotifyEventQueue(key)` `:1264-1291` | oui (`NOT_INIT`) | `0x8014010d` | **`0`** codé en dur | `event_queue_key = key`, puis un `ATTACH` par device déjà enregistré |
| `SetNotifyEventQueue2(key, source, flag)` `:1293-1321` | oui | `0x8014010d` | `source` fourni | `key` **et** `source`, puis un `ATTACH` par device |
| `RemoveNotifyEventQueue(key)` `:1323-1338` | oui | — | — | `key = 0`, `source = 0` ; `key` n'est pas comparé, n'importe quelle valeur efface |

`flag` (3ᵉ argument de la v2) n'est **jamais lu**.

`ssx` n'importe aucune des trois : le titre ne pose pas de file, donc même avec
un micro les évènements n'iraient nulle part. C'est cohérent avec l'absence de
`cellAudioInRegisterDevice` dans ses imports.

---

## 7. Ce qu'une console sans micro répond

À distinguer soigneusement de « ce que fait l'émulateur par défaut », parce que
ce sont deux choses différentes et que l'écart est mesurable.

### 7.1 Ce que RPCS3 fait avec sa configuration par défaut — **certain**

Réglages par défaut (`system_config.h:280-281`) : `Microphone Type = Null`,
`Microphone Devices = "@@@@@@@@@@@@"`. Avec `Type = Null`, `register_device`
tombe dans `case null: break;` (`:227-229`) : **les 8 slots restent
`mic_registered = false`**, et c'est vrai à chaque `Init` puisque
`load_config_and_init` remet `mic_list = {}` avant de ré-enregistrer.

Séquence `ssx`, dans l'ordre où le titre l'appelle :

| appel | retour | remarque |
|---|---|---|
| `cellMicInit()` | `0` | pas d'erreur : le gestionnaire est du logiciel |
| `cellMicEnd()` | `0` | |
| `cellMicIsAttached(0)` | **`1`** | constante, aucun état consulté |
| `cellMicOpen(0, 48000)` | `0x8014010e` | `DEVICE_NOT_FOUND`, slot vide |
| `cellMicStart(0)` | `0x8014010e` | |
| `cellMicRead(0, buf, n)` | `0x8014010e` | pas 0 : l'erreur, pas le compte |
| `cellMicGetSignalState(0, s, &v)` | `0x8014010e` | `v` **non écrit** |
| `cellMicSetSignalAttr(0, a, &v)` | `0x8014010e` | `v` **non lu** |
| `cellMicClose(0)` | `0x8014010e` | pas `NOT_OPEN` : le slot n'existe pas |
| `cellMicEnd()` | `0` | |

Deux variantes à ne pas confondre avec ce tableau :

- **`value == NULL`** sur `GetSignalState`/`SetSignalAttr` : le contrôle du
  pointeur passe **avant** `init`, donc on obtient `0x80140104` `PARAM` et non
  `0x8014010e`. `dev_num` n'est même pas regardé.
- **device enregistré mais ALSA refuse d'ouvrir** (par exemple
  `Microphone Type = Standard` avec un nom de périphérique vide, ce que la
  configuration par défaut donnerait si le type n'était pas `Null`) :
  `cellMicOpen` rend `0x80140110` `DEVICE_NOT_SUPPORT`, *pas*
  `DEVICE_NOT_FOUND`. `NOT_FOUND` = « pas de slot » ; `NOT_SUPPORT` = « slot
  mais matériel inutilisable ». Un port qui ne connaît que `NOT_FOUND` efface
  cette distinction.

### 7.2 Ce qu'une console sans micro répond — **ce qui est établi, et ce qui ne l'est pas**

Établi par la structure même de la bibliothèque :

- **`cellMicInit` rend `CELL_OK`.** Le gestionnaire, la mémoire partagée et les
  8 slots sont du logiciel ; ils existent sans matériel. Une erreur à `Init`
  signifierait « la bibliothèque n'a pas pu s'initialiser », pas « pas de
  micro ». RPCS3 et le stub de `ps3recomp` (`cellMic.c`, `cellMicInit`) sont d'accord.
- **Un slot vide n'est pas un slot à moitié rempli.** `dev_num` identifie un
  périphérique *enregistré* ; sans périphérique, aucun numéro n'est valide, et
  c'est précisément ce que `CELL_MICIN_ERROR_DEVICE_NOT_FOUND` existe pour
  dire. `Open`, `Close`, `Start`, `Stop`, `Read`, `Get/SetDeviceAttr`,
  `GetSignalState`, `GetSignalAttr`, `GetFormat*`, `Reset` rendent donc
  `0x8014010e` — c'est aussi ce que rend RPCS3, et c'est la seule réponse
  cohérente avec l'énumération.
- **`cellMicEnd` rend `CELL_OK`** après un `Init` réussi, sans périphérique.

Non établi dans cette arborescence, donc **à mesurer ou à traiter comme une
divergence connue** :

- **`cellMicIsAttached`.** Une console ne peut pas répondre « attaché » pour un
  slot vide : la fonction existe pour que le titre sache s'il doit ouvrir.
  RPCS3 rend `1` en dur avec un `// TODO` (`:934`) — c'est-à-dire que RPCS3
  **sait** qu'il ne modélise pas la réponse. Copier ce `1` donne à `ssx` une
  information fausse : `IsAttached → 1` puis `Open → DEVICE_NOT_FOUND`. Un
  titre qui ne teste pas le retour d'`Open` croira avoir un micro. La réponse
  console attendue est `0` (ou, pour un `dev_num` hors `[0,8)`, `0` aussi).
  Recommandation : rendre `check_device(dev)` — donc `0` sans micro — **et
  journaliser la première fois**, parce que c'est le seul endroit du module où
  s'écarter de RPCS3 rapproche de la console.
- **`cellMicGetType`.** RPCS3 rend `3` (`USBAUDIO`) pour un device nul, `-1`
  au-delà du slot 7. Console : `0` (`CELLMIC_TYPE_UNKNOWN`) ou `-1`
  (`UNDEF`) pour un slot vide. `ssx` n'importe pas la fonction, donc ce n'est
  pas bloquant pour ce lot — mais c'est la même famille d'erreur que
  `IsAttached`, et un port qui écrit `3` fabrique un périphérique.
- **`cellMicGetStatus`.** RPCS3 rend `CELL_OK` et remplit 36 octets de valeurs
  plausibles (48000 Hz, 5, 10, 60…) sans qu'aucun micro existe. C'est un
  « succès fabriqué » au sens de la règle du projet : l'appelant reçoit un
  statut complet d'un périphérique qui n'est pas là. La réponse console
  attendue est `0x8014010e`. Ici encore, `ssx` n'importe pas la fonction.

Synthèse, sur les 9 imports de `ssx` : **huit réponses sont sûres** — deux
succès logiciels (`Init`, `End` → `0`) et six refus `0x8014010e` (`Open`,
`Close`, `Start`, `Read`, `GetSignalState`, `SetSignalAttr`, ces deux derniers
conditionnés à un pointeur non nul) — et **une est fausse chez RPCS3** :
`IsAttached` → `1` là où une console sans micro ne peut répondre que `0`. Le
`GetSignalState`/`SetSignalAttr` avec pointeur nul (`PARAM`) n'est pas un écart
entre les deux : c'est l'ordre des contrôles, identique chez RPCS3 et à
reproduire tel quel.

---

## 8. Cinq pièges

### 8.1 `IsAttached` rend 1 : le titre croit au micro, `Open` le détrompe

`:929-935`. Aucun état consulté, aucune initialisation requise, aucune borne sur
`dev_num` : c'est la seule fonction du module qui rende une valeur sans
consulter quoi que ce soit. Conséquence
mécanique pour `ssx`, qui importe **les deux** : `IsAttached(0) == 1` puis
`Open(0)` → `0x8014010e`. Si le titre ne teste pas `Open` (beaucoup ne testent
que `IsAttached`, puisque c'est la fonction prévue pour ça), il décrétera un
buffer nul en boucle et le symptôme apparaîtra comme un blocage du jeu, pas
comme une erreur de micro. Le remède n'est pas de rendre `CELL_OK` à `Open` —
ce serait le « faux succès » — c'est de rendre `0` à `IsAttached` et de
journaliser la divergence.

### 8.2 `CellMicStatus` fait 36 octets, pas 40, et rien ne le vérifie

`§5.4`. 7 × `be_s32` + 2 × `be_f32`, offsets 0..32, taille 36. Il n'existe
**aucun** `CHECK_SIZE_ALIGN` dans `cellMic.h/.cpp` : la seule preuve est la somme
des champs. Un `memset(status, 0, 40)` ou un `static_assert(sizeof == 40)` écrit
4 octets au-delà de la structure de l'appelant — les 4 octets suivants sont
souvent un cookie ou le pointeur de retour d'un objet voisin, et le crash tombe
plusieurs fonctions plus loin. C'est la forme exacte du bug
`CellVideoOutDeviceInfo` (0x1C8 réel, 0x3A0 rédigé) que `AGENTS.md` cite. À
l'inverse, `CellMicInputFormatI` fait **8** octets (4 × u8 + u32), et l'écrire
en 12 (u32 sampleRate aligné à 8) casse `dataType`/`sampleRate` sans faute
visible.

### 8.3 L'ordre des contrôles n'est pas le même partout, et `ssx` en dépend

Trois ordres coexistent dans le module :

| fonction | pointeur | `init` | device | état |
|---|---|---|---|---|
| `GetSignalState` `:1161` | **1** | 2 | 3 | 4 (`NOT_OPEN`) |
| `SetSignalAttr` `:1137` | **1** | 2 | 3 | 4 |
| `GetFormatEx` `:1212` | **1** | 2 | 3 | 4 |
| `GetDeviceGUID` `:1422-1428` | 1, **écrit** `0xffffffff` | 2 | — | — |
| `OpenEx` / `Close` / `Start` / `Stop` / `Read` / `Reset` | — | 1 | 2 | 3 |
| `GetDeviceAttr` | — | 1 | `dev_num<0 ? PARAM` **avant** device | — |
| `StartEx` | — | **`iflags` avant** `init` | — | — |

Conséquence concrète : `GetSignalState(0, X, NULL)` **avant** `Init` rend
`0x80140104` (`PARAM`), pas `0x80140103` (`NOT_INIT`). Un port qui « range » les
contrôles dans l'ordre naturel init-d'abord rend un code différent sur un appel
que `ssx` peut très bien faire (boucle d'init partielle). Et `GetDeviceGUID`
écrit dans le buffer de l'appelant **avant** de rendre `NOT_INIT` : l'écriture
doit avoir lieu, dans cet ordre, même sur le chemin d'échec.

### 8.4 `cellMicRead` rend un compte d'octets, pas `CELL_OK`

`§3.7`. Sur succès, `r3` = nombre d'octets copiés (0 légitime quand le buffer
est vide), signé-étendu sur 64 bits ; ce n'est jamais `0` « OK » par accident,
c'est `n`. Un port qui rend `CELL_OK` fait tourner le titre sur un `read == 0`
permanent (ou sur un buffer qu'il croit rempli). Trois sous-pièges dans la même
fonction :

1. `data == NULL` rend **`0`** (succès, 0 octet) et ce contrôle est **après**
   `init`, device et `is_opened` : `Read(0, NULL, 256)` sans micro rend
   `0x8014010e`, pas `0`.
2. Le test d'ouverture est `!is_opened() || !(signal_types & type)`, donc un
   device ouvert en `DSP` et interrogé en `RAW` rend `NOT_OPEN`
   (`0x80140107`) — pas `PARAM`. C'est pour cela que `Open` passe
   `signalType = CELLMIC_SIGTYPE_DSP` : `Read` et `Open` doivent parler du même
   bit (1).
3. `CELLMIC_SIGTYPE_AUX` (2) rend `not_an_error(0)` codé en dur : succès, zéro
   octet, `// TODO`. Un titre qui lit en `Aux` boucle indéfiniment **avec un
   code de succès** — c'est un faux succès que RPCS3 commet lui-même ; `ssx`
   n'importe que `cellMicRead` (DSP), donc le cas ne se présente pas ici.

### 8.5 Une taille de structure n'est pas un type, et `ps3recomp` l'a confondu

`§5.5`. `CellMicDeviceAttr` est une **énumération de sélecteurs** (9, 10, 201,
202, 301, 302) passée par valeur en `a1` ; `refs/ps3recomp/libs/audio/cellMic.h`
la déclare comme une structure de 24 octets (`sampleRate`, `channels`,
`reserved[4]`) et un port qui prend ce header pour la spec écrira dans les
mauvais registres : `GetDeviceAttr(dev, CELLMIC_DEVATTR_GAIN, &v, NULL)` attend
`GAIN` dans `a1` et le pointeur de sortie dans `a2` ; avec la version
« structure », on passe un pointeur en `a1` et le handler compare une adresse
aux constantes d'attribut, rend `PARAM`, et l'attribut n'est jamais lu. Le même
fichier invente `cellMicRead` à 4 arguments et une table
`CELL_MIC_ERROR_*` dont les valeurs ne coïncident pas avec
`CELL_MICIN_ERROR_*` (`0x80140101` y vaut « pas initialisé »). Règle : la seule
source de types pour ce module est `refs/rpcs3/.../cellMic.h`, et tout ce
qu'elle ne contient pas (`CellMicInfo`) n'existe pas.

---

## 9. Ce qu'il faut mesurer avant d'écrire le handler

Le port n'a aujourd'hui **aucun** moyen de savoir si `ssx` teste le retour de
`Open`. Trois mesures, dans le même run, journal à l'appui :

1. **La séquence réelle d'appels** — un `LOG_INFO` par handler avec `dev_num` et
   le code rendu. Ce qui tranche §8.1 : si `ssx` appelle `Open` ne serait-ce
   qu'une fois, la réponse `0x8014010e` est sur le chemin critique du boot et
   `IsAttached` doit rendre `0`. Si `ssx` n'appelle jamais `Open`, le module
   n'est qu'une sonde et le refus nommé suffit.
2. **`IsAttached` avant et après `Open`** — deux lignes, et l'on voit si le
   titre partitionne sur cette valeur. C'est la seule mesure qui dise si
   l'écart console/RPCS3 change quelque chose pour ce titre.
3. **La valeur de `sig_state` passée à `GetSignalState` et de `sig_attrib` à
   `SetSignalAttr`** — `ssx` les importe tous les deux ; si les appels arrivent
   avec `value == NULL`, la branche `PARAM` est la seule jamais exécutée, et
   l'ordre des contrôles (§8.3) devient le seul point d'implémentation qui
   compte.

Et une non-régression, dans le même journal : aucune ligne
`unimplemented ... cellMic` ne doit apparaître — un refus nommé s'écrit sous son
propre nom, jamais sous `unimplemented`, sans quoi le handler ne résout pas et
le module reste mort sans le dire.

---

## 10. Annexe : la table complète des codes

Attention au nom : dans la référence ils s'appellent `CELL_MICIN_ERROR_*`
(« MIC **IN** », entrée), pas `CELL_MIC_ERROR_*`. Le préfixe `CELL_MIC_ERROR_*`
est celui inventé par `refs/ps3recomp/libs/audio/cellMic.h:18-24`, avec des
**valeurs différentes** (`0x80140101` y est « pas initialisé ») : cette table-là
n'est pas la bonne et ne doit pas être recopiée. Les valeurs ci-dessous sont
`cellMic.h:10-31`, et la colonne « rendu » vient d'un relevé des `return` de
`cellMic.cpp`.

### 10.1 Codes généraux — `cellMic.h:10-31`

| nom | valeur | rendu par RPCS3 ? | où |
|---|---|---|---|
| `CELL_MICIN_ERROR_ALREADY_INIT` | `0x80140101` | oui | `:849` (`Init` en double) |
| `CELL_MICIN_ERROR_DEVICE` | `0x80140102` | **non** | jamais rendu ; `SYSTEM` en est un alias (`:26`) |
| `CELL_MICIN_ERROR_NOT_INIT` | `0x80140103` | oui | 20 sites : `:864, 884, 944, 969, 999, 1026, 1074, 1119, 1143, 1167, 1218, 1271, 1300, 1330, 1345, 1403, 1430, 1447, 1464, 1487` |
| `CELL_MICIN_ERROR_PARAM` | `0x80140104` | oui | 14 sites : `:964` (iflags), `:1029` (`dev<0`), `:1042` (chanvol `>2` ou `arg2` nul), `:1060`, `:1086`, `:1103`, `:1114` (pointeur nul), `:1138`, `:1162`, `:1202` (`sig_state` inconnu), `:1213` (format nul), `:1423` (GUID nul), `:1459` (type nul), `:1490` (`dev<0` ou statut nul) |
| `CELL_MICIN_ERROR_PORT_FULL` | `0x80140105` | **non** | jamais rendu ; les 8 slots sont fixes |
| `CELL_MICIN_ERROR_ALREADY_OPEN` | `0x80140106` | oui | `:892` (`OpenEx`) |
| `CELL_MICIN_ERROR_NOT_OPEN` | `0x80140107` | oui | `:952, 977, 1007, 1126, 1150, 1174, 1225, 1353, 1411` |
| `CELL_MICIN_ERROR_NOT_RUN` | `0x80140108` | **non** | `Stop` sur device ouvert non démarré rend `CELL_OK` |
| `CELL_MICIN_ERROR_TRANS_EVENT` | `0x80140109` | **non** | jamais rendu |
| `CELL_MICIN_ERROR_OPEN` | `0x8014010a` | **non** | jamais rendu (l'échec d'ouverture donne `NOT_SUPPORT`) |
| `CELL_MICIN_ERROR_SHAREDMEMORY` | `0x8014010b` | **non** | jamais rendu |
| `CELL_MICIN_ERROR_MUTEX` | `0x8014010c` | **non** | jamais rendu |
| `CELL_MICIN_ERROR_EVENT_QUEUE` | `0x8014010d` | oui | `:1276, 1305` (`lv2_event_queue::find` échoue) |
| `CELL_MICIN_ERROR_DEVICE_NOT_FOUND` | `0x8014010e` | oui | 12 sites : `:887, 947, 972, 1002, 1032, 1077, 1122, 1146, 1170, 1221, 1348, 1406` |
| `CELL_MICIN_ERROR_FATAL` | `0x8014010f` | oui | `:544` (ALSA refuse `alcCaptureStart`) |
| `CELL_MICIN_ERROR_DEVICE_NOT_SUPPORT` | `0x80140110` | oui | `:466` (build sans OpenAL), `:504` (aucun taux/canal n'ouvre) |

Les trois alias commentés (`:26-28`) — `SYSTEM`, `SYSTEM_NOT_FOUND`,
`SYSTEM_NOT_SUPPORT` — pointent sur `DEVICE`, `DEVICE_NOT_FOUND`,
`DEVICE_NOT_SUPPORT`.

### 10.2 Codes DSP — `cellMic.h:33-51`

| nom | valeur | rendu par RPCS3 ? |
|---|---|---|
| `CELL_MICIN_ERROR_DSP` | `0x80140200` | non |
| `CELL_MICIN_ERROR_DSP_ASSERT` | `0x80140201` | non |
| `CELL_MICIN_ERROR_DSP_PATH` | `0x80140202` | non |
| `CELL_MICIN_ERROR_DSP_FILE` | `0x80140203` | non |
| `CELL_MICIN_ERROR_DSP_PARAM` | `0x80140204` | non |
| `CELL_MICIN_ERROR_DSP_MEMALLOC` | `0x80140205` | non |
| `CELL_MICIN_ERROR_DSP_POINTER` | `0x80140206` | non |
| `CELL_MICIN_ERROR_DSP_FUNC` | `0x80140207` | non |
| `CELL_MICIN_ERROR_DSP_MEM` | `0x80140208` | non |
| `CELL_MICIN_ERROR_DSP_ALIGN16` | `0x80140209` | non |
| `CELL_MICIN_ERROR_DSP_ALIGN128` | `0x8014020a` | non |
| `CELL_MICIN_ERROR_DSP_EAALIGN128` | `0x8014020b` | non |
| `CELL_MICIN_ERROR_DSP_LIB_HANDLER` | `0x80140216` | non |
| `CELL_MICIN_ERROR_DSP_LIB_INPARAM` | `0x80140217` | non |
| `CELL_MICIN_ERROR_DSP_LIB_NOSPU` | `0x80140218` | non |
| `CELL_MICIN_ERROR_DSP_LIB_SAMPRATE` | `0x80140219` | non |

Les 16 codes `DSP_*` n'apparaissent **que** dans le formateur de chaînes
(`cellMic.cpp:49-84`) : aucun handler ne les rend. Un port qui les rendrait
inventerait une erreur que la référence n'émet pas ; à l'inverse, aucun d'eux ne
doit servir de refus nommé pour une fonction non implémentée — le refus nommé
d'une fonction absente, c'est l'erreur de la fonction, pas un code DSP.

### 10.3 Autres constantes utiles

| nom | valeur | source |
|---|---|---|
| `CELL_MAX_MICS` | 8 | `cellMic.h:126` |
| `MAX_MICS_PERMISSABLE` | 4 | `cellMic.h:127` |
| `NullDeviceID` | `-1` | `cellMic.h:129` |
| `CELL_MIC_STARTFLAG_LATENCY_4` / `_2` / `_1` | `1` / `2` / `3` | `cellMic.h:131-133` |
| `CELLMIC_TYPE_UNDEF` … `_A2DP` | `-1, 0, 1, 2, 3, 4, 5` | `cellMic.h:113-122` |
| `CELLMIC_SIGTYPE_NULL` / `DSP` / `AUX` / `RAW` | `0` / `1` / `2` / `4` | `cellMic.h:105-111` |

`CELLMIC_SIGTYPE_RAW` vaut **4**, pas 3 : le test `signal_types & type` de
`cell_mic_read` en dépend, et `2` et `4` sont deux bits distincts.

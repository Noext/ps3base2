# `cellMic` — rapport d'implémentation

Branche de travail : `/tmp/opencode/work/mic/` (hors dépôt, rien écrit dans
`.agents/worktrees/hle-conformite`). Fiche lue en entier : `/tmp/opencode/fiches/mic-impl.md`
(866 lignes à l'écran, 785 selon le brief — même document).
Référence relue pour les constantes et l'ordre des contrôles, pas recopiée de la fiche :
`/root/Dev/ps3/refs/rpcs3/rpcs3/Emu/Cell/Modules/cellMic.h:10-141` et
`cellMic.cpp:210-270, 425-570, 830-1010, 1110-1240, 1330-1390`.

## 1. Résultat du test

```
$ cd /tmp/opencode/work/mic && ./mic_handlers
...
mic_handlers: 44 checks, 0 failures
$ echo $?
0
```

`44` = 1 contrôle d'allocation + 43 contrats (codes exacts, non-écritures,
extension de signe, noms d'enregistrement). Aucun échec, aucun contrôle ignoré.

Compilation : la ligne exacte du brief, à ceci près que les `-I` pointent vers le
worktree en lecture seule (`runtime/src/hle/cellMic.cpp` n'y existe pas encore) :

```
W=/root/Dev/ps3/moteur/ps3base2/.agents/worktrees/hle-conformite
g++ -std=c++20 -O0 -march=native -I "$W/runtime/include" -I "$W/runtime/src" \
    -I "$W/runtime/src/hle" -o mic_handlers mic_handlers.cpp \
    "$W/runtime/src/"{memory,regions,mem,reservation,codewatch,backtrace_port,host,log}.cpp \
    -lpthread -ldl
```

Avec `-Wall -Wextra`, zéro avertissement dans `cellMic.cpp` et dans
`mic_handlers.cpp` ; les seuls avertissements viennent des en-têtes existants
(`ops.h` paramètre `b` inutilisé, et le `base` inutilisé de la macro `HLE_FUNC`,
comme pour tous les handlers du dépôt).

## 2. Handlers écrits — 9/9, module `cellMic`

Module `cellMic` vérifié dans `docs/conformite/data/console-map.json`
(`games.ssx.rows`) : les neuf lignes portent `"module": "cellMic"`, chacune avec
son NID. C'est sous ce nom qu'ils sont enregistrés.

| NID | handler | sans micro, `init` fait | ordre effectif |
|---|---|---|---|
| `8325E02D` | `cellMicInit` | `CELL_OK` ; 2ᵉ Init → `0x80140101` | already-init, puis reset des 8 slots |
| `C6328CAA` | `cellMicEnd` | `CELL_OK` ; sans Init → `0x80140103` | init ; devices **non** fermés |
| `DD1B59F0` | `cellMicOpen` | `0x8014010e` | init → device → ALREADY_OPEN → NOT_SUPPORT |
| `8D229F8E` | `cellMicClose` | `0x8014010e` (pas `0x80140107`) | init → device → NOT_OPEN |
| `1B42101B` | `cellMicIsAttached` | **`0`** | device seul (écart assumé, §3) |
| `DD724314` | `cellMicStart` | `0x8014010e` | init → device → NOT_OPEN → FATAL |
| `07E1B12C` | `cellMicRead` | `0x8014010e`, jamais `0` | init → device → `(opened & DSP)` → data nul → octets |
| `B30780EB` | `cellMicGetSignalState` | `0x8014010e`, `value` non écrit | **pointeur** → init → device → NOT_OPEN → `sig_state` |
| `323DEB41` | `cellMicSetSignalAttr` | `0x8014010e`, `value` non lu | **pointeur** → init → device → NOT_OPEN → OK sans écriture |

Chaque handler journalise son nom, `dev_num`, ses arguments et le code rendu
(`LOG_INFO`), comme le demande la fiche §9. Aucun ne tombe dans la branche
« unresolved » : les neuf noms résolvent, et aucun ne rend `CELL_OK` pour une
action qui n'a pas eu lieu.

Aucune structure de sortie n'est écrite : `GetStatus` (36 octets) et
`GetFormat*` (8 octets) ne sont pas importés par `ssx`, donc le piège « 36 ou 40 »
de la fiche §8.2 n'est pas sur ce chemin. Le seul écrit de données est celui de
`GetSignalState`, 4 octets, et il est inatteignable sans device ouvert.

## 3. L'écart documenté : `cellMicIsAttached` répond 0

Décision de la fiche §7.2/§8.1 appliquée et écrite en tête du fichier : la
fonction rend `check_device(dev) ? 1 : 0`, donc **`0`** sur une console sans
micro, pour tout `dev_num` (y compris `8`, `200`, `-7`) et **sans exiger `Init`**
— la référence ne consulte ni `init` ni `dev_num`, et cette implémentation ne
consulte que la table de devices. La divergence est journalisée une fois en
`LOG_WARN`, nommément (`RPCS3 returns the constant 1 (cellMic.cpp:929-935)`).

C'est un choix mesurable, pas un oubli : la fiche §9 donne exactement la mesure
qui le tranche (séquence réelle des appels, `IsAttached` avant/après `Open`),
et elle n'a pas été faite ici — le brief interdit de lancer le jeu. Tant qu'elle
n'est pas faite, l'écart est visible dans le journal du titre à chaque run.

## 4. Refus nommé : un seul

| emplacement | refus | pourquoi |
|---|---|---|
| `cellMicGetSignalState`, `CELLMIC_SIGSTATE_MICENG` (5) | `CELL_ENOSYS` (`0x80010003`), nommé dans le log | la valeur est `device.calculate_energy_level()`, l'énergie RMS du buffer DSP (`cellMic.cpp:604-624`). Ce port n'a aucun chemin qui remplit ce buffer, donc aucune énergie à mesurer ; une constante serait une mesure inventée. Cinq est un état défini (`PARAM` serait faux), c'est le port qui ne peut pas répondre. |

Cette branche est **inatteignable aujourd'hui** : il faut un device enregistré
*et* ouvert, et rien dans le port ne peut enregistrer un device (§5). Les autres
cases de `GetSignalState` (LOCTALK 9, FARTALK 1, NSR 0.0, AGC 1.0, SPKENG 10.0)
sont littérales dans la référence et écrites telles quelles en `be_u32`/`be_f32`.

## 5. Pourquoi un device ne peut jamais exister ici

Vérifié, pas supposé :

- `grep -rn "cellMic" runtime/src/ runtime/include/` → **0** occurrence avant ce fichier.
- `grep -rn "AudioInRegister\|cellAudioIn\|AudioInPort" runtime/src/ runtime/include/`
  → rien : `cellAudioInRegisterDevice` (`cellAvconfExt.cpp:515-542`), la seconde
  voie d'enregistrement de la référence, n'a pas de contrepartie.
- `open_microphone` (`cellMic.cpp:319-506`) a besoin d'OpenAL/ALSA ; le port n'a
  pas de backend de capture.

Donc les branches « device enregistré » de `Open`, `Close`, `Start` et `Read`
sont écrites (`ALREADY_OPEN`, `NOT_OPEN`, `FATAL`, compte d'octets) mais
inatteignables. Elles existent pour que le lot suivant ne trouve pas un handler
qui répond `CELL_OK` après le contrôle qu'il était censé faire : `Open` rend
`DEVICE_NOT_SUPPORT` (`0x80140110`, « slot mais matériel inutilisable », pas
`NOT_FOUND`), `Start` rend `FATAL` (`0x8014010f`, la sortie `alcCaptureStart`,
`:544`), `Read` rend `0` octet (buffer vide, la réponse de la référence pour un
anneau vide). Chacune est commentée avec sa ligne.

## 6. Écarts de forme assumés (en plus d'`IsAttached`)

1. **`GetSignalState` sur pointeur non nul mais non mappé → `PARAM`** au lieu du
   fault de la référence (qui déréférence sans contrôle, comme `cellVoice` le
   documente). Même famille que `cellKb::mapped`. Contrôlé par un CHECK
   (`UNMAPPED = 0xFFFF0000`).
2. **`SetSignalAttr` ne contrôle pas le mapping** : la référence ne lit jamais
   les octets derrière `value`, donc refuser un pointeur non mappé serait refuser
   ce que la console accepte (la leçon `sys_fs_chmod`). Seul `!value` → `PARAM`.
3. Les champs `event_queue_key` / `event_queue_source` de `mic_context` ne sont
   pas reproduits : `SetNotifyEventQueue{,2}` et `RemoveNotifyEventQueue` ne sont
   pas importés par `ssx`, donc aucun état de file n'existe. `End` n'a rien à
   effacer et le dit en commentaire.

## 7. Où la fiche était insuffisante

1. **`module` d'enregistrement.** La fiche dit de le vérifier mais ne le donne
   pas ; `console-map.json` le donne (`cellMic`). Rien de bloquant, mais la
   consigne « enregistré sous le module que les imports portent » demandait une
   lecture hors fiche.
2. **`IsAttached` et `init`.** La fiche recommande `check_device(dev)` sans dire
   si `init` doit être exigé. `check_device` ne le teste pas dans la référence ;
   j'ai suivi la référence (aucun contrôle d'`init`), ce qui laisse la fonction
   répondre 0 avant `Init` — cohérent avec « elle ne consulte aucun état ».
3. **`calculate_energy_level` n'est pas transcrite.** La fiche cite
   `cellMic.cpp:604-624` sans l'algorithme ; même avec un buffer, `MICENG` aurait
   demandé une lecture directe de la référence. C'est la raison du refus nommé.
4. **La branche `Start` d'un device ouvert sans backend.** La fiche dit « échec
   ALSA → `FATAL` » (§3.6), sans traiter le cas « pas de backend du tout ». J'ai
   choisi `FATAL` (la capture ne démarre pas), pas `CELL_OK`.
5. **`Read` sur anneau vide.** La fiche dit « 0 quand le buffer est vide » (§3.7)
   mais ne dit pas quoi répondre quand il n'y a pas de buffer du tout ; 0 octet
   est la même réponse et la seule vraie.
6. **Le nombre de contrôles à tester n'est donné nulle part** : la fiche liste les
   contrats par handler, pas les 43 assertions qui les couvrent. Le découpage du
   test est donc le mien (un CHECK par clause de ses tableaux §3).

## 8. Ce qui reste à faire pour que le module vive

- `tests/mic_handlers.cpp` doit entrer dans `CMakeLists.txt` (bloc ci-dessous),
  sinon le test n'est pas dans `ctest`. Le runtime, lui, ramasse
  `runtime/src/hle/*.cpp` par glob : aucun ajout de source n'est nécessaire.
- Mesure §9 de la fiche au prochain lancement de `ssx` : séquence réelle des
  appels, `IsAttached` avant/après `Open`, valeur de `sig_state`/`sig_attrib`.
  C'est la seule chose qui puisse confirmer ou infirmer l'écart §3.
- Si un titre importe un jour `GetStatus`/`GetFormat*`/`GetDeviceAttr`, c'est là
  que les tailles 36 et 8 de la fiche §5 deviennent critiques.

```diff
--- a/CMakeLists.txt
+++ b/CMakeLists.txt
@@ (après le bloc mouse_handlers, ligne ~802)
+# mic_handlers: the nine cellMic exports ssx imports -- Init/End are software,
+# every device call answers DEVICE_NOT_FOUND with no slot registered, the
+# pointer is checked before init in GetSignalState/SetSignalAttr, and IsAttached
+# answers the device table (0) where RPCS3 returns a constant 1.
+add_executable(mic_handlers tests/mic_handlers.cpp runtime/src/memory.cpp runtime/src/regions.cpp runtime/src/mem.cpp runtime/src/reservation.cpp runtime/src/codewatch.cpp runtime/src/backtrace_port.cpp runtime/src/host.cpp runtime/src/log.cpp)
+target_include_directories(mic_handlers PRIVATE runtime/include "${CMAKE_SOURCE_DIR}/runtime/src" "${CMAKE_SOURCE_DIR}/runtime/src/hle")
+target_compile_options(mic_handlers PRIVATE ${PS3BASE_ARCH_FLAGS})
+target_link_libraries(mic_handlers PRIVATE ${CMAKE_DL_LIBS} pthread)
+add_test(NAME mic_handlers COMMAND mic_handlers)
```

Note d'application : dans l'arbre, la ligne 28 de `mic_handlers.cpp` devient
`#include "../runtime/src/hle/cellMic.cpp"` (comme `tests/mouse_handlers.cpp`) ;
les deux fichiers sont côte à côte dans `/tmp/opencode/work/mic`, d'où le
`#include "cellMic.cpp"` livré ici.

## 9. Diff à appliquer

```diff
--- a/runtime/src/hle/cellMic.cpp
+++ b/runtime/src/hle/cellMic.cpp
@@ -0,0 +1,383 @@
+/* ps3base -- cellMic: the nine exports ssx imports.
+ *
+ * Fiche /tmp/opencode/fiches/mic-impl.md, derived from
+ * refs/rpcs3/rpcs3/Emu/Cell/Modules/cellMic.{h,cpp}. The NIDs are the title's
+ * own import table (docs/conformite/data/console-map.json, games.ssx.rows):
+ * 8325E02D Init, C6328CAA End, DD1B59F0 Open, 8D229F8E Close, 1B42101B
+ * IsAttached, DD724314 Start, 07E1B12C Read, B30780EB GetSignalState,
+ * 323DEB41 SetSignalAttr -- module "cellMic", which is the name registered here.
+ * Before this file all nine fell through to the unresolved branch, which answers
+ * r3 = 0 once and says nothing.
+ *
+ * A console with no microphone plugged in still has the library: the 8 slots,
+ * the shared memory and the state machine are software. So Init answers
+ * CELL_OK, End answers CELL_OK, and every call that names a device answers
+ * CELL_MICIN_ERROR_DEVICE_NOT_FOUND (0x8014010e) -- the code the enumeration
+ * exists for. That is also what RPCS3 answers with its default configuration
+ * (Microphone Type = Null, system_config.h:280-281 -> register_device hits
+ * "case null: break", cellMic.cpp:227-229, so all 8 slots stay unregistered).
+ *
+ * This port registers no device ever, and not only by configuration: there is
+ * no capture path. rg -n "AudioIn" runtime/src/ returns nothing, so
+ * cellAudioInRegisterDevice -- the second way the reference fills a slot,
+ * cellAvconfExt.cpp:515-542 -- has no counterpart here, and open_microphone
+ * (:319-506) has no backend to open. A device slot can therefore never leave
+ * mic_registered = false, which is why every device call below stops at
+ * DEVICE_NOT_FOUND. The branches past it are written out anyway, so the next
+ * lot does not find a handler that silently answers CELL_OK after the check it
+ * was supposed to make.
+ *
+ * Deliberate deviation, and the only one:
+ *
+ *   cellMicIsAttached. refs/.../cellMic.cpp:929-935 takes no lock, consults
+ *   neither init nor dev_num, and returns the constant 1 with a "// TODO" --
+ *   its own author marks it as unmodelled. A console cannot answer "attached"
+ *   for an unregistered slot: the function exists so the title knows whether to
+ *   open. Here it answers check_device(dev) ? 1 : 0, i.e. 0 without a
+ *   microphone, and logs the divergence once. Fiche section 8.1: with the
+ *   constant 1, IsAttached(0) == 1 followed by Open(0) -> DEVICE_NOT_FOUND makes
+ *   a title that trusts IsAttached read a buffer nobody fills, and the symptom
+ *   appears as a hang, not as a microphone error. Returning CELL_OK from Open
+ *   instead would be the fake success; this is the other side of the same
+ *   trade, and the console's answer is the measurable one.
+ *
+ * No output structure is written by these nine: GetStatus and GetFormat* (the
+ * 36-byte CellMicStatus and the 8-byte CellMicInputFormatI) are not imported by
+ * ssx, so the "36 not 40" size trap (fiche 8.2) is not on this path at all.
+ */
+#include "common.h"
+
+#include <atomic>
+#include <cstring>
+#include <mutex>
+
+namespace hle {
+
+namespace {
+
+/* CellMicInError, refs/.../cellMic.h:10-31. Only the codes these nine handlers
+ * can return are named; DEVICE, PORT_FULL, NOT_RUN, TRANS_EVENT, OPEN,
+ * SHAREDMEMORY and MUTEX are never returned by any handler in the reference. */
+constexpr int32_t MIC_ALREADY_INIT = static_cast<int32_t>(0x80140101);
+constexpr int32_t MIC_NOT_INIT = static_cast<int32_t>(0x80140103);
+constexpr int32_t MIC_PARAM = static_cast<int32_t>(0x80140104);
+constexpr int32_t MIC_ALREADY_OPEN = static_cast<int32_t>(0x80140106);
+constexpr int32_t MIC_NOT_OPEN = static_cast<int32_t>(0x80140107);
+constexpr int32_t MIC_DEVICE_NOT_FOUND = static_cast<int32_t>(0x8014010e);
+constexpr int32_t MIC_FATAL = static_cast<int32_t>(0x8014010f);
+constexpr int32_t MIC_DEVICE_NOT_SUPPORT = static_cast<int32_t>(0x80140110);
+
+/* 0x80010003, the tree's named refusal for a value that genuinely cannot be
+ * produced. Used in exactly one place, cellMicGetSignalState's MICENG case. */
+constexpr int32_t CELL_ENOSYS = static_cast<int32_t>(0x80010003);
+
+constexpr uint32_t MAX_MICS = 8;            /* CELL_MAX_MICS, cellMic.h:126 */
+constexpr uint8_t SIGTYPE_DSP = 1;          /* CELLMIC_SIGTYPE_DSP, cellMic.h:105-111 */
+
+/* CellMicSignalState, cellMic.h:53-61. 2 and 7+ are not defined: 2 falls into
+ * the reference's default and returns PARAM. */
+constexpr uint32_t SIGSTATE_LOCTALK = 0;
+constexpr uint32_t SIGSTATE_FARTALK = 1;
+constexpr uint32_t SIGSTATE_NSR = 3;
+constexpr uint32_t SIGSTATE_AGC = 4;
+constexpr uint32_t SIGSTATE_MICENG = 5;
+constexpr uint32_t SIGSTATE_SPKENG = 6;
+
+/* One slot, the fields the nine handlers touch. The defaults are a null device
+ * (microphone_device's own defaults, cellMic.h:274-386). */
+struct DeviceState {
+    bool registered = false;
+    bool opened = false;
+    bool started = false;
+    uint8_t signal_types = 0;
+};
+
+struct MicState {
+    bool init = false;
+    DeviceState dev[MAX_MICS];
+};
+
+std::mutex g_lock;
+MicState g_mic;
+
+/* mic_context::check_device, cellMic.cpp:254-262: dev_num >= 8 is false, and a
+ * negative dev_num arrives there as a huge u32, also false. No handler tests
+ * dev_num against anything else. */
+bool check_device(int32_t dev_num) {
+    return dev_num >= 0 && static_cast<uint32_t>(dev_num) < MAX_MICS &&
+           g_mic.dev[dev_num].registered;
+}
+
+DeviceState& device(int32_t dev_num) { return g_mic.dev[static_cast<uint32_t>(dev_num)]; }
+
+/* be_f32: the guest reads these four bytes as a big-endian float, which is the
+ * big-endian bit pattern of the value. */
+void write_be_f32(uint32_t addr, float v) {
+    uint32_t bits;
+    std::memcpy(&bits, &v, sizeof bits);
+    vm::write32(addr, bits);
+}
+
+}  // namespace
+
+/* cellMicInit(), refs/.../cellMic.cpp:842-855. ALREADY_INIT, else CELL_OK.
+ * load_config_and_init (:152-181) resets mic_list = {} and re-registers from
+ * config; with the null handler nothing is registered, and this port has no
+ * registering path at all (see the header comment). */
+HLE_FUNC(cellMic, cellMicInit) {
+    std::lock_guard lk(g_lock);
+    if (g_mic.init) {
+        LOG_INFO("cellMic", "cellMicInit: already initialised -> 0x80140101");
+        return ret(ctx, MIC_ALREADY_INIT);
+    }
+    for (DeviceState& d : g_mic.dev) d = DeviceState{};   /* load_config_and_init: mic_list = {} */
+    g_mic.init = true;
+    LOG_INFO("cellMic", "cellMicInit: %u slots, none registered (no audio-in path) -> CELL_OK",
+             MAX_MICS);
+    ret(ctx, 0);
+}
+
+/* cellMicEnd(), :857-872. NOT_INIT, else CELL_OK. Devices are NOT closed: the
+ * reference only clears init and the event queue fields, so mic_opened would
+ * survive an End/Init pair. Here nothing can be open. */
+HLE_FUNC(cellMic, cellMicEnd) {
+    std::lock_guard lk(g_lock);
+    if (!g_mic.init) {
+        LOG_INFO("cellMic", "cellMicEnd: not initialised -> 0x80140103");
+        return ret(ctx, MIC_NOT_INIT);
+    }
+    g_mic.init = false;
+    /* :867-869 clears event_queue_key and event_queue_source. The three queue
+     * functions that set them are not among ssx's imports, so no such state
+     * exists in this port. */
+    LOG_INFO("cellMic", "cellMicEnd -> CELL_OK (devices are not closed, as in the reference)");
+    ret(ctx, 0);
+}
+
+/* cellMicOpen(dev, rate), :899-904 -> cellMicOpenEx(dev, rate, rawChannel 1,
+ * DSPSampleRate rate, bufferSizeMS 0x80, CELLMIC_SIGTYPE_DSP), :876-897.
+ * NOT_INIT -> DEVICE_NOT_FOUND -> ALREADY_OPEN -> open_microphone. */
+HLE_FUNC(cellMic, cellMicOpen) {
+    const int32_t dev_num = s32(ctx, 0);
+    const int32_t sample_rate = s32(ctx, 1);
+    std::lock_guard lk(g_lock);
+    if (!g_mic.init) {
+        LOG_INFO("cellMic", "cellMicOpen(dev=%d, rate=%d): not initialised -> 0x80140103", dev_num,
+                 sample_rate);
+        return ret(ctx, MIC_NOT_INIT);
+    }
+    if (!check_device(dev_num)) {
+        LOG_INFO("cellMic", "cellMicOpen(dev=%d, rate=%d): slot not registered -> 0x8014010e",
+                 dev_num, sample_rate);
+        return ret(ctx, MIC_DEVICE_NOT_FOUND);
+    }
+    DeviceState& d = device(dev_num);
+    if (d.opened) {
+        LOG_INFO("cellMic", "cellMicOpen(dev=%d): already open -> 0x80140106", dev_num);
+        return ret(ctx, MIC_ALREADY_OPEN);
+    }
+    /* A registered slot would reach open_microphone, which asks OpenAL/ALSA for
+     * a capture device and, when no rate and no channel opens, returns
+     * DEVICE_NOT_SUPPORT (:504). This port has no capture backend, so that is
+     * this exit -- not CELL_OK, and not DEVICE_NOT_FOUND, which means "no slot".
+     * Unreachable today: nothing can set registered. */
+    LOG_WARN("cellMic", "cellMicOpen(dev=%d, rate=%d): no capture backend -> 0x80140110", dev_num,
+             sample_rate);
+    ret(ctx, MIC_DEVICE_NOT_SUPPORT);
+}
+
+/* cellMicClose(dev), :937-955. NOT_INIT -> DEVICE_NOT_FOUND -> NOT_OPEN ->
+ * close_microphone. mic_registered stays true in the reference, so a closed
+ * device can be opened again without re-registering. */
+HLE_FUNC(cellMic, cellMicClose) {
+    const int32_t dev_num = s32(ctx, 0);
+    std::lock_guard lk(g_lock);
+    if (!g_mic.init) {
+        LOG_INFO("cellMic", "cellMicClose(dev=%d): not initialised -> 0x80140103", dev_num);
+        return ret(ctx, MIC_NOT_INIT);
+    }
+    if (!check_device(dev_num)) {
+        LOG_INFO("cellMic", "cellMicClose(dev=%d): slot not registered -> 0x8014010e", dev_num);
+        return ret(ctx, MIC_DEVICE_NOT_FOUND);
+    }
+    DeviceState& d = device(dev_num);
+    if (!d.opened) {
+        LOG_INFO("cellMic", "cellMicClose(dev=%d): never opened -> 0x80140107", dev_num);
+        return ret(ctx, MIC_NOT_OPEN);
+    }
+    d.started = false;   /* close_microphone stops a started device first, :508-532 */
+    d.opened = false;
+    LOG_INFO("cellMic", "cellMicClose(dev=%d) -> CELL_OK", dev_num);
+    ret(ctx, 0);
+}
+
+/* cellMicIsAttached(dev): the deliberate deviation, see the header comment.
+ * RPCS3 returns the constant 1 here (:929-935, "// TODO"). This answers the
+ * device table, so a console with no microphone answers 0. The reference
+ * consults neither init nor dev_num, and neither does this: only check_device,
+ * which is false for every slot and for dev_num outside [0,8). */
+HLE_FUNC(cellMic, cellMicIsAttached) {
+    const int32_t dev_num = s32(ctx, 0);
+    std::lock_guard lk(g_lock);
+    const bool attached = check_device(dev_num);
+    static std::atomic<bool> deviation_logged{false};
+    if (!deviation_logged.exchange(true)) {
+        LOG_WARN("cellMic",
+                 "cellMicIsAttached: answering the device table (0 without a slot) where "
+                 "RPCS3 returns the constant 1 (cellMic.cpp:929-935); a console cannot report "
+                 "an unregistered slot as attached -- fiche 8.1");
+    }
+    LOG_INFO("cellMic", "cellMicIsAttached(dev=%d) -> %d", dev_num, attached ? 1 : 0);
+    ret(ctx, attached ? 1 : 0);
+}
+
+/* cellMicStart(dev) = cellMicStartEx(dev, 0), :986-990 -> :959-984. The iflags
+ * check of the Ex form (:963-964) is before init, but Start passes 0 so it can
+ * never fire from this export. Order: init -> device -> NOT_OPEN -> start. */
+HLE_FUNC(cellMic, cellMicStart) {
+    const int32_t dev_num = s32(ctx, 0);
+    std::lock_guard lk(g_lock);
+    if (!g_mic.init) {
+        LOG_INFO("cellMic", "cellMicStart(dev=%d): not initialised -> 0x80140103", dev_num);
+        return ret(ctx, MIC_NOT_INIT);
+    }
+    if (!check_device(dev_num)) {
+        LOG_INFO("cellMic", "cellMicStart(dev=%d): slot not registered -> 0x8014010e", dev_num);
+        return ret(ctx, MIC_DEVICE_NOT_FOUND);
+    }
+    DeviceState& d = device(dev_num);
+    if (!d.opened) {
+        LOG_INFO("cellMic", "cellMicStart(dev=%d): not open -> 0x80140107", dev_num);
+        return ret(ctx, MIC_NOT_OPEN);
+    }
+    /* start_microphone (:537-557) returns FATAL when the capture device refuses
+     * to start (:544). With no capture backend the analogous answer is FATAL,
+     * not CELL_OK with mic_started invented. Unreachable today. */
+    LOG_WARN("cellMic", "cellMicStart(dev=%d): no capture backend -> 0x8014010f", dev_num);
+    ret(ctx, MIC_FATAL);
+}
+
+/* cellMicRead(dev, data, max_bytes), :1376-1380 -> cell_mic_read(dev, data,
+ * max_bytes, CELLMIC_SIGTYPE_DSP), :1340-1368. The success value is a byte
+ * count in r3, not CELL_OK, and it is sign-extended like every s32 return.
+ * Order: init -> device -> (opened AND the DSP bit) -> data null -> bytes. So
+ * Read(0, NULL, n) without a device is DEVICE_NOT_FOUND, not 0 (:8.4 trap 1). */
+HLE_FUNC(cellMic, cellMicRead) {
+    const int32_t dev_num = s32(ctx, 0);
+    const uint32_t data = a32(ctx, 1);
+    const uint32_t max_bytes = a32(ctx, 2);
+    std::lock_guard lk(g_lock);
+    if (!g_mic.init) {
+        LOG_INFO("cellMic", "cellMicRead(dev=%d, max_bytes=%u): not initialised -> 0x80140103",
+                 dev_num, max_bytes);
+        return ret(ctx, MIC_NOT_INIT);
+    }
+    if (!check_device(dev_num)) {
+        LOG_INFO("cellMic", "cellMicRead(dev=%d, data=0x%x, max_bytes=%u): slot not registered "
+                            "-> 0x8014010e", dev_num, data, max_bytes);
+        return ret(ctx, MIC_DEVICE_NOT_FOUND);
+    }
+    DeviceState& d = device(dev_num);
+    if (!d.opened || !(d.signal_types & SIGTYPE_DSP)) {
+        LOG_INFO("cellMic", "cellMicRead(dev=%d): not open for DSP -> 0x80140107", dev_num);
+        return ret(ctx, MIC_NOT_OPEN);
+    }
+    if (!data) {
+        LOG_INFO("cellMic", "cellMicRead(dev=%d): null buffer -> 0 bytes", dev_num);
+        return ret(ctx, 0);
+    }
+    /* The DSP ring is filled only by the OpenAL pump (:780-840); there is no
+     * such pump here, so the ring stays empty and the truthful count is 0 --
+     * the answer the reference gives for an empty ring as well. Unreachable
+     * today, because a device cannot become opened. */
+    LOG_WARN("cellMic", "cellMicRead(dev=%d, max_bytes=%u): no capture buffer -> 0 bytes", dev_num,
+             max_bytes);
+    ret(ctx, 0);
+}
+
+/* cellMicGetSignalState(dev, sig_state, value), :1157-1206. The pointer is
+ * checked BEFORE init (:1161-1162), so GetSignalState(0, X, NULL) before Init
+ * is PARAM, not NOT_INIT. An unmapped pointer is also PARAM here: the reference
+ * would fault dereferencing it (the deviation cellVoice documents as its first). */
+HLE_FUNC(cellMic, cellMicGetSignalState) {
+    const int32_t dev_num = s32(ctx, 0);
+    const uint32_t sig_state = a32(ctx, 1);
+    const uint32_t value = a32(ctx, 2);
+    if (!value || !vm::range_mapped(value, 4)) {
+        LOG_INFO("cellMic", "cellMicGetSignalState(dev=%d, state=%u, value=0x%x): pointer is not "
+                            "4 writable bytes -> 0x80140104", dev_num, sig_state, value);
+        return ret(ctx, MIC_PARAM);
+    }
+    std::lock_guard lk(g_lock);
+    if (!g_mic.init) {
+        LOG_INFO("cellMic", "cellMicGetSignalState(dev=%d): not initialised -> 0x80140103", dev_num);
+        return ret(ctx, MIC_NOT_INIT);
+    }
+    if (!check_device(dev_num)) {
+        LOG_INFO("cellMic", "cellMicGetSignalState(dev=%d): slot not registered -> 0x8014010e",
+                 dev_num);
+        return ret(ctx, MIC_DEVICE_NOT_FOUND);
+    }
+    if (!device(dev_num).opened) {
+        LOG_INFO("cellMic", "cellMicGetSignalState(dev=%d): not open -> 0x80140107", dev_num);
+        return ret(ctx, MIC_NOT_OPEN);
+    }
+    switch (sig_state) {
+    case SIGSTATE_LOCTALK: vm::write32(value, 9); break;   /* :1184, someone is talking */
+    case SIGSTATE_FARTALK: vm::write32(value, 1); break;   /* :1188, speakers probably off */
+    case SIGSTATE_NSR: write_be_f32(value, 0.0f); break;   /* :1192, no noise reduction */
+    case SIGSTATE_AGC: write_be_f32(value, 1.0f); break;   /* :1196, no gain applied */
+    case SIGSTATE_MICENG:
+        /* :1200 writes device.calculate_energy_level(), the RMS of the DSP ring
+         * (:604-624). There is no ring in this port, so there is no energy to
+         * measure, and a constant would be an invented measurement. Named
+         * refusal, not PARAM: 5 is a defined state, it is this port that cannot
+         * answer it. Unreachable today (it needs an opened device). */
+        LOG_WARN("cellMic", "cellMicGetSignalState(dev=%d, MICENG): energy needs the DSP ring, "
+                            "which this port has no path to fill -> CELL_ENOSYS", dev_num);
+        return ret(ctx, CELL_ENOSYS);
+    case SIGSTATE_SPKENG: write_be_f32(value, 10.0f); break; /* :1204, 10 decibels */
+    default:
+        LOG_INFO("cellMic", "cellMicGetSignalState(dev=%d): sig_state %u is not defined "
+                            "-> 0x80140104", dev_num, sig_state);
+        return ret(ctx, MIC_PARAM);
+    }
+    LOG_INFO("cellMic", "cellMicGetSignalState(dev=%d, state=%u) -> CELL_OK", dev_num, sig_state);
+    ret(ctx, 0);
+}
+
+/* cellMicSetSignalAttr(dev, sig_attrib, value), :1133-1155. Pointer before init,
+ * then init -> device -> NOT_OPEN -> CELL_OK. The body writes NOTHING: the
+ * reference reads no value and never compares sig_attrib to CELLMIC_SIGATTR_*,
+ * it is four checks and a "// TODO" (:1149-1154). So CELL_OK with no write is
+ * the reference's own behaviour, not a fabricated success -- which is why the
+ * bytes behind an unmapped pointer are not read either. */
+HLE_FUNC(cellMic, cellMicSetSignalAttr) {
+    const int32_t dev_num = s32(ctx, 0);
+    const uint32_t sig_attrib = a32(ctx, 1);
+    const uint32_t value = a32(ctx, 2);
+    if (!value) {
+        LOG_INFO("cellMic", "cellMicSetSignalAttr(dev=%d, attrib=%u): null pointer -> 0x80140104",
+                 dev_num, sig_attrib);
+        return ret(ctx, MIC_PARAM);
+    }
+    std::lock_guard lk(g_lock);
+    if (!g_mic.init) {
+        LOG_INFO("cellMic", "cellMicSetSignalAttr(dev=%d): not initialised -> 0x80140103", dev_num);
+        return ret(ctx, MIC_NOT_INIT);
+    }
+    if (!check_device(dev_num)) {
+        LOG_INFO("cellMic", "cellMicSetSignalAttr(dev=%d): slot not registered -> 0x8014010e",
+                 dev_num);
+        return ret(ctx, MIC_DEVICE_NOT_FOUND);
+    }
+    if (!device(dev_num).opened) {
+        LOG_INFO("cellMic", "cellMicSetSignalAttr(dev=%d): not open -> 0x80140107", dev_num);
+        return ret(ctx, MIC_NOT_OPEN);
+    }
+    LOG_INFO("cellMic", "cellMicSetSignalAttr(dev=%d, attrib=%u) -> CELL_OK (nothing stored)",
+             dev_num, sig_attrib);
+    ret(ctx, 0);
+}
+
+}  // namespace hle
--- a/tests/mic_handlers.cpp
+++ b/tests/mic_handlers.cpp
@@ -0,0 +1,189 @@
+/* ps3base -- cellMic, the nine exports ssx imports, through the handlers.
+ *
+ * Fiche /tmp/opencode/fiches/mic-impl.md. Contract checked here, one CHECK per
+ * clause:
+ *
+ *   Init/End are software: Init -> CELL_OK, a second Init -> ALREADY_INIT
+ *   (0x80140101), End -> CELL_OK, End without Init -> NOT_INIT (0x80140103).
+ *   Every device call with no slot registered -> DEVICE_NOT_FOUND (0x8014010e),
+ *   and the caller's buffer keeps every byte (the error comes before any write).
+ *   GetSignalState/SetSignalAttr test the POINTER before init: with a null
+ *   value before Init they answer PARAM (0x80140104), not NOT_INIT.
+ *   Read(0, NULL, n) without a device is DEVICE_NOT_FOUND, not 0: the null
+ *   check is after the device check (fiche 8.4, trap 1).
+ *   IsAttached answers the device table -- 0 without a microphone, for any
+ *   dev_num and with or without Init -- where RPCS3 returns a constant 1.
+ *   Every error leaves r3 as a sign-extended 32-bit code.
+ *   All nine are registered under the module the imports name: "cellMic".
+ */
+#include "runtime/memory.h"
+
+#include <cstdio>
+#include <cstring>
+#include <map>
+#include <string>
+
+/* In the tree this line is ../runtime/src/hle/cellMic.cpp, as in
+ * tests/mouse_handlers.cpp; here both files sit in /tmp/opencode/work/mic. */
+#include "cellMic.cpp"
+
+namespace {
+std::map<std::string, hle::Fn>& test_registry() {
+    static std::map<std::string, hle::Fn> m;
+    return m;
+}
+}
+
+namespace hle {
+Reg::Reg(const char* module, const char* name, Fn fn) {
+    test_registry()[std::string(module) + "::" + name] = fn;
+}
+}
+
+static int fails = 0;
+static int checks = 0;
+#define CHECK(cond, msg) do { \
+    checks++; \
+    if (!(cond)) { fails++; std::fprintf(stderr, "[FAIL] %s\n", msg); } \
+} while (0)
+
+namespace {
+int64_t call(ppu::Context& ctx, void (*fn)(ppu::Context&, uint8_t*), uint64_t a0 = 0,
+             uint64_t a1 = 0, uint64_t a2 = 0) {
+    ctx.gpr[3] = a0;
+    ctx.gpr[4] = a1;
+    ctx.gpr[5] = a2;
+    fn(ctx, nullptr);
+    return static_cast<int64_t>(ctx.gpr[3]);
+}
+uint32_t low32(int64_t v) { return static_cast<uint32_t>(v); }
+
+constexpr uint32_t ALREADY_INIT = 0x80140101u;
+constexpr uint32_t NOT_INIT = 0x80140103u;
+constexpr uint32_t PARAM = 0x80140104u;
+constexpr uint32_t DEVICE_NOT_FOUND = 0x8014010eu;
+constexpr uint32_t SEED = 0xEEEEEEEEu;
+/* An address in the top 64 KiB of the guest space: outside every region vm
+ * maps, so range_mapped is false and a write there would fault. */
+constexpr uint32_t UNMAPPED = 0xFFFF0000u;
+}  // namespace
+
+int main() {
+    if (!vm::init()) {
+        std::fprintf(stderr, "vm::init failed\n");
+        return 1;
+    }
+    ppu::Context ctx{};
+    const uint32_t buf = vm::alloc(vm::Region::Stack, 0x100, 0x10);
+    const uint32_t value = vm::alloc(vm::Region::Stack, 0x10, 0x10);
+    CHECK(buf && value, "guest memory allocated");
+
+    /* ---- before Init: init is the first check of six handlers ------------- */
+    CHECK(low32(call(ctx, hle::hle_cellMic_cellMicOpen, 0, 48000)) == NOT_INIT,
+          "cellMicOpen before Init -> NOT_INIT");
+    CHECK(low32(call(ctx, hle::hle_cellMic_cellMicClose, 0)) == NOT_INIT,
+          "cellMicClose before Init -> NOT_INIT");
+    CHECK(low32(call(ctx, hle::hle_cellMic_cellMicStart, 0)) == NOT_INIT,
+          "cellMicStart before Init -> NOT_INIT");
+    CHECK(low32(call(ctx, hle::hle_cellMic_cellMicRead, 0, buf, 256)) == NOT_INIT,
+          "cellMicRead before Init -> NOT_INIT");
+    CHECK(low32(call(ctx, hle::hle_cellMic_cellMicGetSignalState, 0, 0, value)) == NOT_INIT,
+          "cellMicGetSignalState before Init -> NOT_INIT");
+    CHECK(low32(call(ctx, hle::hle_cellMic_cellMicSetSignalAttr, 0, 0, value)) == NOT_INIT,
+          "cellMicSetSignalAttr before Init -> NOT_INIT");
+    CHECK(low32(call(ctx, hle::hle_cellMic_cellMicEnd)) == NOT_INIT,
+          "cellMicEnd without Init -> NOT_INIT");
+
+    /* The pointer is checked before init in these two (:1161-1162, :1137). */
+    CHECK(low32(call(ctx, hle::hle_cellMic_cellMicGetSignalState, 0, 0, 0)) == PARAM,
+          "GetSignalState(null value) before Init -> PARAM, not NOT_INIT");
+    CHECK(low32(call(ctx, hle::hle_cellMic_cellMicSetSignalAttr, 0, 0, 0)) == PARAM,
+          "SetSignalAttr(null value) before Init -> PARAM, not NOT_INIT");
+
+    /* IsAttached consults neither init nor dev_num in the reference, and here
+     * only the device table: no slot, so 0 before Init too. */
+    CHECK(low32(call(ctx, hle::hle_cellMic_cellMicIsAttached, 0)) == 0,
+          "IsAttached(0) before Init -> 0: a console has no attached microphone");
+
+    /* ---- Init ------------------------------------------------------------- */
+    CHECK(low32(call(ctx, hle::hle_cellMic_cellMicInit)) == 0, "cellMicInit -> CELL_OK");
+    CHECK(low32(call(ctx, hle::hle_cellMic_cellMicInit)) == ALREADY_INIT,
+          "cellMicInit twice -> ALREADY_INIT (0x80140101)");
+
+    /* ---- a console with no microphone: no slot is registered -------------- */
+    CHECK(low32(call(ctx, hle::hle_cellMic_cellMicOpen, 0, 48000)) == DEVICE_NOT_FOUND,
+          "cellMicOpen(0) -> DEVICE_NOT_FOUND (0x8014010e)");
+    CHECK(low32(call(ctx, hle::hle_cellMic_cellMicOpen, 8, 48000)) == DEVICE_NOT_FOUND,
+          "cellMicOpen(8) -> DEVICE_NOT_FOUND: 8 is outside CELL_MAX_MICS");
+    CHECK(low32(call(ctx, hle::hle_cellMic_cellMicOpen, static_cast<uint32_t>(-1), 48000)) ==
+              DEVICE_NOT_FOUND,
+          "cellMicOpen(-1) -> DEVICE_NOT_FOUND, not a slot read out of bounds");
+    CHECK(low32(call(ctx, hle::hle_cellMic_cellMicClose, 0)) == DEVICE_NOT_FOUND,
+          "cellMicClose(0) -> DEVICE_NOT_FOUND, not NOT_OPEN (the slot does not exist)");
+    CHECK(low32(call(ctx, hle::hle_cellMic_cellMicStart, 0)) == DEVICE_NOT_FOUND,
+          "cellMicStart(0) -> DEVICE_NOT_FOUND");
+
+    /* Read, and its non-write contract. */
+    std::memset(vm::ptr(buf), 0xEE, 0x100);
+    CHECK(low32(call(ctx, hle::hle_cellMic_cellMicRead, 0, buf, 256)) == DEVICE_NOT_FOUND,
+          "cellMicRead(0) -> DEVICE_NOT_FOUND, not a byte count");
+    CHECK(vm::read32(buf) == SEED,
+          "cellMicRead wrote nothing: the caller's buffer keeps its bytes");
+    CHECK(low32(call(ctx, hle::hle_cellMic_cellMicRead, 0, 0, 256)) == DEVICE_NOT_FOUND,
+          "cellMicRead(0, NULL, 256) -> DEVICE_NOT_FOUND: the null check is after the device check");
+
+    /* GetSignalState / SetSignalAttr: no device, and not one byte written. */
+    std::memset(vm::ptr(value), 0xEE, 0x10);
+    CHECK(low32(call(ctx, hle::hle_cellMic_cellMicGetSignalState, 0, 0, value)) ==
+              DEVICE_NOT_FOUND,
+          "GetSignalState(0) -> DEVICE_NOT_FOUND");
+    CHECK(vm::read32(value) == SEED,
+          "GetSignalState wrote nothing on the DEVICE_NOT_FOUND path");
+    CHECK(low32(call(ctx, hle::hle_cellMic_cellMicGetSignalState, 200, 0, value)) ==
+              DEVICE_NOT_FOUND,
+          "GetSignalState(200) -> DEVICE_NOT_FOUND");
+    CHECK(low32(call(ctx, hle::hle_cellMic_cellMicSetSignalAttr, 0, 0, value)) ==
+              DEVICE_NOT_FOUND,
+          "SetSignalAttr(0) -> DEVICE_NOT_FOUND");
+    CHECK(vm::read32(value) == SEED,
+          "SetSignalAttr wrote nothing: the reference stores no signal attribute either");
+    /* Deviation documented in cellMic.cpp: a non-null but unmapped value is
+     * PARAM here, where the reference would fault dereferencing it. */
+    CHECK(low32(call(ctx, hle::hle_cellMic_cellMicGetSignalState, 0, 0, UNMAPPED)) == PARAM,
+          "GetSignalState(unmapped value) -> PARAM, no fault");
+
+    /* IsAttached: 0 for every dev_num, no Init needed, no state invented. */
+    CHECK(low32(call(ctx, hle::hle_cellMic_cellMicIsAttached, 0)) == 0, "IsAttached(0) -> 0");
+    CHECK(low32(call(ctx, hle::hle_cellMic_cellMicIsAttached, 200)) == 0,
+          "IsAttached(200) -> 0: no constant 1 for a slot that does not exist");
+    CHECK(low32(call(ctx, hle::hle_cellMic_cellMicIsAttached, static_cast<uint32_t>(-7))) == 0,
+          "IsAttached(-7) -> 0");
+
+    /* Sign extension: an error is a 32-bit code sign-extended into r3. */
+    call(ctx, hle::hle_cellMic_cellMicOpen, 0, 48000);
+    CHECK(ctx.gpr[3] == 0xFFFFFFFF8014010Eull,
+          "DEVICE_NOT_FOUND is sign-extended in r3 (0xffffffff8014010e)");
+
+    /* ---- End, and the second Init after End ------------------------------- */
+    CHECK(low32(call(ctx, hle::hle_cellMic_cellMicEnd)) == 0, "cellMicEnd -> CELL_OK");
+    CHECK(low32(call(ctx, hle::hle_cellMic_cellMicEnd)) == NOT_INIT,
+          "cellMicEnd twice -> NOT_INIT");
+    CHECK(low32(call(ctx, hle::hle_cellMic_cellMicOpen, 0, 48000)) == NOT_INIT,
+          "cellMicOpen after End -> NOT_INIT");
+    CHECK(low32(call(ctx, hle::hle_cellMic_cellMicInit)) == 0,
+          "cellMicInit after End -> CELL_OK (the pair is reusable)");
+
+    /* ---- registration: the module the imports name, and all nine ---------- */
+    static const char* const names[] = {
+        "cellMicInit",       "cellMicEnd",          "cellMicOpen",
+        "cellMicClose",      "cellMicIsAttached",   "cellMicStart",
+        "cellMicRead",       "cellMicGetSignalState", "cellMicSetSignalAttr",
+    };
+    for (const char* n : names) {
+        CHECK(test_registry().count(std::string("cellMic::") + n) == 1,
+              "registered under module cellMic (the imports' module name)");
+    }
+
+    std::printf("mic_handlers: %d checks, %d failures\n", checks, fails);
+    return fails ? 1 : 0;
+}
```

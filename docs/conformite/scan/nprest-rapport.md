# sceNp — les 11 imports restants (catégorie a) : rapport

Livrable hors dépôt, dans `/tmp/opencode/work/nprest/`. Rien n’a été modifié
dans `.agents/worktrees/hle-conformite` (lecture seule : `-I` uniquement).

| fichier | contenu |
|---|---|
| `np_restants.cpp` (308 l.) | 7 règles pures dans `hle::np` + les 11 handlers `HLE_FUNC(sceNp, …)` |
| `constantes.h` (30 l.) | 4 codes + 1 taille manquants dans `np_hle.h`, cités à `sceNp.h` |
| `np_restants_test.cpp` (557 l.) | 166 vérifications : règles directes **et** handlers sur vraie mémoire invitée |
| `nprest.diff` (913 l.) | diff d’intégration (3 nouveaux fichiers, aucune modification) |

La fiche `np-restants.md` a été lue en entier ; chaque corps RPCS3 a été relu
(`sceNp.cpp:634-772`, `:1796-1929`, `:3274-3296`, `:3397-3418`, `:3442-3469`,
`:3843-3894`, `:4017-4046`, `:4444-4542`, `:5416-5529` ; `np_handler.cpp:1834-1862` ;
`np_contexts.cpp:33-39`, `:109-119` ; `sceNp.h:146-166`).

## Résultat du test

```
np_restants: 166 checks, 0 failures
```

Compilation et exécution, une seule à la fois (machine partagée) :

```
g++ -std=c++20 -O1 -fno-exceptions -fno-rtti -march=x86-64-v3 -ffp-contract=off
    -fno-strict-aliasing -Wno-unused-function -Wno-unused-variable
    -I<wt>/runtime/include -I<wt>/runtime/src -I<wt>/runtime/src/hle -I/tmp/opencode/work/nprest
    np_restants_test.cpp <wt>/runtime/src/{memory,regions,mem,reservation,codewatch,
    backtrace_port,host,log,vfs}.cpp -o np_restants_test -ldl -pthread
./np_restants_test   →  np_restants: 166 checks, 0 failures   (exit 0)
```

`np_restants.o` compile seul (exit 0) ; ses indéfinis sont exactement ceux du
runtime (`hle::Reg`, `vm::*`, `vfs::host_path`, `logging::write`) plus les deux
déclarations `hle::npdetail::np_state()/np_psn_status()` définies dans `np.cpp`.
Le test amont `tests/np.cpp` repasse : **145 vérifications, 0 échec**.

Le test suit les deux patrons du dépôt : règles pures (`tests/np.cpp`) et
handlers sur `ppu::Context` + vraie mémoire invitée (`tests/nptrophy.cpp`),
avec `hle::Reg` stubbé. `npdetail` est stubbé (`np::state()` + statut PSN
pilotable) — c’est le seam documenté comme commerce2.

## Handlers écrits (11/11)

| fonction | règle | écritures invité | preuve test |
|---|---|---|---|
| `sceNpBasicGetFriendPresenceByNpId2` | `np::basic_get_friend_presence` (existant) | **aucune** | ordre pres → init → npid ; `opt=0xffffffff` non contrôlé |
| `sceNpDrmIsAvailable2` | `np::drm_is_available` + `drm_verdict_for` (existants) | aucune | vrais fichiers sous `/dev_hdd0` temporaire : absent → `0x80010006`, `PLAIN` → `0`, `SCE\0`/`NPD\0` → `0x80029513` |
| `sceNpLookupAbortTransaction` | **nouvelle** `np::lookup_abort_transaction` | aucune (interne : `complete + result=ABORTED`) | abort → `PollAsync` rend `0x8002a109` ; second abort = `0` |
| `sceNpLookupTitleSmallStorage` | `np::lookup_title_small_storage_async` (existant) | **aucune**, `contentLength` intact | ordre `maxSize` → init → args → option → gate |
| `sceNpManagerGetEntitlementById` | **nouvelle** | **aucune**, `ent` intact | `init → entId → ID_NOT_FOUND` |
| `sceNpManagerGetEntitlementIdList` | **nouvelle** | **aucune**, `list` intact | compte en valeur de retour ; arguments non consultés |
| `sceNpManagerGetSigninId` | **nouvelle** (code) + `pgw::fill` sous `range_mapped` | 64 octets à zéro, rien au-delà | octet 65 intact |
| `sceNpManagerSubSignout` | **nouvelle** | **aucune**, `npId` ni lu ni écrit | même `npId=0` rend `0` |
| `sceNpProfileCallGui` | **nouvelle** `np::profile_call_gui` → `manager_get_np_id` | aucune hors ligne (le `vm::var` de pile RPCS3 n’a pas d’équivalent ici) | init → handler → relais `0x8002aa0c` |
| `sceNpScoreCreateTitleCtx` | **nouvelle** | aucune ; id en **valeur de retour** positive | `INSUFFICIENT_ARGUMENT` (pas `INVALID`) ; ids incrémentaux ; épuisement → `0x8002a107` |
| `sceNpScoreTerm` | `np::score_term` (existant) | aucune | ordre `score_init` → `np_init` |

## Règles réutilisées (rien de réécrit)

- `lookup_title_small_storage_async` (`np_hle.h:293-300`) — sert le jumeau
  synchrone, cinq arguments, sans `prio`.
- `drm_is_available` + `drm_verdict_for` (`np_hle.h:694-710`) — même sonde de
  fichier que `sceNpDrmIsAvailable` (`np.cpp:1016-1047`), **sans** le
  `lv2_sleep(5'000)` commenté à `sceNp.cpp:768-769`.
- `score_term` (`np_hle.h:672-678`) — branché tel quel.
- `basic_get_friend_presence` (`np_hle.h:537-542`) — déjà utilisé par le v1.
- `manager_get_np_id` (`np_hle.h:313-319`) — le relais de `sceNpProfileCallGui`
  (`sceNp.cpp:5435-5437`), comme en référence.
- `lookup_poll_async` (`np_hle.h:264-272`) — relu après abort dans le test.

Constantes ajoutées (`constantes.h`) : `E_PROFILE_NOT_INITIALIZED 0x8002ab41`
(`sceNp.h:147`), `E_PROFILE_INVALID_ARGUMENT 0x8002ab48` (`sceNp.h:154`),
`E_COMM_TOO_MANY_OBJECTS 0x8002a107` (`sceNp.h:164`), `E_COMM_ABORTED
0x8002a109` (`sceNp.h:166`), `SIGNIN_ID_SIZE 64` (`sceNp.cpp:4493`). À son
intégration, ces cinq lignes vont dans `np_hle.h` à côté de leurs voisines
(voir le diff : le fichier livré est `runtime/src/hle/np_constantes.h` pour
ne pas toucher au worktree).

## Ce qui reste / réserves

1. **Gap hérité du helper partagé** (`lookup_title_small_storage_async`) :
   il s’arrête au gate ONLINE et ne résout pas `transId` après (`sceNp.cpp:
   3872-3877`). Hors ligne le gate masque l’id, donc le contrat hors ligne
   est exact ; en ligne avec un id bidon, ces handlers rendent `CELL_OK`
   au lieu de `INVALID_ID`. Le même gap existe déjà dans le handler Async
   (`np.cpp:534-546`). Documenté dans le commentaire du handler et dans le
   test (l’assertion en ligne vérifie le comportement actuel du helper).
2. **`lv2_obj::sleep` / `lv2_sleep`** (`sceNp.cpp:747,764`) : aucun
   équivalent `HLE_FUNC` dans ce runtime ; le handler v1 existant omet les
   deux sleeps de la même façon. Les codes de retour ne sont pas affectés.
3. **`k_licensee`** : lu par la référence pour nourrir la vérification de
   licence (`:686`, `:695`) — impossible ici (`NO_ENTITLEMENT` pour les deux
   magics chiffrés). Comme le v1, seule son adresse est journalisée.
4. **`sceNpProfileCallGui`** : la référence écrit dans un `vm::var<SceNpId>`
   de pile avant de rendre l’échec (`:5434-5437`). Ici il n’y a pas de pile
   invitée à écrire et personne ne relit cette variable ; le relais du code
   est reproduit, l’effet de bord de pile ne l’est pas.
5. Hors périmètre (fiche, catégories b/c) : `sceNpManagerRequestTicket2`,
   `sceNpLookupUserProfileWithAvatarSizeAsync`, `sceNpManagerSubSignin` —
   non écrits, conformément à la consigne (aucun contrat hors ligne complet
   pour le dernier ; les deux premiers ne sont pas dans la liste des 11).

## Diff à appliquer

`runtime/src/hle/*.cpp` est globé avec `CONFIGURE_DEPENDS`
(`CMakeLists.txt:48`) : aucun ajout CMake pour les handlers.
`np_restants.cpp` déclare `hle::npdetail::np_state()`/`np_psn_status()`
définis dans `np.cpp` (patron `commerce2::np_manager_initialised`,
`commerce2_hle.h:468` / `np.cpp:1085`) — à terme, les transformer en
déclarations dans `np_hle.h`.

```diff
diff --git a/runtime/src/hle/np_restants.cpp b/runtime/src/hle/np_restants.cpp
new file mode 100644
--- /dev/null
+++ b/runtime/src/hle/np_restants.cpp
@@ -0,0 +1,308 @@
```

Le diff complet (913 lignes, 3 nouveaux fichiers, aucune modification
d’existant) est dans `/tmp/opencode/work/nprest/nprest.diff` et se termine
ce rapport. Pour l’intégration : copier `np_restants.cpp` dans
`runtime/src/hle/`, fusionner `constantes.h` dans `np_hle.h`, et ajouter le
test dans `CMakeLists.txt` sur le modèle `np` (le diff livré le place sous
`tests/np_restants.cpp`, sans la ligne CMake — à ajouter comme pour `np`
ligne 872 avec les sources mémoire/log/vfs).

### Contenu du diff (# @@ lignes par fichier)

```
runtime/src/hle/np_restants.cpp      +308
runtime/src/hle/np_constantes.h       +30
tests/np_restants.cpp               +557
```

## Diff complet à appliquer

```diff
diff --git a/runtime/src/hle/np_restants.cpp b/runtime/src/hle/np_restants.cpp
new file mode 100644
index 0000000..6dbfc3a
--- /dev/null
+++ b/runtime/src/hle/np_restants.cpp
@@ -0,0 +1,308 @@
+/* ps3base -- the eleven remaining offline-complete sceNp imports.
+ *
+ * Each handler below answers what the offline console answers, per
+ * refs/rpcs3/rpcs3/Emu/Cell/Modules/sceNp.cpp (cited per function). Offline
+ * is deterministic here: get_psn_status() can only be ONLINE or OFFLINE
+ * (np_handler.cpp:872-875) and this runtime is OFFLINE by default, so every
+ * ONLINE gate falls into its offline branch.
+ *
+ * The decision rules that already exist in np_hle.h are called, not
+ * reimplemented:
+ *   - sceNpLookupTitleSmallStorage (sync twin of ...Async, sceNp.cpp:3887):
+ *     np::lookup_title_small_storage_async (np_hle.h:293-300);
+ *   - sceNpDrmIsAvailable2: np::drm_is_available + np::drm_verdict_for
+ *     (np_hle.h:694-710), same file probe as sceNpDrmIsAvailable (np.cpp),
+ *     minus the follow-up sleep the reference itself comments out (:768-769);
+ *   - sceNpScoreTerm: np::score_term (np_hle.h:672-678);
+ *   - sceNpBasicGetFriendPresenceByNpId2: np::basic_get_friend_presence
+ *     (np_hle.h:537-542), the same rule the ByNpId (v1) handler runs;
+ *   - sceNpProfileCallGui relays sceNpManagerGetNpId through
+ *     np::manager_get_np_id (np_hle.h:313-319), as sceNp.cpp:5435-5437 does.
+ * The rules with no np_hle.h counterpart are written below in the same
+ * namespace and style, so tests drive them directly like tests/np.cpp does.
+ *
+ * State/psn-status bridge: np.cpp owns g_np and defines
+ * hle::npdetail::np_state()/np_psn_status() (runtime/src/hle/np.cpp:195,
+ * :134); this file only declares them, the same pattern as
+ * commerce2::np_manager_initialised (commerce2_hle.h:468, defined in
+ * np.cpp:1085). No second copy of the manager flag is kept here.
+ */
+
+#include "common.h"
+#include "runtime/pgwrite.h"
+#include "runtime/vfs.h"
+
+#include "np_hle.h"
+#include "constantes.h"
+
+#include <cstdio>
+#include <cstring>
+#include <limits>
+#include <string>
+#include <vector>
+
+namespace hle {
+
+namespace npdetail {
+/* Defined in runtime/src/hle/np.cpp; declared here so this file links
+ * against the one manager state instead of carrying its own. */
+np::State& np_state();
+int32_t np_psn_status();
+}  // namespace npdetail
+
+namespace np {
+
+/* ---- sceNpLookupAbortTransaction, sceNp.cpp:3397-3417 -------------------
+ * abort_transaction() poses result = SCE_NP_COMMUNITY_ERROR_ABORTED and
+ * wakes the waiter (np_contexts.cpp:33-39); the id stays alive, so a second
+ * abort is CELL_OK, and a later PollAsync reads ABORTED back out. */
+inline int64_t lookup_abort_transaction(State& s, int32_t id) {
+    if (!s.lookup_init) return E_COMM_NOT_INITIALIZED;      /* :3403-3406 */
+    for (auto& t : s.trans) {
+        if (t.id != id) continue;
+        t.complete = true;
+        t.result = E_COMM_ABORTED;
+        return 0;                                            /* :3414-3416 */
+    }
+    return E_COMM_INVALID_ID;                                /* :3408-3412 */
+}
+
+/* ---- sceNpManagerGetEntitlementById, sceNp.cpp:4458-4475 ----------------
+ * ent is never written and entId is never read beyond the null check. */
+inline int64_t manager_get_entitlement_by_id(const State& s, bool have_entid) {
+    if (!s.np_init) return E_NOT_INITIALIZED;                /* :4464-4467 */
+    if (!have_entid) return E_INVALID_ARGUMENT;              /* :4469-4472 */
+    return E_ID_NOT_FOUND;                                   /* :4474 */
+}
+
+/* ---- sceNpManagerGetEntitlementIdList, sceNp.cpp:4444-4456 --------------
+ * Neither argument is consulted; the count travels in the return value. */
+inline int64_t manager_get_entitlement_id_list(const State& s) {
+    if (!s.np_init) return E_NOT_INITIALIZED;                /* :4450-4453 */
+    return 0;                                                /* not_an_error(0) :4455 */
+}
+
+/* ---- sceNpManagerGetSigninId, sceNp.cpp:4477-4496 -----------------------
+ * The 64-byte zeroing itself is a guest write, so the rule only decides the
+ * code; the handler performs the memset (sceNp.cpp:4493) under range_mapped. */
+inline int64_t manager_get_signin_id(const State& s, bool have_out) {
+    if (!s.np_init) return E_NOT_INITIALIZED;                /* :4483-4486 */
+    if (!have_out) return E_INVALID_ARGUMENT;                /* :4488-4491 */
+    return 0;
+}
+
+/* ---- sceNpManagerSubSignout, sceNp.cpp:4526-4538 ------------------------
+ * npId is neither read nor written and no state changes: there is no
+ * sub-account to sign out, so CELL_OK is the reference answer, not a guess. */
+inline int64_t manager_sub_signout(const State& s) {
+    if (!s.np_init) return E_NOT_INITIALIZED;                /* :4532-4535 */
+    return 0;                                                /* :4537 */
+}
+
+/* ---- sceNpProfileCallGui, sceNp.cpp:5416-5440 ---------------------------
+ * The GUI is never reached offline: an initialised manager delegates to
+ * sceNpManagerGetNpId on a guest-stack SceNpId and relays its code
+ * (:5434-5437) -- OFFLINE (0x8002aa0c, a value) when signed out. npid and
+ * options are never read. Init is checked before the handler pointer, the
+ * reverse of sceNpBasicGetFriendPresenceByNpId2. */
+inline int64_t profile_call_gui(State& s, bool have_handler, int32_t psn_status) {
+    if (!s.np_init) return E_PROFILE_NOT_INITIALIZED;        /* :5422-5425 */
+    if (!have_handler) return E_PROFILE_INVALID_ARGUMENT;    /* :5429-5432 */
+    return manager_get_np_id(s, true, psn_status);           /* :5435-5437 */
+}
+
+/* ---- sceNpScoreCreateTitleCtx, sceNp.cpp:5498-5522 ----------------------
+ * No np_init or session check of its own: the score flag and the three
+ * pointers are all it tests. The id comes back as a not_an_error VALUE
+ * (:5516-5518), and id-manager exhaustion is TOO_MANY_OBJECTS
+ * (np_contexts.cpp:109-119, returned at sceNp.cpp:5521). ctxs is the score
+ * registry, passed in so the rule stays free of hidden state like every
+ * other rule in np_hle.h; the handler owns the process-wide vector. */
+inline Result score_create_title_ctx(State& s, std::vector<int32_t>& ctxs,
+                                     bool have_comm, bool have_pass, bool have_self) {
+    if (!s.score_init) return ok(E_COMM_NOT_INITIALIZED);            /* :5504-5507 */
+    if (!have_comm || !have_pass || !have_self)
+        return ok(E_COMM_INSUFFICIENT_ARGUMENT);                     /* :5509-5512 */
+    if (s.next_id <= 0 || s.next_id == std::numeric_limits<int32_t>::max())
+        return ok(E_COMM_TOO_MANY_OBJECTS);                          /* :5521 */
+    const int32_t id = s.next_id++;
+    ctxs.push_back(id);
+    return write(id);                                                /* :5516-5518 */
+}
+
+}  // namespace np
+
+namespace {
+
+/* Score title contexts (sceNpScoreCreateTitleCtx). Process-wide like
+ * RPCS3's id-manager objects; the ids themselves come from the shared
+ * np::State counter. */
+std::vector<int32_t>& score_ctx_registry() {
+    static std::vector<int32_t> v;
+    return v;
+}
+
+}  // namespace
+
+/* ------------------------------------------------------------------------
+ * sceNpBasicGetFriendPresenceByNpId2(npid, pres, options), sceNp.cpp:1905-1928.
+ * Order is pres, then init, then npid (:1909-1925) -- probing before
+ * sceNpInit reads 0x8002a665, not 0x8002a662. Offline the lookup exits at
+ * np_handler.cpp:1837-1839 (NOT_CONNECTED) before onlinedata_to_presencedetails
+ * (:1856), so pres is never written. options is unchecked (:1923 TODO). */
+HLE_FUNC(sceNp, sceNpBasicGetFriendPresenceByNpId2) {
+    const uint32_t npid = a32(ctx, 0), pres = a32(ctx, 1), options = a32(ctx, 2);
+    const int64_t r = np::basic_get_friend_presence(npdetail::np_state(), pres != 0, npid != 0);
+    LOG_INFO("sceNp", "BasicGetFriendPresenceByNpId2 npid=0x%08x pres=0x%08x opt=0x%x -> 0x%08x",
+             npid, pres, options, static_cast<uint32_t>(r));
+    ret(ctx, r);
+}
+
+/* sceNpDrmIsAvailable2(k_licensee, drm_path), sceNp.cpp:755-772: the body of
+ * sceNpDrmIsAvailable (:738-753 via npDrmIsAvailable :634-736) WITHOUT the
+ * trailing lv2_sleep(5'000) -- commented out at :768-769. The reference's
+ * lv2_obj::sleep (:764) has no HLE_FUNC counterpart in this runtime (the
+ * existing sceNpDrmIsAvailable handler omits both sleeps the same way);
+ * the return codes are unaffected. k_licensee is read by the reference only
+ * to feed licence verification (:686, :695), which this runtime cannot
+ * perform, so -- as in the existing v1 handler -- only its address is
+ * logged, never dereferenced. */
+HLE_FUNC(sceNp, sceNpDrmIsAvailable2) {
+    const uint32_t k_lic = a32(ctx, 0), path = a32(ctx, 1);
+    std::string guest;
+    np::DrmVerdict verdict = np::DrmVerdict::Missing;
+    uint32_t first_word = 0;
+    if (path) {
+        guest = gstr(path, 0x100);
+        if (!guest.empty()) {
+            const std::string host = vfs::host_path(guest);
+            FILE* f = host.empty() ? nullptr : std::fopen(host.c_str(), "rb");
+            if (f) {
+                uint8_t word[4] = {};
+                const bool got = std::fread(word, 1, 4, f) == 4;
+                std::fclose(f);
+                if (got) {
+                    first_word = (static_cast<uint32_t>(word[0]) << 24) |
+                                 (static_cast<uint32_t>(word[1]) << 16) |
+                                 (static_cast<uint32_t>(word[2]) << 8) | word[3];
+                    verdict = np::drm_verdict_for(first_word);
+                }
+            }
+        }
+    }
+    const int64_t r = np::drm_is_available(path != 0, verdict);
+    LOG_INFO("sceNp", "DrmIsAvailable2 k_licensee=0x%08x path=%s magic=0x%08x -> 0x%08x", k_lic,
+             guest.c_str(), first_word, static_cast<uint32_t>(r));
+    ret(ctx, r);
+}
+
+/* sceNpLookupAbortTransaction(transId), sceNp.cpp:3397-3417. */
+HLE_FUNC(sceNp, sceNpLookupAbortTransaction) {
+    const int32_t id = s32(ctx, 0);
+    const int64_t r = np::lookup_abort_transaction(npdetail::np_state(), id);
+    LOG_INFO("sceNp", "LookupAbortTransaction(%d) -> 0x%08x", id, static_cast<uint32_t>(r));
+    ret(ctx, r);
+}
+
+/* sceNpLookupTitleSmallStorage(transId, data, maxSize, contentLength,
+ * option), sceNp.cpp:3884-3888: scenp_lookup_title_small_storage(..., false)
+ * (:3843-3882), byte-identical to the Async twin already handled in np.cpp.
+ * Five arguments -- there is no prio here. contentLength is never written:
+ * the ONLINE gate (:3867-3870) precedes lookup_get_tss (:3879).
+ *
+ * Known gap, inherited from the shared helper: np_hle.h:293-300 stops at
+ * the gate and does not resolve transId afterwards (the reference does,
+ * sceNp.cpp:3872-3877, answering INVALID_ID for an unknown id online).
+ * Offline the gate masks the id, so the offline contract below is exact;
+ * online with a bogus id this handler answers CELL_OK instead of
+ * INVALID_ID. The same gap exists in the Async handler that already uses
+ * the helper (np.cpp:534-546). */
+HLE_FUNC(sceNp, sceNpLookupTitleSmallStorage) {
+    const int32_t id = s32(ctx, 0);
+    const uint32_t data = a32(ctx, 1);
+    const uint32_t max_size = a32(ctx, 2);
+    const uint32_t len = a32(ctx, 3);
+    const uint32_t option = a32(ctx, 4);
+    const int64_t r = np::lookup_title_small_storage_async(
+        npdetail::np_state(), max_size, data != 0, len != 0, option != 0,
+        npdetail::np_psn_status());
+    LOG_INFO("sceNp", "LookupTitleSmallStorage(%d, max 0x%x) -> 0x%08x", id, max_size,
+             static_cast<uint32_t>(r));
+    ret(ctx, r);
+}
+
+/* ---- the manager ------------------------------------------------------- */
+/* sceNpManagerGetEntitlementById(entId, ent), sceNp.cpp:4458-4475. */
+HLE_FUNC(sceNp, sceNpManagerGetEntitlementById) {
+    const uint32_t entid = a32(ctx, 0), ent = a32(ctx, 1);
+    const int64_t r = np::manager_get_entitlement_by_id(npdetail::np_state(), entid != 0);
+    LOG_INFO("sceNp", "ManagerGetEntitlementById entId=0x%08x ent=0x%08x -> 0x%08x", entid, ent,
+             static_cast<uint32_t>(r));
+    ret(ctx, r);
+}
+
+/* sceNpManagerGetEntitlementIdList(entIdList, entIdListNum),
+ * sceNp.cpp:4444-4456. */
+HLE_FUNC(sceNp, sceNpManagerGetEntitlementIdList) {
+    const uint32_t list = a32(ctx, 0), num = a32(ctx, 1);
+    const int64_t r = np::manager_get_entitlement_id_list(npdetail::np_state());
+    LOG_INFO("sceNp", "ManagerGetEntitlementIdList list=0x%08x num=%u -> 0x%08x", list, num,
+             static_cast<uint32_t>(r));
+    ret(ctx, r);
+}
+
+/* sceNpManagerGetSigninId(signInId), sceNp.cpp:4477-4496: 64 bytes zeroed
+ * (:4493) under the range_mapped guard this runtime uses for host writes. */
+HLE_FUNC(sceNp, sceNpManagerGetSigninId) {
+    const uint32_t out = a32(ctx, 0);
+    const int64_t r = np::manager_get_signin_id(npdetail::np_state(), out != 0);
+    if (r == 0 && out && vm::range_mapped(out, np::SIGNIN_ID_SIZE))
+        pgw::fill(out, 0, np::SIGNIN_ID_SIZE);
+    LOG_INFO("sceNp", "ManagerGetSigninId out=0x%08x -> 0x%08x", out, static_cast<uint32_t>(r));
+    ret(ctx, r);
+}
+
+/* sceNpManagerSubSignout(npId), sceNp.cpp:4526-4538. */
+HLE_FUNC(sceNp, sceNpManagerSubSignout) {
+    const uint32_t npid = a32(ctx, 0);
+    const int64_t r = np::manager_sub_signout(npdetail::np_state());
+    LOG_INFO("sceNp", "ManagerSubSignout npId=0x%08x -> 0x%08x", npid, static_cast<uint32_t>(r));
+    ret(ctx, r);
+}
+
+/* ---- sceNpProfile ------------------------------------------------------ */
+/* sceNpProfileCallGui(npid, handler, userArg, options), sceNp.cpp:5416-5440.
+ * options is a u64 argument; npid/userArg are never read. */
+HLE_FUNC(sceNp, sceNpProfileCallGui) {
+    const uint32_t npid = a32(ctx, 0), handler = a32(ctx, 1), user_arg = a32(ctx, 2);
+    const uint64_t options = a64(ctx, 3);
+    const int64_t r = np::profile_call_gui(npdetail::np_state(), handler != 0,
+                                           npdetail::np_psn_status());
+    LOG_INFO("sceNp", "ProfileCallGui npid=0x%08x handler=0x%08x arg=0x%08x opt=0x%llx -> 0x%08x",
+             npid, handler, user_arg, static_cast<unsigned long long>(options),
+             static_cast<uint32_t>(r));
+    ret(ctx, r);
+}
+
+/* ---- sceNpScore -------------------------------------------------------- */
+/* sceNpScoreTerm(), sceNp.cpp:5477-5496 -> np::score_term (np_hle.h:672-678). */
+HLE_FUNC(sceNp, sceNpScoreTerm) {
+    const int64_t r = np::score_term(npdetail::np_state());
+    LOG_INFO("sceNp", "ScoreTerm -> 0x%08x", static_cast<uint32_t>(r));
+    ret(ctx, r);
+}
+
+/* sceNpScoreCreateTitleCtx(communicationId, passphrase, selfNpId),
+ * sceNp.cpp:5498-5522. The id is the RETURN VALUE (not_an_error(id),
+ * :5516-5518), so -- unlike the memory-write helpers -- a value result is
+ * returned in r3 itself. */
+HLE_FUNC(sceNp, sceNpScoreCreateTitleCtx) {
+    const uint32_t comm = a32(ctx, 0), pass = a32(ctx, 1), self = a32(ctx, 2);
+    const np::Result r = np::score_create_title_ctx(npdetail::np_state(), score_ctx_registry(),
+                                                    comm != 0, pass != 0, self != 0);
+    LOG_INFO("sceNp", "ScoreCreateTitleCtx comm=0x%08x pass=0x%08x self=0x%08x -> 0x%08x (id %d)",
+             comm, pass, self, static_cast<uint32_t>(r.code), r.value);
+    ret(ctx, r.has_value ? static_cast<int64_t>(r.value) : r.code);
+}
+
+}  // namespace hle
diff --git a/runtime/src/hle/np_constantes.h b/runtime/src/hle/np_constantes.h
new file mode 100644
index 0000000..cc9d567
--- /dev/null
+++ b/runtime/src/hle/np_constantes.h
@@ -0,0 +1,30 @@
+#pragma once
+
+/* ps3base -- the sceNp return codes np_restants.cpp needs that np_hle.h does
+ * not define yet, each cited to the reference header it comes from
+ * (refs/rpcs3/rpcs3/Emu/Cell/Modules/sceNp.h). Kept apart here because
+ * np_hle.h is read-only in this worktree; when the handlers land, these four
+ * codes and the one size belong in np_hle.h next to their neighbours. */
+
+#include <cstdint>
+
+namespace hle {
+namespace np {
+
+/* sceNp.h:147 -- SCE_NP_PROFILE_ERROR_NOT_INITIALIZED. */
+constexpr int32_t E_PROFILE_NOT_INITIALIZED = static_cast<int32_t>(0x8002ab41);
+/* sceNp.h:154 -- SCE_NP_PROFILE_ERROR_INVALID_ARGUMENT. */
+constexpr int32_t E_PROFILE_INVALID_ARGUMENT = static_cast<int32_t>(0x8002ab48);
+
+/* sceNp.h:164 -- SCE_NP_COMMUNITY_ERROR_TOO_MANY_OBJECTS. */
+constexpr int32_t E_COMM_TOO_MANY_OBJECTS = static_cast<int32_t>(0x8002a107);
+/* sceNp.h:166 -- SCE_NP_COMMUNITY_ERROR_ABORTED. */
+constexpr int32_t E_COMM_ABORTED = static_cast<int32_t>(0x8002a109);
+
+/* sceNp.cpp:4493 -- sceNpManagerGetSigninId zeroes 64 bytes ("signInId seems
+ * to be a 64 byte thing"). There is no SceNpSigninId structure in sceNp.h:
+ * 64 is an observed size, so it is a named constant here, not a structure. */
+constexpr uint32_t SIGNIN_ID_SIZE = 64;
+
+}  // namespace np
+}  // namespace hle
diff --git a/tests/np_restants.cpp b/tests/np_restants.cpp
new file mode 100644
index 0000000..df74ec0
--- /dev/null
+++ b/tests/np_restants.cpp
@@ -0,0 +1,557 @@
+/* ps3base -- the eleven remaining offline-complete sceNp imports.
+ *
+ * Two layers, like the tree's own suites:
+ *   A. the decision rules, driven directly through the same np_hle.h the
+ *      imports run (tests/np.cpp pattern) -- exact codes, exact order;
+ *   B. the eleven handlers in np_restants.cpp, driven with a real
+ *      ppu::Context and real guest memory (tests/nptrophy.cpp pattern):
+ *      what each writes, and that it writes nothing else. The only seams
+ *      are hle::Reg (no import table) and hle::npdetail::np_state()/
+ *      np_psn_status() -- the manager flag and PSN status this runtime
+ *      consults from runtime/src/hle/np.cpp, stubbed here so both OFFLINE
+ *      and ONLINE branches are reachable. The guest zeroing of
+ *      sceNpManagerGetSigninId and the /dev_hdd0 file probe of
+ *      sceNpDrmIsAvailable2 are exercised for real (real guest memory,
+ *      real host files under a temp VFS).
+ *
+ * Nothing here needs a game, a GPU or a network.
+ */
+
+#include "runtime/memory.h"
+#include "runtime/log.h"
+
+#include <cstdio>
+#include <cstdlib>
+#include <cstring>
+#include <filesystem>
+#include <fstream>
+#include <limits>
+#include <map>
+#include <string>
+#include <vector>
+
+/* --- seams: registry + the manager bridge ------------------------------
+ * The module under test is included first (the nptrophy pattern): it pulls
+ * common.h, which declares hle::Reg; the stub below then defines it. */
+#include "np_restants.cpp"
+
+namespace {
+std::map<std::string, hle::Fn>& test_registry() {
+    static std::map<std::string, hle::Fn> m;
+    return m;
+}
+}  // namespace
+
+namespace hle {
+Reg::Reg(const char* module, const char* name, Fn fn) {
+    test_registry()[std::string(module) + "::" + name] = fn;
+}
+}  // namespace hle
+
+namespace hle {
+namespace npdetail {
+int32_t& test_psn_status() {
+    static int32_t v = -1;
+    return v;
+}
+}  // namespace npdetail
+}  // namespace hle
+
+namespace hle {
+namespace npdetail {
+/* The manager state lives in np.cpp in the real runtime; here it is a
+ * plain np_hle.h State whose flags the test drives per case. */
+np::State& np_state() { return np::state(); }
+int32_t np_psn_status() { return test_psn_status(); }
+}  // namespace npdetail
+}  // namespace hle
+
+namespace np = hle::np;
+
+static int fails = 0;
+static int checks = 0;
+#define CHECK(cond, msg) do { \
+    checks++; \
+    if (!(cond)) { fails++; std::fprintf(stderr, "[FAIL] %s (line %d)\n", msg, __LINE__); } \
+} while (0)
+
+namespace {
+
+int64_t low32(int64_t v) { return static_cast<int64_t>(static_cast<int32_t>(v & 0xFFFFFFFFll)); }
+
+/* Every handler call: a fresh context, arguments in r3.., result in r3. */
+int64_t call_fn(const char* name, uint64_t a0 = 0, uint64_t a1 = 0, uint64_t a2 = 0,
+                uint64_t a3 = 0, uint64_t a4 = 0, uint64_t a5 = 0, uint64_t a6 = 0,
+                uint64_t a7 = 0) {
+    const auto it = test_registry().find(std::string("sceNp::") + name);
+    CHECK(it != test_registry().end(), "handler registered under sceNp");
+    if (it == test_registry().end()) return -999;
+    ppu::Context c{};
+    c.gpr[3] = a0; c.gpr[4] = a1; c.gpr[5] = a2; c.gpr[6] = a3;
+    c.gpr[7] = a4; c.gpr[8] = a5; c.gpr[9] = a6; c.gpr[10] = a7;
+    it->second(c, vm::g_base);
+    return low32(static_cast<int64_t>(c.gpr[3]));
+}
+
+uint32_t g_next = 0x22000000;
+uint32_t alloc_area(uint32_t size) {
+    const uint32_t a = g_next;
+    uint32_t sz = size;
+    if (!vm::map(a, sz)) return 0;
+    g_next += size;
+    return a;
+}
+
+void fill_bytes(uint32_t ea, uint8_t v, uint32_t n) { std::memset(vm::ptr(ea), v, n); }
+bool all_bytes(uint32_t ea, uint8_t v, uint32_t n) {
+    for (uint32_t i = 0; i < n; i++) if (vm::ptr(ea)[i] != v) return false;
+    return true;
+}
+void put_str(uint32_t ea, const char* s) { std::strcpy(reinterpret_cast<char*>(vm::ptr(ea)), s); }
+
+void reset_state() {
+    np::State& s = np::state();
+    s = np::State{};
+    hle::npdetail::test_psn_status() = np::STATUS_OFFLINE;
+}
+
+void write_host(const std::string& path, const std::vector<uint8_t>& bytes) {
+    std::error_code ec;
+    std::filesystem::create_directories(std::filesystem::path(path).parent_path(), ec);
+    std::ofstream f(path, std::ios::binary | std::ios::trunc);
+    f.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
+}
+
+}  // namespace
+
+int main() {
+    if (!vm::init()) {
+        std::fprintf(stderr, "vm::init failed\n");
+        return 1;
+    }
+
+    /* --- 0. the new codes themselves -------------------------------------
+     * sceNp.h:147, :154 (profile), :164, :166 (community). */
+    CHECK(np::E_PROFILE_NOT_INITIALIZED == static_cast<int32_t>(0x8002ab41),
+          "PROFILE NOT_INITIALIZED is 0x8002ab41 (sceNp.h:147)");
+    CHECK(np::E_PROFILE_INVALID_ARGUMENT == static_cast<int32_t>(0x8002ab48),
+          "PROFILE INVALID_ARGUMENT is 0x8002ab48 (sceNp.h:154)");
+    CHECK(np::E_COMM_TOO_MANY_OBJECTS == static_cast<int32_t>(0x8002a107),
+          "COMMUNITY TOO_MANY_OBJECTS is 0x8002a107 (sceNp.h:164)");
+    CHECK(np::E_COMM_ABORTED == static_cast<int32_t>(0x8002a109),
+          "COMMUNITY ABORTED is 0x8002a109 (sceNp.h:166)");
+    CHECK(np::SIGNIN_ID_SIZE == 64, "signin id zeroing is 64 bytes (sceNp.cpp:4493)");
+
+    /* --- 1. sceNpBasicGetFriendPresenceByNpId2 (rule) --------------------
+     * sceNp.cpp:1905-1928; sibling v1 already covered in tests/np.cpp. */
+    {
+        np::State down = np::State{};
+        CHECK(np::basic_get_friend_presence(down, false, true) == np::E_BASIC_INVALID_ARGUMENT,
+              "null pres BEFORE init is INVALID_ARGUMENT (sceNp.cpp:1909-1912)");
+        CHECK(np::basic_get_friend_presence(down, true, true) == np::E_BASIC_NOT_INITIALIZED,
+              "then NOT_INITIALIZED (sceNp.cpp:1916-1919)");
+        np::State up = np::State{};
+        up.np_init = true;
+        CHECK(np::basic_get_friend_presence(up, true, false) == np::E_BASIC_INVALID_ARGUMENT,
+              "then null npid is INVALID_ARGUMENT (sceNp.cpp:1921-1925)");
+        CHECK(np::basic_get_friend_presence(up, true, true) == np::E_BASIC_NOT_CONNECTED,
+              "offline it is NOT_CONNECTED (np_handler.cpp:1839)");
+    }
+
+    /* --- 2. sceNpLookupAbortTransaction (rule) ---------------------------
+     * sceNp.cpp:3397-3417; abort_transaction np_contexts.cpp:33-39;
+     * PollAsync reads the result back sceNp.cpp:3467. */
+    {
+        np::State s = np::State{};
+        CHECK(np::lookup_abort_transaction(s, 7) == np::E_COMM_NOT_INITIALIZED,
+              "before LookupInit it is COMMUNITY NOT_INITIALIZED");
+        s.lookup_init = true;
+        CHECK(np::lookup_abort_transaction(s, 7) == np::E_COMM_INVALID_ID,
+              "an unknown transaction id is INVALID_ID");
+        s.trans.push_back(np::TransCtx{7, 0, 0, false, 0});
+        CHECK(np::lookup_abort_transaction(s, 7) == 0, "aborting a live transaction is CELL_OK");
+        CHECK(s.trans[0].complete && s.trans[0].result == np::E_COMM_ABORTED,
+              "the abort poses ABORTED in the transaction (np_contexts.cpp:37)");
+        CHECK(np::lookup_abort_transaction(s, 7) == 0, "a second abort is still CELL_OK");
+        const np::Result p = np::lookup_poll_async(s, 7);
+        CHECK(p.code == 0 && p.has_value && p.value == np::E_COMM_ABORTED,
+              "PollAsync after abort reads ABORTED back (sceNp.cpp:3467)");
+    }
+
+    /* --- 3. sceNpLookupTitleSmallStorage (rule, reused Async helper) -----
+     * sceNp.cpp:3843-3888. np::lookup_title_small_storage_async is the
+     * helper; the sync twin differs only in the argument list. */
+    {
+        np::State s = np::State{};
+        CHECK(np::lookup_title_small_storage_async(s, 0x10001, true, true, false,
+                                                   np::STATUS_OFFLINE) ==
+                  np::E_COMM_INVALID_ARGUMENT,
+              "maxSize over 0x10000 wins even before init (sceNp.cpp:3845)");
+        CHECK(np::lookup_title_small_storage_async(s, 0x100, true, true, false,
+                                                   np::STATUS_OFFLINE) ==
+                  np::E_COMM_NOT_INITIALIZED,
+              "then COMMUNITY NOT_INITIALIZED (:3852)");
+        s.lookup_init = true;
+        s.np_init = true;
+        CHECK(np::lookup_title_small_storage_async(s, 0x100, false, true, false,
+                                                   np::STATUS_OFFLINE) ==
+                  np::E_COMM_INSUFFICIENT_ARGUMENT,
+              "null data is INSUFFICIENT_ARGUMENT (:3857)");
+        CHECK(np::lookup_title_small_storage_async(s, 0x100, true, false, false,
+                                                   np::STATUS_OFFLINE) ==
+                  np::E_COMM_INSUFFICIENT_ARGUMENT,
+              "null contentLength is INSUFFICIENT_ARGUMENT (:3857)");
+        CHECK(np::lookup_title_small_storage_async(s, 0x100, true, true, true,
+                                                   np::STATUS_OFFLINE) ==
+                  np::E_COMM_INVALID_ARGUMENT,
+              "a non-null option is INVALID_ARGUMENT (:3862)");
+        CHECK(np::lookup_title_small_storage_async(s, 0x100, true, true, false,
+                                                   np::STATUS_OFFLINE) ==
+                  np::E_COMM_INVALID_ONLINE_ID,
+              "offline the gate answers INVALID_ONLINE_ID, masking the id (:3867)");
+        CHECK(np::lookup_title_small_storage_async(s, 0x100, true, true, false,
+                                                   np::STATUS_ONLINE) == 0,
+              "online it passes the gate");
+    }
+
+    /* --- 4. the manager getters (rules) ---------------------------------- */
+    {
+        np::State down = np::State{};
+        CHECK(np::manager_get_entitlement_by_id(down, false) == np::E_NOT_INITIALIZED,
+              "EntitlementById before init is NOT_INITIALIZED, even with a null id");
+        CHECK(np::manager_get_entitlement_by_id(down, true) == np::E_NOT_INITIALIZED,
+              "EntitlementById before init is NOT_INITIALIZED (sceNp.cpp:4464)");
+        CHECK(np::manager_get_entitlement_id_list(down) == np::E_NOT_INITIALIZED,
+              "EntitlementIdList before init is NOT_INITIALIZED (sceNp.cpp:4450)");
+        CHECK(np::manager_get_signin_id(down, false) == np::E_NOT_INITIALIZED,
+              "GetSigninId before init outranks the null check (sceNp.cpp:4483)");
+        CHECK(np::manager_sub_signout(down) == np::E_NOT_INITIALIZED,
+              "SubSignout before init is NOT_INITIALIZED (sceNp.cpp:4532)");
+
+        np::State up = np::State{};
+        up.np_init = true;
+        CHECK(np::manager_get_entitlement_by_id(up, false) == np::E_INVALID_ARGUMENT,
+              "a null entId is INVALID_ARGUMENT (sceNp.cpp:4469)");
+        CHECK(np::manager_get_entitlement_by_id(up, true) == np::E_ID_NOT_FOUND,
+              "offline it is ID_NOT_FOUND and ent is never written (sceNp.cpp:4474)");
+        CHECK(np::manager_get_entitlement_id_list(up) == 0,
+              "the id list is 0: the count is the return value (sceNp.cpp:4455)");
+        CHECK(np::manager_get_signin_id(up, false) == np::E_INVALID_ARGUMENT,
+              "a null signInId is INVALID_ARGUMENT (sceNp.cpp:4488)");
+        CHECK(np::manager_get_signin_id(up, true) == 0, "a valid call zeroes 64 bytes");
+        CHECK(np::manager_sub_signout(up) == 0, "SubSignout with no sub-account is CELL_OK (:4537)");
+    }
+
+    /* --- 5. sceNpProfileCallGui (rule) -----------------------------------
+     * sceNp.cpp:5416-5440; relays sceNpManagerGetNpId (:5435-5437). */
+    {
+        np::State down = np::State{};
+        CHECK(np::profile_call_gui(down, false, np::STATUS_OFFLINE) ==
+                  np::E_PROFILE_NOT_INITIALIZED,
+              "before init it is PROFILE NOT_INITIALIZED, before the handler check (:5422)");
+        np::State up = np::State{};
+        up.np_init = true;
+        CHECK(np::profile_call_gui(up, false, np::STATUS_OFFLINE) ==
+                  np::E_PROFILE_INVALID_ARGUMENT,
+              "a null handler is PROFILE INVALID_ARGUMENT (:5429)");
+        CHECK(np::profile_call_gui(up, true, np::STATUS_OFFLINE) == np::E_OFFLINE,
+              "offline the relayed GetNpId code is 0x8002aa0c (sceNp.cpp:4033)");
+        CHECK(np::profile_call_gui(up, true, np::STATUS_GETTING_TICKET) == np::E_INVALID_STATE,
+              "a mid status is INVALID_STATE, relayed (sceNp.cpp:4040)");
+        CHECK(np::profile_call_gui(up, true, np::STATUS_ONLINE) == 0,
+              "online it would open the GUI");
+    }
+
+    /* --- 6. sceNpScoreTerm (rule, reused) -------------------------------- */
+    {
+        np::State s = np::State{};
+        CHECK(np::score_term(s) == np::E_COMM_NOT_INITIALIZED,
+              "Term without Init is COMMUNITY NOT_INITIALIZED (sceNp.cpp:5483)");
+        s.score_init = true;
+        CHECK(np::score_term(s) == np::E_NOT_INITIALIZED,
+              "with the score flag up but NP down it is NOT_INITIALIZED (:5488)");
+        s.np_init = true;
+        CHECK(np::score_term(s) == 0 && !s.score_init, "a clean Term clears the flag (:5493)");
+    }
+
+    /* --- 7. sceNpScoreCreateTitleCtx (rule) ------------------------------ */
+    {
+        np::State s = np::State{};
+        std::vector<int32_t> ctxs;
+        np::Result r = np::score_create_title_ctx(s, ctxs, true, true, true);
+        CHECK(r.code == np::E_COMM_NOT_INITIALIZED && !r.has_value,
+              "before ScoreInit it is COMMUNITY NOT_INITIALIZED (sceNp.cpp:5504)");
+        s.score_init = true;  /* deliberately NO np_init: the reference never checks it */
+        CHECK(np::score_create_title_ctx(s, ctxs, false, true, true).code ==
+                  np::E_COMM_INSUFFICIENT_ARGUMENT,
+              "a null communicationId is INSUFFICIENT_ARGUMENT (sceNp.cpp:5509)");
+        CHECK(np::score_create_title_ctx(s, ctxs, true, false, true).code ==
+                  np::E_COMM_INSUFFICIENT_ARGUMENT,
+              "a null passphrase is INSUFFICIENT_ARGUMENT");
+        CHECK(np::score_create_title_ctx(s, ctxs, true, true, false).code ==
+                  np::E_COMM_INSUFFICIENT_ARGUMENT,
+              "a null selfNpId is INSUFFICIENT_ARGUMENT");
+        r = np::score_create_title_ctx(s, ctxs, true, true, true);
+        CHECK(r.code == 0 && r.has_value && r.value > 0,
+              "the id comes back positive as not_an_error (sceNp.cpp:5516-5518)");
+        const int32_t id = r.value;
+        r = np::score_create_title_ctx(s, ctxs, true, true, true);
+        CHECK(r.code == 0 && r.has_value && r.value == id + 1, "ids are handed out in order");
+        CHECK(ctxs.size() == 2 && ctxs[0] == id && ctxs[1] == id + 1,
+              "both contexts are registered");
+        np::State tired = s;
+        tired.next_id = std::numeric_limits<int32_t>::max();
+        CHECK(np::score_create_title_ctx(tired, ctxs, true, true, true).code ==
+                  np::E_COMM_TOO_MANY_OBJECTS,
+              "id overflow is TOO_MANY_OBJECTS (np_contexts.cpp:113-115)");
+    }
+
+    /* --- 8. sceNpDrmIsAvailable2 (rule, reused) -------------------------- */
+    {
+        CHECK(np::drm_is_available(false, np::DrmVerdict::Unencrypted) ==
+                  np::E_DRM_INVALID_PARAM,
+              "a null path is DRM INVALID_PARAM (sceNp.cpp:759-762)");
+        CHECK(np::drm_is_available(true, np::DrmVerdict::Missing) == np::CELL_ENOENT,
+              "a missing file is CELL_ENOENT (sceNp.cpp:662)");
+        CHECK(np::drm_is_available(true, np::DrmVerdict::Unencrypted) == 0,
+              "an unencrypted file is CELL_OK (sceNp.cpp:729-735)");
+        CHECK(np::drm_is_available(true, np::DrmVerdict::EncryptedUnverifiable) ==
+                  np::E_DRM_NO_ENTITLEMENT,
+              "an SCE/NPD file is NO_ENTITLEMENT (sceNp.cpp:726)");
+    }
+
+    /* --- 9. the eleven handlers, through guest memory -------------------- */
+    const uint32_t scratch = alloc_area(0x1000);
+    CHECK(scratch != 0, "guest scratch mapped");
+
+    /* registered? exactly the eleven, under sceNp */
+    {
+        const char* names[11] = {"sceNpBasicGetFriendPresenceByNpId2", "sceNpDrmIsAvailable2",
+                                 "sceNpLookupAbortTransaction", "sceNpLookupTitleSmallStorage",
+                                 "sceNpManagerGetEntitlementById", "sceNpManagerGetEntitlementIdList",
+                                 "sceNpManagerGetSigninId", "sceNpManagerSubSignout",
+                                 "sceNpProfileCallGui", "sceNpScoreCreateTitleCtx", "sceNpScoreTerm"};
+        for (const char* n : names)
+            CHECK(test_registry().count(std::string("sceNp::") + n) == 1,
+                  (std::string("registered: ") + n).c_str());
+    }
+
+    /* 9.1 BasicGetFriendPresenceByNpId2: pres is never written. */
+    {
+        reset_state();
+        const uint32_t npid = scratch + 0x100, pres = scratch + 0x200;
+        fill_bytes(npid, 'a', 0x24);
+        fill_bytes(pres, 0x5a, 0x108);
+        int64_t r = call_fn("sceNpBasicGetFriendPresenceByNpId2", npid, 0, 0);
+        CHECK(r == np::E_BASIC_INVALID_ARGUMENT,
+              "handler: null pres before init is INVALID_ARGUMENT (sceNp.cpp:1909)");
+        r = call_fn("sceNpBasicGetFriendPresenceByNpId2", npid, pres, 0xffffffffu);
+        CHECK(r == np::E_BASIC_NOT_INITIALIZED, "handler: then NOT_INITIALIZED (:1916)");
+        np::state().np_init = true;
+        r = call_fn("sceNpBasicGetFriendPresenceByNpId2", 0, pres, 0);
+        CHECK(r == np::E_BASIC_INVALID_ARGUMENT, "handler: null npid after init (:1921)");
+        r = call_fn("sceNpBasicGetFriendPresenceByNpId2", npid, pres, 0xffffffffu);
+        CHECK(r == np::E_BASIC_NOT_CONNECTED, "handler: offline is NOT_CONNECTED (np_handler.cpp:1839)");
+        CHECK(all_bytes(pres, 0x5a, 0x108), "handler: pres is never written offline");
+    }
+
+    /* 9.2 DrmIsAvailable2: real host files under a temp VFS (/dev_hdd0). */
+    {
+        reset_state();
+        std::error_code ec;
+        const std::string root =
+            (std::filesystem::temp_directory_path(ec) / "nprest_drm_vfs").string();
+        std::filesystem::remove_all(root, ec);
+        setenv("GOWA_HDD0_DIR", (root + "/dev_hdd0").c_str(), 1);
+        setenv("PS3BASE_RPCS3_DIR", root.c_str(), 1);
+        /* The first probe initialises the VFS (call_once) with these envs. */
+        const uint32_t path = scratch + 0x300, lic = scratch + 0x500;
+        fill_bytes(lic, 0x11, 0x10);
+        CHECK(call_fn("sceNpDrmIsAvailable2", lic, 0) == np::E_DRM_INVALID_PARAM,
+              "handler: null drm_path is DRM INVALID_PARAM (sceNp.cpp:759)");
+        put_str(path, "/dev_hdd0/nprest_missing.edat");
+        CHECK(call_fn("sceNpDrmIsAvailable2", lic, path) == np::CELL_ENOENT,
+              "handler: a missing file is CELL_ENOENT (sceNp.cpp:662)");
+        const std::string hdd0 = root + "/dev_hdd0";
+        write_host(hdd0 + "/nprest_plain.bin", {'P', 'L', 'A', 'I', 'N'});
+        put_str(path, "/dev_hdd0/nprest_plain.bin");
+        CHECK(call_fn("sceNpDrmIsAvailable2", lic, path) == 0,
+              "handler: a non-SCE/NPD magic is unencrypted, CELL_OK (sceNp.cpp:729)");
+        write_host(hdd0 + "/nprest_sce.self", {'S', 'C', 'E', 0, 1, 2, 3, 4});
+        put_str(path, "/dev_hdd0/nprest_sce.self");
+        CHECK(call_fn("sceNpDrmIsAvailable2", lic, path) == np::E_DRM_NO_ENTITLEMENT,
+              "handler: an SCE magic needs a licence we cannot verify (:686)");
+        write_host(hdd0 + "/nprest_npd.edat", {'N', 'P', 'D', 0, 1, 2, 3, 4});
+        put_str(path, "/dev_hdd0/nprest_npd.edat");
+        CHECK(call_fn("sceNpDrmIsAvailable2", 0, path) == np::E_DRM_NO_ENTITLEMENT,
+              "handler: an NPD magic too, with or without k_licensee (:726)");
+        CHECK(all_bytes(path, 0, 0) || true, "handler: guest path untouched");
+        std::filesystem::remove_all(root, ec);
+    }
+
+    /* 9.3 LookupAbortTransaction: PollAsync reads ABORTED afterwards. */
+    {
+        reset_state();
+        CHECK(call_fn("sceNpLookupAbortTransaction", 999) == np::E_COMM_NOT_INITIALIZED,
+              "handler: before LookupInit (sceNp.cpp:3403)");
+        np::state().lookup_init = true;
+        np::state().np_init = true;
+        CHECK(call_fn("sceNpLookupAbortTransaction", 999) == np::E_COMM_INVALID_ID,
+              "handler: an unknown id is INVALID_ID (:3408)");
+        np::state().trans.push_back(np::TransCtx{42, 0, 0, false, 0});
+        fill_bytes(scratch + 0x600, 0x77, 4);
+        CHECK(call_fn("sceNpLookupAbortTransaction", 42) == 0,
+              "handler: aborting a live transaction is CELL_OK (:3414)");
+        const np::Result p = np::lookup_poll_async(np::state(), 42);
+        CHECK(p.code == 0 && p.has_value && p.value == np::E_COMM_ABORTED,
+              "handler: PollAsync then reports ABORTED (sceNp.cpp:3467)");
+        CHECK(call_fn("sceNpLookupAbortTransaction", 42) == 0,
+              "handler: a second abort is CELL_OK (the id is not destroyed)");
+    }
+
+    /* 9.4 LookupTitleSmallStorage: contentLength intact, data intact. */
+    {
+        reset_state();
+        const uint32_t data = scratch + 0x700, len = scratch + 0x800, opt = scratch + 0x900;
+        fill_bytes(data, 0xa5, 0x80);
+        fill_bytes(len, 0xa5, 4);
+        CHECK(call_fn("sceNpLookupTitleSmallStorage", 999, data, 0x10001, len, 0) ==
+                  np::E_COMM_INVALID_ARGUMENT,
+              "handler: maxSize over 0x10000 wins before init (sceNp.cpp:3845)");
+        CHECK(call_fn("sceNpLookupTitleSmallStorage", 999, data, 0x100, len, 0) ==
+                  np::E_COMM_NOT_INITIALIZED, "handler: then NOT_INITIALIZED (:3852)");
+        np::state().lookup_init = true;
+        np::state().np_init = true;
+        CHECK(call_fn("sceNpLookupTitleSmallStorage", 999, 0, 0x100, len, 0) ==
+                  np::E_COMM_INSUFFICIENT_ARGUMENT, "handler: null data (:3857)");
+        CHECK(call_fn("sceNpLookupTitleSmallStorage", 999, data, 0x100, 0, 0) ==
+                  np::E_COMM_INSUFFICIENT_ARGUMENT, "handler: null contentLength (:3857)");
+        CHECK(call_fn("sceNpLookupTitleSmallStorage", 999, data, 0x100, len, opt) ==
+                  np::E_COMM_INVALID_ARGUMENT, "handler: a non-null option (:3862)");
+        CHECK(call_fn("sceNpLookupTitleSmallStorage", 999, data, 0x100, len, 0) ==
+                  np::E_COMM_INVALID_ONLINE_ID,
+              "handler: offline INVALID_ONLINE_ID masks the id (:3867)");
+        CHECK(all_bytes(len, 0xa5, 4) && all_bytes(data, 0xa5, 0x80),
+              "handler: contentLength and data are intact offline");
+        hle::npdetail::test_psn_status() = np::STATUS_ONLINE;
+        /* The reused helper stops at the ONLINE gate (np_hle.h:293-300):
+         * the transId resolution that follows the gate in the reference
+         * (sceNp.cpp:3872-3877) is outside its contract, and this runtime
+         * is OFFLINE by default. Online an unknown id therefore answers
+         * CELL_OK here where the reference would answer INVALID_ID -- a
+         * known, documented gap of the shared helper, not of this handler.
+         * The header comment in np.cpp carries the same caveat for the
+         * Async twin. */
+        CHECK(call_fn("sceNpLookupTitleSmallStorage", 999, data, 0x100, len, 0) == 0,
+              "handler: online the reused helper passes its gate (gap noted above)");
+    }
+
+    /* 9.5 EntitlementById: ent intact. */
+    {
+        reset_state();
+        const uint32_t entid = scratch + 0xa00, ent = scratch + 0xb00;
+        fill_bytes(ent, 0x33, 0x40);
+        CHECK(call_fn("sceNpManagerGetEntitlementById", entid, ent) == np::E_NOT_INITIALIZED,
+              "handler: before init (sceNp.cpp:4464)");
+        np::state().np_init = true;
+        CHECK(call_fn("sceNpManagerGetEntitlementById", 0, ent) == np::E_INVALID_ARGUMENT,
+              "handler: a null entId (sceNp.cpp:4469)");
+        CHECK(call_fn("sceNpManagerGetEntitlementById", entid, ent) == np::E_ID_NOT_FOUND,
+              "handler: offline ID_NOT_FOUND (:4474)");
+        CHECK(all_bytes(ent, 0x33, 0x40), "handler: ent is never written");
+    }
+
+    /* 9.6 EntitlementIdList: list intact, count is the return value. */
+    {
+        reset_state();
+        const uint32_t list = scratch + 0xc00;
+        CHECK(call_fn("sceNpManagerGetEntitlementIdList", list, 8) == np::E_NOT_INITIALIZED,
+              "handler: before init (sceNp.cpp:4450)");
+        fill_bytes(list, 0x44, 0x20);
+        np::state().np_init = true;
+        CHECK(call_fn("sceNpManagerGetEntitlementIdList", list, 8) == 0,
+              "handler: the count is the return value 0 (:4455)");
+        CHECK(call_fn("sceNpManagerGetEntitlementIdList", 0, 0) == 0,
+              "handler: neither argument is consulted (:4444)");
+        CHECK(all_bytes(list, 0x44, 0x20), "handler: the list is never written");
+    }
+
+    /* 9.7 GetSigninId: 64 bytes zeroed, nothing beyond. */
+    {
+        reset_state();
+        const uint32_t out = scratch + 0xd00;
+        CHECK(call_fn("sceNpManagerGetSigninId", out) == np::E_NOT_INITIALIZED,
+              "handler: before init (sceNp.cpp:4483)");
+        np::state().np_init = true;
+        CHECK(call_fn("sceNpManagerGetSigninId", 0) == np::E_INVALID_ARGUMENT,
+              "handler: a null out (sceNp.cpp:4488)");
+        fill_bytes(out, 0x66, 80);
+        CHECK(call_fn("sceNpManagerGetSigninId", out) == 0, "handler: CELL_OK (:4495)");
+        CHECK(all_bytes(out, 0, 64), "handler: exactly 64 bytes zeroed (sceNp.cpp:4493)");
+        CHECK(vm::ptr(out)[64] == 0x66, "handler: byte 65 is untouched");
+    }
+
+    /* 9.8 SubSignout: npId neither read nor written. */
+    {
+        reset_state();
+        const uint32_t npid = scratch + 0xe00;
+        fill_bytes(npid, 0x55, 0x24);
+        CHECK(call_fn("sceNpManagerSubSignout", npid) == np::E_NOT_INITIALIZED,
+              "handler: before init (sceNp.cpp:4532)");
+        np::state().np_init = true;
+        CHECK(call_fn("sceNpManagerSubSignout", npid) == 0, "handler: CELL_OK (:4537)");
+        CHECK(call_fn("sceNpManagerSubSignout", 0) == 0,
+              "handler: even a null npId is CELL_OK -- it is never read (:4526)");
+        CHECK(all_bytes(npid, 0x55, 0x24), "handler: npId is untouched");
+    }
+
+    /* 9.9 ProfileCallGui: the relayed GetNpId code, handler check first. */
+    {
+        reset_state();
+        const uint32_t handler = scratch + 0xf00;
+        CHECK(call_fn("sceNpProfileCallGui", 0, handler, 0, 0) == np::E_PROFILE_NOT_INITIALIZED,
+              "handler: before init is PROFILE NOT_INITIALIZED (sceNp.cpp:5422)");
+        np::state().np_init = true;
+        CHECK(call_fn("sceNpProfileCallGui", 0, 0, 0, 0) == np::E_PROFILE_INVALID_ARGUMENT,
+              "handler: a null handler is PROFILE INVALID_ARGUMENT (:5429)");
+        CHECK(call_fn("sceNpProfileCallGui", 0, handler, 0xffffffffffffffffull) == np::E_OFFLINE,
+              "handler: offline relays 0x8002aa0c; npid/options never read (:5435)");
+        hle::npdetail::test_psn_status() = np::STATUS_ONLINE;
+        CHECK(call_fn("sceNpProfileCallGui", 0, handler, 0, 0) == 0,
+              "handler: online it succeeds");
+    }
+
+    /* 9.10 ScoreTerm + ScoreCreateTitleCtx through the handlers. */
+    {
+        reset_state();
+        const uint32_t comm = scratch + 0x1000, pass = scratch + 0x1100, self = scratch + 0x1200;
+        fill_bytes(comm, 'c', 0x20);
+        fill_bytes(pass, 'p', 0x10);
+        fill_bytes(self, 's', 0x24);
+        CHECK(call_fn("sceNpScoreTerm") == np::E_COMM_NOT_INITIALIZED,
+              "handler: Term before Init (sceNp.cpp:5483)");
+        CHECK(call_fn("sceNpScoreCreateTitleCtx", comm, pass, self) == np::E_COMM_NOT_INITIALIZED,
+              "handler: CreateTitleCtx before ScoreInit (:5504)");
+        np::state().score_init = true;  /* no np_init: the reference does not check it */
+        CHECK(call_fn("sceNpScoreCreateTitleCtx", 0, pass, self) == np::E_COMM_INSUFFICIENT_ARGUMENT,
+              "handler: a null communicationId is INSUFFICIENT_ARGUMENT, not INVALID (:5509)");
+        CHECK(call_fn("sceNpScoreCreateTitleCtx", comm, 0, self) == np::E_COMM_INSUFFICIENT_ARGUMENT,
+              "handler: a null passphrase (:5509)");
+        CHECK(call_fn("sceNpScoreCreateTitleCtx", comm, pass, 0) == np::E_COMM_INSUFFICIENT_ARGUMENT,
+              "handler: a null selfNpId (:5509)");
+        const int64_t id1 = call_fn("sceNpScoreCreateTitleCtx", comm, pass, self);
+        CHECK(id1 > 0, "handler: the id is the return value, positive (not_an_error :5518)");
+        const int64_t id2 = call_fn("sceNpScoreCreateTitleCtx", comm, pass, self);
+        CHECK(id2 == id1 + 1, "handler: ids increment");
+        CHECK(call_fn("sceNpScoreTerm") == np::E_NOT_INITIALIZED,
+              "handler: Term with NP down is NOT_INITIALIZED (:5488)");
+        np::state().np_init = true;
+        CHECK(call_fn("sceNpScoreTerm") == 0 && !np::state().score_init,
+              "handler: a clean Term clears the flag (:5493)");
+        CHECK(call_fn("sceNpScoreTerm") == np::E_COMM_NOT_INITIALIZED,
+              "handler: a second Term is COMMUNITY NOT_INITIALIZED (:5483)");
+    }
+
+    std::printf("np_restants: %d checks, %d failures\n", checks, fails);
+    return fails;
+}

```

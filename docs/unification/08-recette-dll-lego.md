# Recette LEGO Xbox — construire le DLL UWP depuis `unifie`

Source : `docs/xbox/LEGO-REPRISE.md` et `01-build`/`02-deploy`/`03-test`/`VERSIONS`
du worktree `xbox` du port, plus l'état réel de `unifie` (tip `d26eaab1`,
merge de `lego-xbox` déjà fait). Tout ce qui suit est mesuré, pas supposé.

## 0. État de livraison (à lire en premier)

Recette livrée à l'agent LEGO Xbox le 2026-12-11, sur `unifie` (branche
partagée : c'est là que l'agent la lit, aucune copie dans son arbre).

Ce qui a été **appliqué par l'agent LEGO**, avec sa trace :

```
23:01:25  done: 23 files verified on local.privatelego.unif_0.1.0.0_x64__1ehwyvaek3a2p
23:01:25  verified (2137722553 bytes)   # GAME0.DAT, dernier fichier
          total 7 715 741 873 B
```

c'est-à-dire la partie « partage loose » (§4) : les données sont dans
`LocalState` du paquet LEGO et `GET /api/app/packagemanager/state` répond
`Success: true`, `local.privatelego.unif` restant enregistré pour
`DefaultAccount` **et** `UserMgr0`.

Ce qui reste **de son côté**, non prouvé par cette trace : construire la DLL
avec les `-D` du §1 (`PS3BASE_UWP_PROFILE=lego`, `-DPS3BASE_UWP_TITLE_ID=NPUB31708`,
`-DWGPU_DIR=/workspace/wgpu-hdr`), la déposer dans son partage, relancer, et
ouvrir une capture qui montre l'image. Les trois pièges qui ont coûté une
soirée côté GTA et s'appliquent telle quelle : un AUMID recopié à la main (le
dériver de `PackageRelativeId`), `WGPU_DIR` en cache d'un `-B` réutilisé (la
DLL se construit sans renderer et affiche du noir), et le premier lancement qui
gèle sur la licence (`terminate` + relance une fois).

## 1. Build de la DLL UWP

Dans le bac Linux (jamais sur la VM Windows, jamais sur `noext`). Le lift doit
être en place avant : `$SRC/out-lego/ppu/table.cpp` + `funcs.h`,
`$SRC/out-lego/spu/spu_registry.cpp` + `generated.txt` + les `spu_*.cpp`.

```sh
cd /workspace/rt-lego     # arbre `unifie`, extrait de l'archive traçable
cmake -S . -B build-win -G Ninja \
  -DCMAKE_TOOLCHAIN_FILE=cmake/toolchain-mingw64.cmake \
  -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_C_FLAGS_RELEASE="-O1 -DNDEBUG" -DCMAKE_CXX_FLAGS_RELEASE="-O1 -DNDEBUG" \
  -DPS3BASE_GENERATED_OPT="-O1" -DPS3BASE_SPU_OPT="-O1" \
  -DPS3BASE_BUILD_UWP_DLL=ON \
  -DPS3BASE_GENERATED_DIR=/workspace/rt-lego/out-lego/ppu \
  -DGOWA_SPU_GENERATED_DIR=/workspace/rt-lego/out-lego/spu \
  -DPS3BASE_SPU_NATIVE_GEN_DIR=/workspace/rt-lego/out-lego/spu \
  -DWGPU_DIR=/workspace/wgpu-hdr \
  -DPS3BASE_UWP_PROFILE=lego -DPS3BASE_UWP_TITLE_ID=NPUB31708
cmake --build build-win -j6 --target ps3base_uwp
```

Rôle de chaque option (vérifié dans `CMakeLists.txt` de `unifie`, lignes
1818–1869) :

| option | rôle |
|---|---|
| `PS3BASE_BUILD_UWP_DLL=ON` | crée la cible `ps3base_uwp` (DLL MinGW chargée par `Grove.exe` ; frontière = symbole C `ps3base_uwp_main`, `main` renommé). Sans elle la cible n'existe pas. |
| `PS3BASE_UWP_PROFILE=lego` | compile `runtime/src/game/profile_lego.cpp` (avec `PS3BASE_PROFILE_LEGO=1`) **dans la DLL seulement** ; l'entrée UWP nomme l'image guest `lego`. Un seul profil par paquet : la DLL ne peut pas servir deux jeux. Toute autre valeur → `FATAL_ERROR` CMake. |
| `PS3BASE_UWP_TITLE_ID=NPUB31708` | compilé aussi ; sert à `PS3BASE_PATCH_DIR`/`vfs\dev_hdd0\game\NPUB31708` dans `uwp_entry.cpp`. Le défaut est GTA (`BLES02219`) — ne pas l'hériter. |
| `PS3BASE_GENERATED_DIR` / `GOWA_SPU_GENERATED_DIR` / `PS3BASE_SPU_NATIVE_GEN_DIR` | le lift LEGO (`out-lego/ppu`, `out-lego/spu`). Le lift doit contenir les 51 graines indirectes (`funcs.h` = 67 149 fonctions) et le manifeste SPU (966 blocs) — voir pièges dans `01-build.md`. |
| `WGPU_DIR=/workspace/wgpu-hdr` | doit contenir `include/webgpu/webgpu.h` **et** `lib/libwgpu_native.dll.a` de la même build UWP que `wgpu_native.dll`. Sans l'import library la DLL se construit sans renderer, sans le dire. Lien dynamique obligatoire : l'archive statique tire le std Rust et `ws2_32`/`ntdll`, que le conteneur refuse. |
| `-O1` / `PS3BASE_GENERATED_OPT` / `PS3BASE_SPU_OPT` | niveau du paquet de référence ; `PS3BASE_GENERATED_OPT=-O0`/`PS3BASE_SPU_OPT=-O0` pour un premier boot rapide (2 min au lieu de 5). |

## 2. Empaquetage (`package.sh`)

```sh
export PACK_SRC=/workspace/rt-lego PACK_PROFILE=lego PACK_TITLE_ID=NPUB31708 \
       PACK_EBOOT_MD5=a7be929397c9c76729c7447edc7879f4 PACK_EBOOT_SIZE=29648408 \
       PACK_EBOOT_URL_DIR='%5CLocalState%5CGame' PACK_OUT_PREFIX=avengers \
       PACK_PACKAGE_NAME=local.privatelego.avengers PACK_PUBLISHER='CN=PrivateLego' \
       PACK_WGPU_DIR=/workspace/wgpu-hdr PACK_CONFIGURE=0 PACK_JOBS=6 \
       PACK_CERT=/workspace/avengers.cer PACK_KEY=/workspace/avengers.key \
       MSIX_BIN=/workspace/msixbin
sh /workspace/rt-lego/tools/xbox/package.sh --src /workspace/rt-lego \
    --version 0.1.0.8 \
    --dll-commit <sha du commit unifie> --dll-archive /workspace/runtime-lego.tgz \
    --shell-commit b7d98419 --no-shell-build \
    --base-stage /workspace/stage-lego --out /workspace/out-lego-0.1.0.8
```

Pourquoi `--no-shell-build` est **obligatoire** : la coquille validée à la TV
est celle du paquet GTA 0.8.275 (`Grove.exe`, commit `b7d98419`, md5
`8014db23349261421a3bf6720441d8f1`), reprise telle quelle dans le
`--base-stage`. La reconstruire depuis Linux exigerait `XWIN=/workspace/xwin`
(le SDK Windows via `xwin`) et produirait un binaire d'un autre md5, non validé
à la TV — pour zéro ligne de changement. Sans `--no-shell-build` ni
`--shell-archive`, le script prend `Grove.exe` du base stage mais exige quand
même l'outillage ; avec `--no-shell-build`, le commit shell `b7d98419` est écrit
dans `MANIFEST.txt` et la coquille validée est conservée à l'identique.

Gardes du script (toutes actives) : arbre `dirty` refusé, `PACK_EBOOT_MD5`
GTA refusé pour un profil non-gta (commit `5b314455`), `AppxManifest.xml` du
stage vérifié contre `PACK_PACKAGE_NAME`/`PACK_PUBLISHER`, sujet du certificat
comparé au `Publisher` du manifeste, `MANIFEST.txt` écrit dans le paquet
(`dll_commit`, `dll_md5`, `shell_commit`, `shell_md5`, `profile=lego`,
`title_id=NPUB31708`, `eboot_md5`, `eboot_size`), DLL dont le md5 existe déjà
sous un autre commit refusée. `MSIX_BIN` doit contenir `makemsix` **et**
`libmsix.so`/`libicu*.so.74`. Durées mesurées : incrémental + lien ≈ 30–90 s,
`makemsix` ≈ 3–4 min, paquet signé ≈ 86 Mio.

Le stage de base (`/workspace/stage-lego`) ne contient que ce qui ne vient pas
du build : `AppxManifest.xml` (identité LEGO ci-dessus), `Assets/icon.png`,
`Grove.exe` (0.8.275), `wgpu_native.dll`, les trois DLL MinGW
(`libstdc++-6.dll`, `libgcc_s_seh-1.dll`, `libwinpthread-1.dll`).

## 3. Installation, lancement, capture

Portail : `https://192.168.100.6:11443`, sans authentification, CSRF par
cookie. Règles de sûreté (`02-deploy.md`) : une seule famille à la fois,
**jamais de désinstallation** (elle effacerait `LocalState`), **jamais de
redémarrage console**, pas de suppression récursive par le portail, et
**vérifier l'écran avant d'agir** (`GET /ext/screenshot`) — si Maxime joue, on
s'arrête.

```sh
BASE=https://192.168.100.6:11443
rm -f /tmp/cj /tmp/hdr
# 1) jeton CSRF (cookie posé par ce GET)
curl -sS -k -c /tmp/cj -D /tmp/hdr "$BASE/api/app/packagemanager/packages" -o /dev/null
CSRF=$(sed -n 's/^[Ss]et-[Cc]ookie: CSRF-Token=//p' /tmp/hdr | tr -d '\r' | head -n1)

# 2) certificat (une seule fois ; sujet EXACT = Publisher du manifeste)
curl -sS -k -X POST "$BASE/api/app/packagemanager/certificate" \
  -H "X-CSRF-Token: $CSRF" -H "Cookie: CSRF-Token=$CSRF" -F "file=@avengers.cer"

# 3) paquet : basename dans ?package=, HTTP/1.1, Expect désactivé.
#    L'app doit être ARRÊTÉE, sinon 400 E_ABORT.
curl -sS -k --http1.1 -H 'Expect:' -X POST \
  "$BASE/api/app/packagemanager/package?package=avengers-0.1.0.8-signed.msix" \
  -H "X-CSRF-Token: $CSRF" -H "Cookie: CSRF-Token=$CSRF" \
  -F "file=@avengers-0.1.0.8-signed.msix"        # 202 = accepté, PAS installé

# 4) attendre le verdict (204 juste après un 202 = consigne pas encore créée)
curl -sS -k "$BASE/api/app/packagemanager/state"   # jusqu'à "Success": true

# 5) relire /packages : notre PackageFullName présent, GTA inchangé
curl -sS -k "$BASE/api/app/packagemanager/packages"
```

Une version supérieure remplace la même famille (`local.privatelego.avengers`)
et les données `LocalState` survivent ; `-2147009274` = downgrade refusé
(renuméroter vers le haut) ; `0x80073CF0` = certificat absent ;
`0x8007000B` = Publisher ≠ sujet du certificat.

Lancement (appid = `base64(PackageRelativeId)` lu dans `/packages`, `+ / =`
percent-encodés — c'est ce que `deploy.sh` fait, ne pas « corriger ») :

```sh
RELID=<PackageRelativeId>
APPID=$(printf '%s' "$RELID" | base64 -w0 | sed 's/+/%2B/g;s|/|%2F/g;s/=/%3D/g')
curl -sS -k -X POST "$BASE/api/taskmanager/app?appid=$APPID" \
  -H "X-CSRF-Token: $CSRF" -H "Cookie: CSRF-Token=$CSRF" -d ''   # 200
```

Le **premier lancement crée l'arbre** (`Game\`, `Game\fw\`,
`vfs\dev_hdd0\game\NPUB31708\USRDIR`, `disc\`) — l'API du portail ne crée aucun
dossier. Déposer les fichiers **après** ce premier lancement, puis relancer
(arrêt par PID d'abord si besoin). Dépôt d'un fichier :
`POST /api/filesystem/apps/file?...&path=%5CLocalState%5CGame&filename=EBOOT.elf`
avec `-F 'file=@...;filename=EBOOT.elf'` (mettre le chemin dans `filename`
répond 200 mais n'écrit rien).

Arrêt : **par PID, jamais `/api/control/restart`, jamais de reboot**.
`GET /api/resourcemanager/processes` (`ImageName = Grove.exe`), puis
`DELETE /api/taskmanager/process?pid=<pid>`.

Capture (la preuve visuelle ; `/api/resourcemanager/screenshot` répond 404 sur
cette console) :

```sh
curl -sS -k -o shot.png "$BASE/ext/screenshot"          # PNG 1920x1080
curl -sS -k -o shot.png "$BASE/ext/screenshot?download=true"
```

Captures avant/après chaque étape, décrites (ce qu'on y voit), et toujours
**pendant** que le processus vit (vérifier le PID après) : une capture d'écran
d'accueil de console ne prouve rien.

Lecture du journal (40–50 k lignes en 4 min) :

```sh
PFN=<PackageFullName de /packages>
curl -sS -k -G "$BASE/api/filesystem/apps/file" \
  --data-urlencode knownfolderid=LocalAppData \
  --data-urlencode packagefullname=$PFN \
  --data-urlencode 'path=\\LocalState' \
  --data-urlencode filename=gowa.log -o /tmp/g.log
```

## 4. Identité et contrainte GTA

- **Identité** : la première ligne de `gowa.log` doit être
  `I build: id <commit>-<date>` et correspondre au `MANIFEST.txt` du paquet
  (`dll_commit`, `dll_md5`). Sans cela le test est **invalide**.
  `grove-start.log` doit montrer `shell build b7d98419` + l'identité runtime.
  `package.sh --verify --package-full <PFN> --manifest <MANIFEST.txt>`
  (avec `PACK_PROFILE=lego PACK_EBOOT_URL_DIR=%5CLocalState%5CGame`) refuse un
  test dont l'identité ne correspond pas.
- **GTA** : `local.privategrove.shell_0.8.282.0_x64__6w2t429x7kbpe` reste
  installé et **intouché** — jamais de désinstallation, jamais toucher à son
  `LocalState` (7 047,9 MiB mesurés le 11/12). Les familles sont distinctes :
  l'installation LEGO ne remplace que `local.privatelego.avengers`, et seulement
  vers le haut. Après chaque `/packages`, vérifier que le PFN de GTA est
  inchangé. Aucun redémarrage de console, aucun DELETE récursif (le portail a
  déjà vidé un dossier de GTA ainsi).
- **Données LEGO** : `LocalState` contient déjà les 7,705 Gio
  (`vfs/dev_hdd0/game/NPUB31708/USRDIR` = 23 fichiers : `GAME*.HDR`,
  `GAME*.DAT`, `GAME.DAT`, `PATCH*`, `INSTALL*`). **Ne pas renvoyer** : c'est
  en place et complet. `Game\EBOOT.elf` (md5 `a7be9293…`, 29 648 408 o) et
  `Game\fw\*.elf` (8 modules) y sont aussi.

## 5. Ce qui manque encore dans `unifie`

La fusion de `lego-xbox` dans `unifie` est **déjà faite** : tip `d26eaab1`
(« merge lego-xbox: the entropy guard, the u64 thread id, and a profile per
package », 2026-12-11 19:42). Les 23 commits de la liste de LEGO-REPRISE §1
sont tous ancestraux de `d26eaab1` (vérifié par `git merge-base --is-ancestor`),
y compris les trois « minimum vital » :

- `32a1f300` — `sys_ppu_thread_get_id` écrit un u64 (débloque le SPU group_start) ✅
- `dd8b839a` — le garde de chiffrement ne vise que l'arbre des sauvegardes
  (laisse le jeu lire `GAME*.DAT`) ✅
- `569854f6` — la pipeline wgpu suit le format de la cible liée (corrige la
  panique `IncompatibleColorAttachment { expected: Rgba16Float, actual:
  Bgra8Unorm }` à l'entrée en géométrie) ✅ — **mais toujours NON TESTÉ sur
  console** : c'est la première chose à valider.

Aussi présents via la fusion : les correctifs Windows/UWP
(`9629ead7` stat narrow, `1642fcbe` FIFO thread `CreateThread(32 Mio)`,
`3c2c1753` pas de pthread dans la DLL, `22494b29`/`dcf38444` création de
l'arbre inscriptible), l'outillage (`80c56112`, `5b314455`,
`0fc59cfe`), le profil `lego` (`c15bd4a5`, `ce05918e`), les diagnostics
(`d1031005`, `a31af38c`, `4a2ed4ff`), le contournement audio `616dfc1d`
(`GOWA_AUDIO=0` posé par `uwp_entry.cpp`), et le couple
`3608a9f4`/`901a71c9` (événements DRAWING par flip : annulé, les deux ou
aucun).

**Conflit de fusion à connaître** : LEGO apportait une implémentation
complète de `cellSaveDataListSave2` avec `listSet->newData`
(`f695d8bc`, `783b5cc0`, `2327cff8`) ; la fusion a gardé **la version de
`unifie`**, qui répond `CELL_CANCEL` quand aucune sauvegarde n'existe (le
chemin `newData` n'est pas implémenté, cf. le commentaire de
`list_save_load_op` dans `runtime/src/hle/cellSaveData.cpp`) — les blocs LEGO
contredisaient le test épinglé `tests/listsave2` (commit `885e5b87`).
Conséquence : **New Game sans sauvegarde existante peut encore afficher le
dialogue « The save process failed… »** sur console. À reprendre après le
premier test, en conciliant le test épinglé et le chemin `newData`.

Reste donc, dans l'ordre de valeur (LEGO-REPRISE §4) :

1. **Exécuter `569854f6`** (compilé, jamais lancé) : si le jeu survit à
   l'entrée en géométrie (~229 s), l'écran noir peut se résoudre de lui-même.
2. **Trancher rendu vs présentation avec le bon dump** :
   `PS3BASE_WGPU_READBACK=<n>` + `PS3BASE_FRAME_DIR=<LocalState>\frames`
   lit la vraie cible wgpu (`presenter.cpp`, présent dans `unifie`) ;
   `PS3BASE_WGPU_DUMP=1` + `PS3BASE_WGPU_DIR` écrit `wgpu_<n>.ppm` après
   `present_frame()`. Les `presented_*.ppm` existants sont un faux témoin
   (moyenne 0, max 0 : mémoire vidéo guest jamais réécrite par wgpu).
3. **Coquille : la première frame jamais présentée.** `panel_dx.cpp` de
   `unifie` calcule toujours `is_new = (reads > 1 && hh != prev_hash)` :
   le correctif d'une ligne du REPRISE (`shown == 0 || hh != prev_hash`)
   **n'est pas appliqué**. Si l'image readback est correcte mais la TV noire,
   c'est le suspect suivant (format/résolution de surface, gamma, alpha,
   rectangle de sortie — comparer avec GTA qui présente correctement).
4. **Lenteur** : ≈ 30 img/s au chargement, ≈ 4 img/s vers 210 s
   (`flip 4021 worst 142 ms, >50 ms 26`) ; `m_decodeThread` 15 048 syscalls,
   `m_readThread` 156. Profiler le thread de rendu (`slowframe: present gap`,
   `draw … ms` déjà instrumentés) ; comparer les débits I/O avec
   `PS3BASE_FS_LOG=1` (présent dans `fs.cpp` de `unifie`).
5. **Retirer le contournement `GOWA_AUDIO=0`** une fois le reste stable :
   toute mesure prise avec est confondue (le device n'est jamais ouvert).
6. **Vidéo** : ne pas y consacrer de temps avant que la géométrie réelle
   tienne (aucun appel `cellVdec`/`cellPamf`/`cellSail` visible dans les
   journaux ; le HLE ne gère que MPEG-2 niveau ≤ 3 et un `Open` AVC rend
   `VDEC_ERROR_ARG` silencieusement).
7. **Écran noir : non tranché.** Les pistes 2 et 3 ci-dessus sont les deux
   hypothèses concurrentes (rendu correct / défaut coquille).

Après l'essai : une ligne dans `VERSIONS.md` (version, commits, md5, résultat)
et l'app laissée **arrêtée** (kill par PID), jamais désinstallée.

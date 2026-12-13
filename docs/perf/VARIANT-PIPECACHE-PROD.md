# Variante `pipecache-prod` — pipecache seul, propre (BUILD only, aucun run)

DLL : `//192.168.100.100/xbox-dev/_candidates/gta/pipecache-prod-0658.dll`
(+ `.json` 4831 o), md5 `8ebeba26278f4356a641a6956686ceda`, sha256
`bed3534f27086aa3bbe9a8b2f1197d9f7aaaa8e637a7c6879126c6149e50ecbd`,
63 623 168 o — **relu en flux SMB** (`smbclient get … /dev/stdout`,
md5+taille) après dépôt : conforme bac (`gta-pipecache-prod-0800`
`/workspace/pipecache-prod-0658.dll`, md5 relu dans le bac).
Build-id `pipecache-prod-0658` lu dans la DLL à l'ancre exacte.

Branche `perf/pipecache-prod` depuis `76ae9448` (= `c36ba73b`), tête
`cd22d6a2` (065e28d8 cherry-pick `13279135` pipecache-disk → e1b4c6cc hist
portable → e9b77dc7 delta prod → cd22d6a2 borne stricte + garde scope).
Build bac neuf Harbor `gta-pipecache-prod-0800` (`sbx_5qn7b75waz`, xlarge
r730, Debian 13), toolchain POSIX explicite
(`cmake/toolchain-posix.cmake` md5 `8374f61cf2478746facd2f32c396f67d`,
GCC 14-posix), `RelWithDebInfo -O2`, `PS3BASE_BUILD_ID=pipecache-prod-0658`
(heure de configuration dans le bac), `PS3BASE_EXPORT_GATE=OFF`,
`ninja -j8 ps3base_uwp`, `x86_64-w64-mingw32-strip --strip-all`.
Aucun run, aucune console, aucun serveur HTTP local, aucun fichier >50 Mo
sur `noext` : code par `git push` direct (`dev` + `origin`) puis clone
GitHub dans le bac ; `out-gta` + wgpu-native v29.0.1.1 repris en flux signés
bac-à-bac depuis le bac témoin `gta-spikestack3-0652`
(`wgpu-fc.tgz` md5 `37a346611398e1805b0a4a2e1cd338ec`,
`outgta-fc.tgz` md5 `e040e6496a0ae8c8c547318cf7411622`,
`wgpu_native.dll` md5 `f4c6a94c588d252de085d6107be8c9be`,
`libwgpu_native.dll.a` md5 `a456e069b7f0d9c6aa3efaebd9668c3f` vérifiés).

## Pourquoi cette variante (DELIVERABLE palier (a))

`docs/perf/DELIVERABLE.md` palier (a) : `pipecache` seul, livrable
immédiatement, gain sûr borné (**−1,83 ms/image**, frame max **581→180 ms**,
p99.9 **172→139 ms**, image inchangée). La fiche antérieure
`VARIANT-PIPECACHE-DISK.md` décrit le mécanisme de base
(`pipecache-disk-2350`, md5 `57a253e2…`) : wgpu-native v29 n'expose aucun
`WGPUPipelineCache` exploitable en D3D12 (issue wgpu #8526 ouverte), donc
la seule voie est la nôtre — persister la clé d'état complète + les mots
SPIR-V de chaque pipeline créé, puis les recréer au chargement, avant le
premier draw. **Cette variante-ci est la version prod de ce levier seul** :
aucun `mirror-lite`, aucun `stageu-lite`, aucun spikestack (vérifié par
revue périmètre : diff `76ae9448..cd22d6a2` = 9 fichiers, 0 token
`PS3BASE_MIRROR`/`mirrorlite`/`_STAGEU`/`spikestack` ajouté).

## Delta prod vs `pipecache-disk` (`13279135`) — deux points seulement

1. **Zéro I/O dans `pipeline_for` (thread RSX, pendant le jeu).**
   `13279135` écrivait chaque état dès sa création (tmp + rename, en jeu) :
   la session `pipecache-disk-2350` a lu froid correct mais chaud dégradé
   (178,9 spikes/min). Ici `pipeline_for` appelle seulement
   `pipecache_disk_defer(k)` (accumulation mémoire `g_pc_pending_keys`,
   zéro fichier). L'écriture est faite par `pipecache_disk_flush()` :
   **bornée 4 ms par frontière `pipeplan_tick`** (appelée par
   `rsx_renderer.cpp present()` après `present_frame`, donc toutes les
   ~900 présentations le log compteurs, et le flush à chaque frontière
   tant qu'il reste des pending ; borne testée à **chaque itération** —
   succès, échec ou rien-à-faire — depuis `cd22d6a2`), passe complète à
   `shutdown()` quand il est appelé. Le kill console ne laisse aucun flush
   de clôture : la frontière bornée est la persistance normale
   (`pipecache-nofs` flushait seulement à `shutdown()`, sans appelant en
   UWP — cache vide, `NOFS-TWO-BOOT.md`). La purge reste côté scripts
   avant manche/boot1 seul (`purge_cache()` `xbox-fair-ab-session.sh:1056`,
   `xbox-pixel-campaign.sh:990`, modes `--no-purge`/`PURGE_MODE=first|none`
   documentés, jamais froid contre chaud). `created` ne compte que les
   fichiers réellement écrits par un flush ; `deferred_writes` compte les
   états accumulés ; `flush_ms` = durée de la dernière passe bornée.
   Budget réglable `PS3BASE_PIPE_CACHE_FLUSH_MS` (défaut 4).
2. **Cache versionné `PCD2` scopé build-id + adapter.** Le hash fichier
   devient `FNV-1a(scope || corps)`, scope =
   `PS3BASE_BUILD_ID` + adapter (`vendor/device/description/backendType/
   adapterType/vendorID/deviceID`, capté une fois dans `init()` via
   `wgpuAdapterGetInfo` avant tout accès au dossier ; aucune version
   driver n'existe dans `WGPUAdapterInfo` → `description` + ids = meilleur
   proxy). Magie `PCD2`, version 2, garde complète inchangée (taille de
   clé, hashes programme, hash de clé recalculé sur le scope courant,
   mots SPIR-V non vides et bien formés, EOF exacte). Un cache écrit par
   une autre DLL, un autre GPU ou un autre driver ne peut pas être relu :
   l'index recalcule le hash scopé et compte le mismatch en `missed`
   avec warn nommé « ignored unreadable/obsolete ». Garde `cd22d6a2` :
   si le scope n'a pas été capté (`GetInfo` en échec), le scan est différé
   plutôt que figé sur scope 0.

En-tête et garde sont ceux de `13279135` (fichier par état
`pipecache/key-<hash>.bin` dans LocalState — le CWD UWP est le dossier
inscriptible — écriture atomique tmp + `std::filesystem::rename`, repli
remove/retry ; `std::rename` CRT refuse d'écraser sur Windows). Préchauffage
inchangé : en fin d'`init()` (device + `pipe_layout` prêts, aucun draw en
vol), rejeu `pipeline_for` pour chaque clé persistée, borné
`PS3BASE_PIPE_CACHE_BUDGET_MS` (défaut 20 000 ms ; le reste est créé à la
demande et journalisé « deferred by budget »). Seuls des états déjà
observés sont recréés ; aucun état inventé. Kill-switch
`PS3BASE_PIPE_CACHE_DISK=0` = comportement `76ae9448` pour ce levier
(aucun différé, aucune écriture, aucun préchauffage — revu : `defer`,
`flush`, `tick`, `precreate`, `load_index`, `known`, `note_hit` tous
gardés ; seul résidu sans effet : la ligne de log `pipecache: scope …`).
Compteur étendu sans casser les parseurs existants :
`pipecache: loaded=N created=N missed=N hits=N deferred_writes=N flush_ms=M`
— les quatre champs historiques gardent ordre/noms/espacement en préfixe
(`scripts/xbox-two-boot-session.sh:751-758` regex
`pipecache:\s*[^ ]*\s*loaded=(\d+)` etc. inchangées ; préflight binaire
exige `pipecache: loaded=`).

## Non-effet revendiqué — aucune modification du rendu

Mêmes pipelines, mêmes descripteurs, même ordre de création au
chargement : seul le moment de la persistance change (différé borné au
 lieu de l'écriture immédiate), seul le nom de fichier change (hash
scopé). Le delta prod ne touche `pipeline_for` qu'au bloc de succès
(`save` → `defer`) ; aucune ligne du descripteur ni de la construction de
clé n'est modifiée ; les mots SPIR-V persistés/restaurés sont identiques
(validés magic `0x07230203`, hashes programme, EOF exacte), et le
préchauffage ne recalibre que des états déjà observés. L'image rendue est
donc identique par construction — la preuve pixel reste exigée en session
(`xbox-capture-diff` t0/t30/t60 par bras, `DEVICE_LOST=0`), mais aucun
écart n'est attendu. Réserve d'ordre (perf uniquement) : le préchauffage
itère un snapshot lexicographique des clés, pas l'ordre de première
utilisation ; si le budget coupe, les clés restantes sont créées à la
demande au premier draw — mêmes pipelines, plus tard.

## Histogramme portable (mesure seule, inchangé)

Patch `hist-portable.patch` appliqué proprement sur la base
(`git apply --check` rc=0, md5 `39858d1f2e7fcef83485e030ff64143f`) :
sentinelle `LocalState\sessionframes` seule (`uwp_entry.cpp`), sortie
`session/frames.bin` (`GFRM1`) + `frametimeline.csv` +
`frametimeline-summary.txt`, ligne `sessionframes armed` dans le log de
session (`session.cpp:63`, après `mirror_to()`), env canonique
`GOWA_FRAMES_HIST`. Sans sentinelle, un branchement par hook et aucun
timer démarré : coût nul en mesure normale. C'est l'instrument de lecture
du critère ci-dessous, pas un levier.

## Critère de sortie (session, aucun run dans cette livraison)

Protocole apparié ABBA (`xbox-fair-ab-session.sh --order ABBA`), bras A =
référence `76ae9448` (ou `pipecache-prod` avec
`PS3BASE_PIPE_CACHE_DISK=0`), bras B = `pipecache-prod`. Cache purgé avant
manche/boot1 seul (`purge_cache()` + preuve par listage), jamais de
comparaison froid contre chaud. Fenêtre de marche adaptée (charge-window,
±10 %), lecture `frames.bin` sessionframes.

- **Δgap apparié** (biais pur ABBA poolé, dérive linéaire annulée) :
  attendu ≈ −1,83 ms/image (réf. `pipecache-disk` mesuré) ; crédit si
  l'IC95 du Δ poolé exclut 0 dans le sens du gain. Inter-sessions :
  |Δ| > MDE80 seulement — jamais de niveaux absolus entre sessions
  (`AA-SESSION-PLAN.md`). Invalide si |A1−A2| > 5 pts sur `≥3 vb`.
- **Queue** : max et p99.9 réduits (réf. mesurée max **581→180 ms**,
  p99.9 **172→139 ms**) ; `SLOWCREATE pipeline` absent en marche au 2e
  lancement (cache chaud), présentes au 1er lancement à froid (attendu).
- **Garde-fou `% ≥4 vb`** : IC95 du Δ `≥4 vb` incluant 0 sans dégradation
  significative (le levier n'a pas vocation à déplacer la médiane, il
  coupe la queue — une dégradation `≥4 vb` serait un signal d'alerte,
  pas un simple non-gain).
- **Mécanisme** : boot2 `pipecache: loaded>0`, `hits>0` en marche,
  `created` plat dès le menu au 2e lancement ; boot1 froid `loaded=0`.
  Contre-épreuve sans rebuild : `PS3BASE_PIPE_CACHE_DISK=0` ramène au
  comportement de base pour ce levier.
- **Pixel** : `xbox-capture-diff` identique par bras, `DEVICE_LOST=0`.
  Double vert `xbox-jalon-check.sh` exigé avant toute livraison joueur
  (`DELIVERABLE.md`).

## Note de livraison immédiate (palier (a))

Si Maxime veut un gain sûr immédiat sans attendre le jalon complet :
cette DLL est le palier (a) de `DELIVERABLE.md` — pipecache seul, image
inchangée, aucun autre levier embarqué. Le gain joueur attendu est
borné aux pics extrêmes (max 581→180 ms affichés, −1,83 ms/image moyen) ;
il ne franchit pas le jalon à lui seul (cible ≤5 % d'images ≥3 vb), mais
il est livrable tel quel après double vert, et le kill-switch
`PS3BASE_PIPE_CACHE_DISK=0` permet un rollback sans rebuild. Ne pas la
confondre avec `spikestack3-0554` (pile complète, autre build-id, autre
critère) ni avec `pipecache-disk-2350` (format PCD1, écritures en jeu :
dégradation chaude mesurée 178,9 spikes/min — supersédée par ce delta).

## Artefact et préflight

**VERDICT OK** (`dll-preflight.py --profile gta`, rc=0, dans le bac) :
12 DLL importées == référence `gta`, `KERNEL32=77`, `WINMM=1`,
`wgpu_native=51`, `libwinpthread-1=11`, exports 6/6 (`ps3base_uwp_main`
présent), delta PE = 0, build-id `pipecache-prod-0658` lu à l'ancre
exacte, ABI posix ; `.comment` `13-win32` résiduel toléré + `14-posix`
présent. Chaînes binaires (`strings -a`, relues après dépôt en flux,
md5 bac = md5 NAS = `8ebeba26278f4356a641a6956686ceda`) :
`pipecache:` x14, `PS3BASE_PIPE_CACHE_DISK` x3, `pipecache: loaded=` x1,
`sessionframes` x2, `GOWA_FRAMES_HIST` x3, `sessionframes armed` x2,
`pipecache-prod-0658` x1.
Dépôt NAS : `smbclient put` dans le bac vers
`//192.168.100.100/xbox-dev/_candidates/gta/pipecache-prod-0658.dll/.json`
(auth `-A` xbox-smb-rw, 56 o, mode 600, supprimée après usage) ;
md5+taille relus en flux SMB depuis le partage = bac
(`8ebeba26…`, 63 623 168 o). Aucun fichier >50 Mo sur `noext`, aucun
serveur HTTP local, aucun run.

## Champs à extraire en session

```
pipecache: loaded=%llu created=%llu missed=%llu hits=%llu deferred_writes=%llu flush_ms=%.1f
pipecache: %zu keys on disk (%zu unreadable ignored)
pipecache: scope build=%s adapter=%s/%s backend=%u type=%u vid=0x%x did=0x%x
pipecache: flush %llu pending keys in %.1f ms (%zu still pending)
sessionframes armed (dans session/ps3base.log)
ps3base.log build id pipecache-prod-0658
session/frames.bin (GFRM1), session/frametimeline.csv, session/frametimeline-summary.txt
```

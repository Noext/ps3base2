# cellHttp / cellSsl / cellHttps : ecrire des handlers, ou passer en LLE ?

> **Mis a jour le 2026-12-11** : la recommandation est appliquee. `libnet`,
> `librtc`, `libssl` et `libhttp` sont dechiffres, declares dans
> `files.firmware` et charges par les ports ; `cellHttp` (20/20), `cellSsl`
> (3/3) et `cellHttpUtil` (1/1) repondent en LLE. Les phrases « `r3 = 0` est
> exactement `CELL_OK` aujourd'hui » et « `CreateClient` doit ecrire
> `*clientId` » decrivent l'etat d'avant les lifts.
> Source : `ports/ps3-port-*/Game/fw/`, `console-map.json`.

Lecture seule. Aucun build, aucun lancement, aucune donnee de jeu lue. Les
chiffres ci-dessous sont mesures sur les PRX deja dechiffres de cette machine
(`fw/4.91/`), avec `tools/inventory.py`, et sur des journaux de run deja
presents (`gowa.log`, Minecraft BLES01976). Les chemins cites sans prefixe sont
ceux du runtime ; ceux du port sont marques `ports/`.

## Reponse

**LLE, et pas HLE — pour une raison qui n'est pas une preference
d'architecture : la moitie de la surface est un OpenSSL complet, et il est deja
la, dechiffre, avec ses 114 exports dont chacun pointe sur du code valide.**
`libhttp.prx` importe 72 fonctions `cellSsl` (`SSL_*`, `BIO_*`, `SSLCERT_*`,
`ERR_*`, `EVP_*`, `R_time_*`). Les ecrire en HLE, c'est reimplementer OpenSSL
sur l'ABI invite, avec des dispositions de structures qu'aucun des 28 refs ne
fournit. Elles existent dans le firmware. On les charge.

Le corollaire est que `cellHttp` lui-meme n'est pas le probleme : le transport
est dans `libhttp.prx`, et RPCS3 le sait deja (`flag 0` = LLE). Son HLE
`cellHttp` a 123 exports en `todo` + `CELL_OK` parce qu'il ne sert jamais :
c'est du code mort sur le chemin nominal.

## 1. Les PRX existent, sont dechiffres, et sont liftables

`refs/rpcs3/rpcs3/Emu/Cell/lv2/sys_prx.cpp` (`g_prx_list`, `<nom, forcer_hle>`) :

| ligne | entree | flag | sens |
|---|---|---|---|
| :80 | `libhttp.sprx` | **0** | LLE : dechiffre et charge depuis `/dev_flash` |
| :100 | `libnet.sprx` | **0** | LLE |
| :106 | `librtc.sprx` | 1 | HLE `cellRtc` chez RPCS3 |
| :116 | `libssl.sprx` | **0** | LLE |
| :101 | `libnetctl.sprx` | 1 | HLE `cellNetCtl` |

`prx-lle.json` le reprend, et dit pourquoi : `libhttp` — « cellHttp HLE est la
couche API, le transport est dans le PRX » ; `libssl` — « TLS du firmware » ;
`libnet` — « aucune implementation HLE de libnet, les syscalls passent par
sys_net ».

**Ce que la machine a deja.** `fw/4.91/` contient les quatre, dechiffres
(`file` : `ELF 64-bit MSB ... PowerPC`, alors que le `.sprx` voisin est
`data`) :

| fichier | taille | texte | exports nommes | OPD -> code dans le texte |
|---|---|---|---|---|
| `libhttp.prx` | 295 824 B | 237 880 B | **201** (`cellHttp` 181 + `cellHttpUtil` 20) | **201/201**, 0 hors texte |
| `libssl.prx` | 479 560 B | 347 736 B | **114** (`cellSsl`) | **114/114**, 0 hors texte |
| `libnet.prx` | 172 976 B | 135 112 B | **100** (`sys_net`) | **100/100** |
| `librtc.prx` | 21 696 B | 17 552 B | **40** (`cellRtc`) | **40/40** |

Le controle ci-dessus est exactement celui que le gate d'export applique
(`CMakeLists.txt:204-243`) : chaque descripteur exporte doit pointer sur du
code a l'interieur du texte de sa propre image. **Zero mauvais sur les quatre.**
`libgcm_sys` (102/102), deja lifte, sert de temoin dans la meme passe.

La forme ELF est identique a celle des modules deja traites : 3 en-tetes de
programme (`2 x LOAD` + `LOPROC+0xa4`), `p_vaddr` a 0. C'est la meme chaine que
les 8 — `layout_for.py` calcule la base, `prx_relocate.py` applique les
relocations, `codegen.py` lifte. Aucun cas nouveau.

**Antecedent deja valide, mesure dans l'arbre RDR.** `out-rdr/ppu/table.cpp` :

```
exports[] : sys_net 100   cellRtc 40   cellHttp 0   cellSsl 0
imports[] : sys_net 28    cellRtc 2    cellHttp 6   cellSsl 3
```

`libnet` et `librtc` **sont deja liftes et verifies** dans cet arbre (100/100 et
40/40 exports, gate passe). `libhttp` et `libssl` n'y ont jamais ete liftes :
ce sont les deux seuls du lot. `recomp/lle_modules.txt` liste du reste
`libnet.prx` et `librtc.prx` sans `libhttp` ni `libssl`.

Taille relative, pour situer l'effort : `libgcm_sys` = 46 896 B de texte.
`libhttp` = **5,1x**, `libssl` = **7,4x**. Le gate compte aujourd'hui **750**
exports pour les 8 modules de `ports/ps3-port-rc2/lift/ppu/table.cpp` (mesure) ;
`libhttp` + `libssl` y ajoutent **+315**, soit **1 065** ; les quatre modules du
lot en ajoutent **+455**, soit **1 205**.

## 2. Ce que nos jeux importent, et ce qui se passe aujourd'hui

`console-map.json` (union des tables d'imports) :

| jeu | `cellHttp` | `cellSsl` | `cellHttpUtil` | nature |
|---|---|---|---|---|
| rc2 | 2 | 3 | 0 | Init/End + chargement des certificats |
| ssx | 6 | 3 | 0 | idem + cookies |
| lego | **20** | 3 | 1 | **pile cliente complete** |
| gta | 0 | 0 | 0 | n'importe rien |

`gta` n'importe rien : c'est bien **3 jeux sur 4**. Detail exact :

- **rc2** : `cellHttpInit`, `cellHttpsInit`, `cellSslCertificateLoader`,
  `cellSslInit`, `cellSslEnd`.
- **ssx** : les 5 ci-dessus + `cellHttpInitCookie`, `cellHttpEndCookie`,
  `cellHttpEnd`, `cellHttpsEnd`. Toujours **aucune requete**.
- **lego** : les 6 du boot + `CreateClient`, `DestroyClient`,
  `CreateTransaction`, `DestroyTransaction`, `SendRequest`, `RecvResponse`,
  `ResponseGetStatusCode`, `ResponseGetContentLength`, `ResponseGetHeader`,
  `RequestAddHeader`, `RequestSetContentLength`, `ClientSetSslCallback`,
  `ClientSetAutoRedirect`, `ClientSetVersion`, `ParseUri`.

**Ce qui se passe aujourd'hui : `r3 = 0`, loggue une fois.** Aucun handler
n'existe — `rg 'cellHttp|cellSsl|cellHttps' runtime/src` rend **0 correspondance
sur 238 fichiers**. L'import tombe donc sur le defaut du runtime
(`ppu_runtime.cpp:941-945`) : `LOG_WARN "unimplemented <mod>::<nom>"`, puis
`ctx.gpr[3] = 0`. **`r3 = 0`, c'est `CELL_OK`.** Ce n'est pas un refus.

Ce que ca donne en vrai (`gowa.log`, Minecraft BLES01976, a 5,165 s) :

```
cellNetCtl: Init() -> 0x00000000
import: unimplemented cellHttp::cellHttpInit        (0x250c386c) r3=0x43e0f2e0 r4=0x8000
import: unimplemented cellHttp::cellHttpInitCookie  (0x9638f766) r3=0x43e172f0 r4=0x40000
import: unimplemented cellSsl::cellSslInit          (0xfb02c9d2) r3=0x43e57300 r4=0x40000
import: unimplemented cellSsl::cellSslCertificateLoader (0x571afaca) ...
import: unimplemented cellHttp::cellHttpsInit       (0x522180bc) r3=0x1 r4=0x43720c40
import: unimplemented cellHttp::cellHttpCreateClient(0x4e4ee53a) r3=0xcc1d08 r4=0x0
```

(les `r3=` affiches sont les **arguments**, pas le retour.)

Le thread continue, le jeu charge ses options, ouvre ses ressources et tourne
**3 601 frame flips sur 89,99 s** jusqu'a une fermeture de fenetre normale. Le
boot ne bloque pas, et ce jeu n'appelle plus jamais `cellHttp` ensuite (6
occurrences dans 19 533 lignes). C'est la preuve que `r3 = 0` suffit a passer
un boot hors ligne — et c'est aussi la mesure exacte du danger :

> `cellHttpCreateClient` a rendu `0` **sans ecrire `*clientId`**. `r3=0xcc1d08`
> est le pointeur que l'appelant a passe. Le jeu detient donc un handle non
> initialise. Ici il ne l'a jamais utilise (`SendRequest` n'est jamais appele),
> donc rien n'a casse. Un titre qui l'utilise lit une valeur de pile et
> l'envoie a des fonctions qui, elles aussi, rendront `0` sans rien faire.

C'est le faux succes que `AGENTS.md` interdit, produit par le defaut du
runtime et non par un handler. Pour rc2 et ssx il est inoffensif (Init/End
seulement). Pour lego il ne l'est pas : `SendRequest` rendrait `0` = « envoye »,
`RecvResponse` rendrait `0` = « recu », et le jeu attendrait une reponse qui
n'existe pas.

**Point qui change tout pour le LLE** : ces modules sont **deja demandes au
chargeur**, par chemin, au boot (`gowa.log`) :

```
:58  prx: load '/dev_flash/sys/external/libnet.sprx'  -> (HLE, start 0x00000000)
:66  prx: load '/dev_flash/sys/external/libhttp.sprx' -> (HLE, start 0x00000000)
:68  prx: load '/dev_flash/sys/external/libssl.sprx'  -> (HLE, start 0x00000000)
:50  prx: load '/dev_flash/sys/external/librtc.sprx'  -> (HLE, start 0x00000000)
```

`(HLE, start 0)` est le PRX factice `image = -1` : le chargeur a trouve la
demande, n'a pas trouve d'image, et n'a pas echoue. **Le titre demande deja le
bon module, dans le bon ordre.** Il suffit que l'image existe dans la table
pour que la meme ligne devienne `(LLE, start 0x...)`.

## 3. Si LLE : la ligne, le fichier, les dependances

**La ligne.** `port.json`, champ `files.firmware` (`tools/port.py:87`,
`firmware()` ; le manifeste est derive par `images()`, `:111-132`) :

```json
"firmware": ["liblv2", "libsysmodule", "libsre", "libgcm_sys", "libfs",
             "libvdec", "libsmvd2", "libspurs_jq",
             "libnet", "librtc", "libssl", "libhttp"]
```

Rien d'autre a editer : la base est calculee, la relocation et le lift suivent,
et le run ne demande aucune declaration puisque le titre demande deja le module
par chemin.

**Le fichier que le joueur fournit.** `Game/fw/libnet.elf`, `librtc.elf`,
`libssl.elf`, `libhttp.elf` — le module **dechiffre de son propre dump**, en
ELF clair, exactement comme les 8 autres. `tools/lift.sh:41` refuse de demarrer
et nomme le fichier manquant. La recette est deja ecrite et les quatre modules
deja dechiffres sur cette machine : `docs/FIRMWARE.md` §6 les liste
nominativement (`libnet`, `libhttp`, `libssl`, `librtc`) parmi les 32 modules
sortis du PUP.

**Les dependances, mesurees sur les PRX eux-memes :**

| image | importe | de qui |
|---|---|---|
| `libhttp` | `cellSsl` **72** | `SSL_*`, `BIO_*`, `SSLCERT_*`, `ERR_*`, `EVP_*`, `R_time_*` → `libssl` |
| | `sys_net` **20** | `socket`, `connect`, `send`, `recv`, `setsockopt`, `_sys_net_errno_loc`, ... → `libnet` |
| | `cellRtc` **5** | `cellRtcFormatRfc2822`, `...FormatRfc3339LocalTime`, `...GetCurrentTick`, `...ParseDateTime`, `...TickAddSeconds` → `librtc` |
| | `sys_fs` 13 | `cellFs*` → nos syscalls / `libfs` |
| | `sysPrxForUser` 24 | `liblv2` (deja LLE) |
| `libssl` | `sys_net` 4, `sys_fs` 5, `cellRtc` 2, `sysPrxForUser` 24 | idem |
| `libnet` | `sysPrxForUser` 19, **0 autre** | auto-suffisant |
| `librtc` | **0 import** | auto-suffisant |

Donc **non, `libssl` n'est pas optionnel** : c'est 72 des imports de `libhttp`,
toute la couche TLS. Et **oui, `libnet` est requis** : sans lui les 20 imports
`sys_net` de `libhttp` tombent sur `r3 = 0`, c'est-a-dire un descripteur de
socket invente. C'est le meme trou que `sysnet-resolution.md` documente deja
(`socket` rend `r3 = 0` sans qu'aucune socket existe).

Note sur `cellRtc` : notre HLE (`runtime/src/hle/cellRtc.cpp`, 5 `HLE_FUNC`)
couvre `GetCurrentClock*`, `GetCurrentTick`, `SetTick`, `GetDayOfWeek`. Sur les
5 fonctions dont `libhttp` a besoin, **une seule** (`GetCurrentTick`) est
couverte ; `FormatRfc2822`, `FormatRfc3339LocalTime`, `ParseDateTime` et
`TickAddSeconds` ne le sont pas. `librtc.prx` les a (40 exports, 0 import) :
c'est 5 lignes de lift contre 4 handlers a deviner.

Ici on s'ecarte volontairement de RPCS3, qui force `librtc` en HLE
(`sys_prx.cpp:106`, flag 1). La raison est mesuree : `librtc.prx` a **0 import**
et 40 exports a 40/40 valides, il est deja lifte dans l'arbre RDR, et il ferme
les 5 imports `cellRtc` de `libhttp` aussi surement qu'un handler. Ce n'est pas
un oubli de lecture du flag.

**Et la chaine ferme, NID par NID.** Verification de chaque import de `libhttp`
contre les exports des trois images, sur les PRX eux-memes :

| importe | demande | servi | manquant |
|---|---|---|---|
| `cellSsl` (depuis `libssl.prx`) | 72 | **72** | aucun |
| `sys_net` (depuis `libnet.prx`) | 20 | **20** | aucun |
| `cellRtc` (depuis `librtc.prx`) | 5 | **5** | aucun |
| `sys_fs`, `sysPrxForUser` | 13 + 24 | syscalls / `liblv2` | — |

Idem pour `libssl` lui-meme : `cellRtc` 2/2, `sys_net` 4/4. **Il ne manque
aucun NID** : les quatre images forment une cloture d'imports fermee au-dessus
de `sys_fs` et de `liblv2`, tous deux deja en place. C'est ce qui distingue ce
lot du cas `libvdec`, ou 91 imports ne se resolvaient nulle part.

**Un fichier hors PRX, en plus.** `cellSslCertificateLoader` lit
`/dev_flash/data/cert/CA%02d.cer` (`refs/.../Modules/cellSsl.cpp:78-110`), et
`/dev_flash` est mappe depuis `GOWA_FLASH_DIR` (`runtime/src/vfs.cpp:89,106`).
`fw/4.91/` ne contient **aucun** certificat. Le joueur doit donc avoir un dump
`dev_flash` avec `data/cert/`, sans quoi le chargement echoue — proprement, avec
son nom, ce qui est le comportement voulu.

**Le cout de passage, chiffre.** +315 exports a satisfaire par le gate
(`PS3BASE_EXPORT_GATE`, `CMakeLists.txt:204-243`) : 201 pour `libhttp`, 114 pour
`libssl`, a comparer aux **750** que le port rc2 passe deja (mesure sur
`ports/ps3-port-rc2/lift/ppu/table.cpp`). Le gate est un vrai controle, pas une
formalite — c'est lui qui a attrape le cas `cellFiber` « 47/47 servis » avec un
lift incomplet.

**Ordre de bascule, chacun testable seul et monotone :**

1. `libnet` puis `librtc` — deja liftes et verifies ailleurs (100/100, 40/40).
   Effet : les imports `sys_net`/`cellRtc` de nos titres passent de `r3 = 0` a
   du code firmware.
2. `libssl` — 114 exports, aucune dependance non deja presente. Effet : `cellSsl`
   est servi pour de vrai (init, certificats).
3. `libhttp` — en dernier, parce qu'il consomme les trois precedents.

`libhttp` seul serait une erreur : ses 72 imports `cellSsl` rendraient `0` et
son transport appellerait des pointeurs invalides.

## 4. Si HLE : les appels du boot, et ce qu'ils devraient repondre

La surface de boot hors ligne, relevee sur les 4 titres (`console-map.json`) et
sur `gowa.log`, est de **5 a 6 appels** selon le titre :

| appel | ce que fait la console | ce qu'il devrait repondre |
|---|---|---|
| `cellHttpInit(pool, size)` | cree le gestionnaire dans le pool | `CELL_OK` + etat cree |
| `cellHttpInitCookie()` | cree le pot de cookies | `CELL_OK` + etat cree |
| `cellHttpsInit()` | idem pour HTTPS | `CELL_OK` |
| `cellSslInit(pool, size)` | cree le contexte SSL | `CELL_OK` + etat cree |
| `cellSslCertificateLoader(...)` | charge `CA*.cer` | `CELL_OK` **apres** chargement, erreur nommee sinon |
| `cellHttpCreateClient(pool, &id)` | ecrit `*id` | `CELL_OK` **et ecrit `*id`**, ou une erreur explicite |

Les cinq premiers sont ceux de rc2 et ssx (et de Minecraft). Le sixieme est le
premier appel de la pile cliente, et seuls lego et Minecraft le font ; c'est
precisement celui qui casse aujourd'hui.

Puis, a la sortie : `cellHttpEnd`, `cellHttpEndCookie`, `cellSslEnd`,
`cellHttpsEnd`.

**Le point qui compte : `CELL_OK` est deja rendu aujourd'hui.** `r3 = 0` est
exactement `CELL_OK`, et la mesure (`gowa.log`, 3 601 flips) montre que le boot
ne bloque pas. Il n'y a donc rien a « debloquer » cote code de retour. Ce qui
manque est **l'etat** : `cellHttpCreateClient` doit ecrire `*clientId`, et
`cellSslCertificateLoader` doit avoir charge quelque chose. Rendre `0` sans
ecrire est precisement le faux succes que le projet s'interdit.

Un HLE honnete serait donc : les `Init` et les `End` rendent `CELL_OK` **et
creent (respectivement liberent) l'etat**, et les fonctions d'allocation
(`CreateClient`, `CreateTransaction`) rendent une erreur explicite nommee tant
que le client n'existe pas, plutot qu'un `0` avec un handle non ecrit.
Celles-la, lego et Minecraft appellent ; rc2 et ssx non.

Mais un HLE complet ne s'arrete pas la : `cellSsl` a 84 exports
`UNIMPLEMENTED_FUNC` chez RPCS3 (`SSL_*`, `BIO_*`, `BER_*`, `EVP_*`,
`ERR_*`, `R_time_*`) et 12 `cellSslCertGet*` qui rendent `CELL_OK` sans ecrire
un octet. Les ecrire, c'est reimplementer OpenSSL sur l'ABI invite sans aucune
disposition de structure dans les refs. **C'est ce qui disqualifie le HLE**, pas
le nombre de handlers.

## 5. Recommandation

1. **LLE.** `libnet`, `librtc`, `libssl`, `libhttp` : quatre lignes dans
   `files.firmware`, quatre `.elf` dechiffres par le joueur, aucun handler a
   ecrire. Le titre demande deja ces modules par chemin au boot (`gowa.log:50,
   58, 66, 68`) : la ligne suffit a faire passer `(HLE, start 0)` en `(LLE,
   start 0x...)`.
2. **Pas de HLE `cellSsl`, jamais** : 72 des imports de `libhttp` sont OpenSSL
   (`SSL_*`, `BIO_*`, `SSLCERT_*`), et les 114 exports firmware sont tous
   valides. Un handler ne peut que deviner des dispositions de structures —
   exactement ce que `AGENTS.md` a paye trois fois.
3. **Ordre `libnet` -> `librtc` -> `libssl` -> `libhttp`**, chacun testable
   seul. Les deux premiers sont deja liftes et verifies dans l'arbre RDR
   (100/100 et 40/40 exports) : c'est un antecedent, pas une projection.
4. **En attendant le lift**, corriger le seul vrai danger : `cellHttpCreateClient`
   doit ecrire `*clientId` ou rendre une erreur nommee. `r3 = 0` avec un handle
   non ecrit est un faux succes ; rc2 et ssx n'en souffrent pas, lego si.
5. **Garder `CELL_OK` pour les `Init/End`** : c'est ce que rend la console,
   c'est deja le comportement mesure, et c'est prouve non bloquant.

**Risque.** Le LLE achete la **correction**, pas le jeu en ligne : sous
`libnet`, `socket`/`connect`/`send`/`recv` appellent les syscalls lv2 700-716,
declares non implementes (`syscall_table.h:375-391`, seuls 722 et 725 ont un
corps). Un titre hors ligne n'ira pas jusque-la ; lego obtiendra une erreur
honnete et localisee au lieu d'un blocage — ce qui est le progres attendu. Le
second risque est le cout : `libssl` est 7,4x le texte de `libgcm_sys` et +315
exports passent au gate d'un coup, donc un lift plus long et une surface
d'echec plus large, dans du code firmware que ce projet n'a jamais execute. Le
remede est l'ordre ci-dessus : `libssl` seul est un increment borne, et le gate
refuse la configuration avant tout build si un export n'a pas sa fonction.

## Annexe : ce qui a produit ces chiffres

```
rg -n 'http|ssl|libnet' refs/rpcs3/rpcs3/Emu/Cell/lv2/sys_prx.cpp
file fw/4.91/{libhttp,libssl,libnet}.prx
python3 tools/lle_inventory.py --table out-gta/ppu/table.cpp --fw fw/4.91 \
        cellHttp cellHttps cellSsl cellHttpUtil
# exports/imports par image, et OPD -> code dans le texte :
python3 - <<'PY'   # tools/inventory.py : Elf, prx_param, exports, imports
...                # cf. section 1 pour les resultats
PY
rg -n 'cellHttp|cellSsl|cellHttps' runtime/src        # 0 sur 238 fichiers
sed -n '941,945p' runtime/src/ppu_runtime.cpp        # unimplemented -> r3 = 0
rg -n 'cellHttp|cellSsl' gowa.log                    # 6 appels, 5,165 s
rg -n 'prx: load' gowa.log                           # libnet:58 http:66 ssl:68
grep -c '"sys_net"' out-rdr/ppu/table.cpp            # exports[] : 100
```

Reserve honnete : `libhttp` et `libssl` n'ont **jamais** ete liftes ici. Les
chiffres de la section 1 prouvent que le lift est *possible* (descripteurs
valides, forme ELF connue), pas qu'il reussit : c'est le gate a la
configuration qui tranchera, et il refusera franchement plutot que de produire
un appel muet.

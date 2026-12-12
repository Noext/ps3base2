# Xbox — valider `PS3BASE_WGPU_CHUNK_DRAWS=150` (session console, sans exécution ici)

**Statut : protocole prêt, non exécuté.** Ce document et
`scripts/xbox-chunk150-session.sh` sont préparés sans contact avec la console
ni le SMB. La session réelle exige l'accord explicite du superviseur et le
verrou console libre. Modèle : `xbox-chunk150-session.sh` lui-même et
`/root/Dev/ps3/xbox-proof/scripts/xbox-bindlayout-transfer.sh` (session sonde
du 12/12, restaurations prouvées).

### Provenance (vérifiée en lecture seule le 12/12)

| objet | valeur vérifiée |
|---|---|
| `c36ba73b` | = `76ae9448` (« base qui marche ») ; ancêtre de `perf/base76` (`0db9c388`) |
| `uwp_entry.cpp` | **identique** entre `perf/base76` et `c36ba73b` : `git diff` vide, md5 `93107cdba377ecd6b763b7c62d872120` des deux côtés (`runtime/src/platform/uwp_entry.cpp`) |
| conséquence | le build de la DLL candidate, bâti sur `perf/base76`, est identique à la référence **hors** le bloc sentinelle `chunk150` de §2 — le seul écart imputable au chunk reste ce bloc |

### Règle de transfert — plus aucun dépôt intermédiaire sur noext

- bac → bac : liens signés + `sandbox_fetch` (jamais de dépôt dans `/tmp`)
- bac → VM Windows : lien + `curl.exe` sur la VM
- bac → partage Xbox : `curl -fsL <lien> | smbclient -A /root/.xbox-smb //192.168.100.100/xbox-dev -D gta-unif -c "put /dev/stdin ps3base_uwp.dll"`, puis md5 relu par `smbclient -Tc - | tar -xOf - | md5sum` (aucune copie locale)
- aucun fichier > 50 Mo dans `/tmp` ; artefacts dans `/root/Dev/ps3/artifacts`
- modèle de référence : `/root/Dev/ps3/xbox-proof/scripts/xbox-bindlayout-transfer.sh`

Question : le chunk 150, meilleur sur rejeu D3D12 (−7 à −8 % `stage_draw`,
recalcul `CHUNK-VERIFY.md` `03984f89` ; `CHUNK-D3D12.md` corrigé en ce sens),
tient-il sur Xbox réelle (D3D12 nu, même DLL de référence) ?

## 1. Constantes (reprises telles quelles)

| objet | valeur |
|---|---|
| verrou | `/root/Dev/ps3/console.lock` (`flock -n`, fd 9, ligne `agent ISO pid=…`, contrôle d'inode) |
| portail | `https://192.168.100.6:11443` (CSRF cookie + en-tête) |
| paquet | `local.privategrove.unif_0.1.0.0_x64__6w2t429x7kbpe`, AUMID `local.privategrove.unif_6w2t429x7kbpe!App` |
| partage | `//192.168.100.100/xbox-dev`, dossier `gta-unif`, DLL `ps3base_uwp.dll` |
| auth SMB | fichier `/root/.xbox-smb` passé directement à `smbclient -A` (jamais affiché) ; aucun fichier temporaire créé |
| référence | `/root/Dev/ps3/artifacts/xbox/c36ba73b-ref.dll`, md5 `c36ba73beeb2ce327c031a3249c4a6ff`, 69 076 418 o |
| nav / marche | `loop… cross@` jusqu'à `draws > 1 000 000` ET `flips > 2 000` ; marche `ly-@0.20:62`, 60 s (`t0/t30/t60`) |
| budget | 1 200 s bout en bout, garde 240 s pour la restauration |

Interdits (inchangés) : `local.privatelego.*`, `local.privategrove.shell`
(étalon 0.8.282.0, aucun lancement). N'arrêter que le PFN `unif` ci-dessus ;
refuser si un `Grove.exe` d'un autre paquet tourne.

## 2. La DLL chunk150 (à construire dans la session de build, pas ici)

Base : l'arbre exact de `c36ba73b` — `76ae9448` (« base qui marche ») ou,
contexte `04734e67` du fil perf-draws, même `uwp_entry.cpp` (diff vide
vérifié le 12/12). **Un seul écart** par rapport à la référence : la
sentinelle `LocalState\chunk150`. Aucun autre fichier touché ; le seul
binaire différent est donc imputable au chunk.

### Patch minimal — `runtime/src/platform/uwp_entry.cpp`

Dans `ps3base_uwp_main`, juste après le bloc `probe_gpu`
(lignes 476-486 : `CreateFileW(L"%ls\\probe_gpu")` →
`SetEnvironmentVariableW(L"PS3BASE_PROBE_GPU", L"1")`, même patron
`fps_overlay` lignes 424-465), insérer un bloc symétrique (~15 lignes) :

```cpp
    /* Chunk150 sentinelle: un fichier LocalState\chunk150 (contenu
     * indifférent) pose PS3BASE_WGPU_CHUNK_DRAWS=150 AVANT le premier
     * draw, par-dessus le defaut 400 pose ligne 396. Sans fichier :
     * comportement de reference inchange. */
    if (writable_dir) {
        wchar_t c150[1024];
        swprintf(c150, 1024, L"%ls\\chunk150", writable_dir);
        void* h = CreateFileW(c150, 0x80000000 /* GENERIC_READ */, 3, nullptr,
                              3 /* OPEN_EXISTING */, 0x80 /* NORMAL */, nullptr);
        if (h && h != (void*)-1) {
            CloseHandle(h);
            SetEnvironmentVariableW(L"PS3BASE_WGPU_CHUNK_DRAWS", L"150");
            _putenv_s("PS3BASE_WGPU_CHUNK_DRAWS", "150");
            say("runtime: LocalState\\chunk150 found, PS3BASE_WGPU_CHUNK_DRAWS=150");
        }
    }
```

- Ligne à surcharger : la valeur par défaut `400` des lignes 396/398
  (`SetEnvironmentVariableW` + `_putenv_s`). Le bloc sentinelle doit
  s'exécuter **avant** le premier draw ; `wgpu_backend.cpp` lit la variable
  une seule fois, paresseusement (`static const uint64_t chunk`,
  `04734e67:wgpu_backend.cpp:4661-4666` ; HEAD perf-draws-final :
  `6279-6282`, `getenv("PS3BASE_WGPU_CHUNK_DRAWS")`, 0 = pas de chunk).
- Point de preuve obligatoire : la ligne `say("…chunk150 found…")` doit
  apparaître dans `ps3base.log` ; le script de session refuse la manche
  sinon (voir §4). Une DLL sans cette ligne = manche invalide, pas un
  résultat neutre.
- Optionnel mais recommandé : porter aussi la sentinelle `ledger` de
  `e90c75af` (branche `diag-attentes`) pour obtenir `chunkpost`/`drawprof`
  dans le log. Sans elle, `chunkpost` reste indisponible (voir §5).
  **Ne pas** porter `critpath` : il a déjà faussé une mesure (+15 % mirror).

Build (session séparée, bac habituel : mingw + wgpu-native v29 + `out-gta`,
arbre `76ae9448`/`04734e67`) :

```sh
# dans le worktree de build (76ae9448), après le patch ci-dessus :
cmake -S . -B build-chunk150 -G Ninja -DCMAKE_BUILD_TYPE=Release \
      -DPS3BASE_GENERATED_DIR=<out-gta>/ppu -DGOWA_SPU_GENERATED_DIR=<out-gta>/spu
ninja -C build-chunk150 ps3base_uwp   # -j 8 max, une seule compilation à la fois
md5sum build-chunk150/ps3base_uwp.dll   # à journaliser AVANT la session console
```

La DLL produite doit différer de `c36ba73b` uniquement par ce bloc
(vérifier : `strings` contient `LocalState\chunk150` et la ligne `say`).

## 3. Commandes exactes de la session (après autorisation)

```sh
cd /root/Dev/ps3/moteur/ps3base2/.agents/worktrees/perf-final
# lien signé (bac de build Harbor, sandbox_fetch / sandbox_repo_serve) :
bash scripts/xbox-chunk150-session.sh <lien-signe-chunk150.dll> chunk150-a <md5-chunk150> [taille]
# (ou DLL locale durable sous /root/Dev/ps3/artifacts : md5/taille calculés)
# sortie : /root/Dev/ps3/xbox-proof/chunk150-session-chunk150-a/
#   session.log  prev-md5.txt  share-md5.txt
#   ps3base.log  frameprof.csv  critpath.bin (si produit)  t0.png t30.png t60.png
```

Le script enchaîne, dans l'ordre :

1. pré-contrôles sans contact : md5/taille de la référence durable
   (`c36ba73b…` exigés), refus si la candidate **est** la référence ;
   md5 attendu de la candidate (calculé sur la DLL locale, ou fourni avec
   le lien signé) ; présence `smbclient`/`curl`/`python3` ; auth SMB directe
   (`/root/.xbox-smb`, aucun fichier créé).
2. verrou `flock -n` (fd 9) sur `console.lock` + CSRF portail ; refus si un
   `Grove.exe` étranger tourne ; arrêt du seul `unif` s'il traîne.
3. porte d'entrée : relecture **en flux** du partage
   (`smbclient -Tc - | tar -xOf - | md5sum`, aucune copie locale), possession
   `c36ba73b…` exigée (sinon : restauration manuelle d'abord, aucune mesure).
4. déploiement de la DLL chunk150 par lien signé + pipe
   (`curl -fsL <lien> | smbclient … -c "put /dev/stdin ps3base_uwp.dll"`) +
   md5 relu en flux (`share-md5.txt`) ; aucune tolérance : md5 ≠ attendu
   ⇒ abort + restauration.
5. `fps_overlay=3`, sentinelle `chunk150` (vide), sentinelle `ledger`
   (vide, optionnelle), `vpad.txt` `ly-@0.20:62` — chaque fichier déposé
   **et relu** avant lancement.
6. lancement `unif`, nav `cross@` jusqu'au monde
   (`draws > 1 000 000` ET `flips > 2 000`), contrôle que le log journalise
   `chunk150` (sinon manche invalide, voir §2).
7. marche 60 s à `ly-@0.20:62`, captures `t0/t30/t60`, récupération de
   `ps3base.log` (requis) + `frameprof.csv`/`critpath.bin` (selon la DLL).
8. arrêt du seul paquet, suppression des sentinelles `chunk150`/`ledger`,
   **restauration `c36ba73b` prouvée par md5 relu**, « aucun Grove »,
   verrou rendu. Le trap `EXIT` rejoue arrêt + restauration + verrou sur
   toute erreur ; restauration non prouvée ⇒ code 3 et alarme.

Contrepartie appariée (même session, même séquence) : relancer
`probe-session`-équivalent sur `c36ba73b` nu (chunk par défaut 400) — ou
réutiliser la référence déjà mesurée `run2-ref` (26,37 fps, fenêtre
112,8–169,8 s, `XBOX-FRAME-DECOMP.md`) si la session chunk150 est dans la
même séance console. Préférer un A/B dans la même minute (règle projet).

## 4. Critères d'acceptation (décision)

Comparaison appariée chunk150 vs référence `c36ba73b`, même trajet
`ly-@0.20:62`, fenêtre de marche 60 s, même outil d'extraction
(`xbox-metrics` / lignes `slowframe`, `drawprof2`, `ledger`).

| métrique | source | lecture |
|---|---|---|
| p50 / p95 `draw` (µs/draw) | `drawprof2` / chunks 400 | gain attendu ≥ 2 % |
| `submit` / trame | ledger / rejeu | coût du chunk |
| `chunkpost` (µs/draw, ms/1000) | ledger (si sentinelle portée) | doit rester < gain `prof`/`tail` |
| fps / ms-image, vblanks/flip | compteurs flip / `slowframe` | palier 2 vb tenu |
| crashes / `DEVICE LOST` | log + processus | **0 exigé** |
| PPM (PowerPerMeter, si dispo) | télémetrie portail | à titre indicatif |

**Décision :**
- **Adopté** si `draw` p50 (et fps) s'améliore de **≥ 2 %** en apparié,
  avec 0 crash et palier vblank non dégradé.
- **Neutre** si l'écart est **< 2 %** (bruit) : garder 400, ne pas conclure.
- **Rejeté** si p50/`chunkpost`/`submit` dégradent ≥ 2 %, si un crash ou un
  `DEVICE LOST` survient, ou si la sentinelle n'est pas prouvée dans le log
  (manche invalide, à refaire — pas un neutre).

## 5. Risques et parades

- **Sonde précédente non restaurée** : le script refuse de démarrer si le
  partage n'est pas `c36ba73b` ; restauration manuelle documentée en
  en-tête du script (md5 relu exigé).
- **Sentinelle oubliée / DLL sans patch** : manche invalide détectée par
  l'absence de la ligne `chunk150` dans `ps3base.log` — jamais comptée
  comme neutre. Le fichier est déposé, relu, puis supprimé en fin de
  session pour ne pas polluer la référence restaurée.
- **`chunkpost` illisible sans ledger** : sur `c36ba73b` nu, le fichier
  `ledger` est ignoré ; porter `e90c75af` dans la DLL de build si la
  ventilation est requise, sinon décider sur `draw` p50/p95 + fps seuls.
- **Surcoût d'instrumentation** : la sonde `critpath` a coûté +15 % sur le
  mirror (12/12). Ne pas l'embarquer dans la DLL chunk150 ; `frameprof.csv`
  n'existe que si une DLL sonde l'écrit — `c36ba73b` nu ne le produit pas.
- **Console préemptée** : verrou `console.lock` non-libre ⇒ le script
  s'arrête sans rien déployer ; aucun `Grove` étranger n'est jamais arrêté.
- **Perte en cours de route** : trap `EXIT` (INT/TERM/HUP inclus) restaure
  et prouve le md5 ; échec ⇒ code 3, alarme, restauration manuelle (§3.8).

## 6. Autorisation

☐ **Autorisation du superviseur obtenue le : ____** (à cocher avant tout
contact console/SMB ; ce protocole seul ne vaut pas autorisation).

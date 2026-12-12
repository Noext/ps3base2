# Xbox — session mesure mirror 100 % + compteurs d'appels (DLL unique, non exécutée ici)

**Statut : DLL préparée, session non lancée.** Ce document décrit la seule
session console autorisée ensuite : une DLL sonde qui porte la chaîne
mirror 100 % (`perf/mirror-phases`, `5f862751`) **et** les compteurs
d'appels par draw/trame (`PS3BASE_CALL_PERF`), armés par deux sentinelles.
Aucun déploiement n'a lieu à la préparation ; aucun contact console/SMB
n'est fait avant l'accord explicite du superviseur et le verrou libre.
Modèle : `probe-session.sh` (session sonde critpath/ledger du 12/12,
restaurations prouvées) et `XBOX-CHUNK150-PROTOCOL.md` (mêmes constantes).

### Provenance (vérifiée en lecture seule le 12/12)

| objet | valeur vérifiée |
|---|---|
| `c36ba73b` | = `76ae9448` (« base qui marche ») ; ancêtre de `perf/base76` (`0db9c388`) |
| `uwp_entry.cpp` | **identique** entre `perf/base76` et `c36ba73b` : `git diff` vide, md5 `93107cdba377ecd6b763b7c62d872120` des deux côtés (`runtime/src/platform/uwp_entry.cpp`) |
| conséquence | le build de la DLL sonde, bâti sur la branche `perf/mirror-phases`, est identique à la référence **hors** le patch compteurs/sentinelles de §2 — le seul écart imputable reste ce patch |

### Règle de transfert — plus aucun dépôt intermédiaire sur noext

- bac → bac : liens signés + `sandbox_fetch` (jamais de dépôt dans `/tmp`)
- bac → VM Windows : lien + `curl.exe` sur la VM
- bac → partage Xbox : `curl -fsL <lien> | smbclient -A /root/.xbox-smb //192.168.100.100/xbox-dev -D gta-unif -c "put /dev/stdin ps3base_uwp.dll"`, puis md5 relu par `smbclient -Tc - | tar -xOf - | md5sum` (aucune copie locale)
- aucun fichier > 50 Mo dans `/tmp` ; artefacts dans `/root/Dev/ps3/artifacts`
- modèle de référence : `/root/Dev/ps3/xbox-proof/scripts/xbox-bindlayout-transfer.sh`

## 1. Constantes (reprises telles quelles)

| objet | valeur |
|---|---|
| verrou | `/root/Dev/ps3/console.lock` (`flock -n`, fd 9, ligne `agent ISO pid=…`, contrôle d'inode) |
| portail | `https://192.168.100.6:11443` (CSRF cookie + en-tête) |
| paquet | `local.privategrove.unif_0.1.0.0_x64__6w2t429x7kbpe`, AUMID `local.privategrove.unif_6w2t429x7kbpe!App` |
| partage | `//192.168.100.100/xbox-dev`, dossier `gta-unif`, DLL `ps3base_uwp.dll` |
| auth SMB | fichier `/root/.xbox-smb` passé directement à `smbclient -A` (jamais affiché) ; aucun fichier temporaire créé |
| référence | `/root/Dev/ps3/artifacts/xbox/c36ba73b-ref.dll`, md5 `c36ba73beeb2ce327c031a3249c4a6ff`, 69 076 418 o |
| base mirror | `perf/mirror-phases` @ `5f862751` (« chain 100% draw() ») sur `0db9c388` |
| nav / marche | `loop… cross@` jusqu'à `draws > 1 000 000` ET `flips > 2 000` ; marche `ly-@0.20:62`, 60 s (`t0/t30/t60`) |
| budget | 1 200 s bout en bout, garde 240 s pour la restauration |

Interdits (inchangés) : `local.privatelego.*`, `local.privategrove.shell`
(étalon, aucun lancement). N'arrêter que le PFN `unif` ci-dessus ; refuser
si un `Grove.exe` d'un autre paquet tourne.

## 2. La DLL sonde (déjà construite à la préparation)

Base : `perf/mirror-phases` @ `5f862751` (chaîne 100 % : spans
`pre/pipeline/guard/begin/vert/index/units/bindgrp/draw/tail` disjoints,
résidu imprimé, `begin_pass`/guard inclus, fenêtre 3 s + aggregate).
Écart unique par rapport à cette branche : le patch compteurs
(`runtime/src/gpu/wgpu_backend.cpp`, `runtime/src/platform/uwp_entry.cpp`) :

- accès paresseux `call_counters_cached` / `call_perf_cached` /
  `call_any_cached` (même piège que `ledger_probe_cached` : l'env est posé
  par `uwp_entry` après le chargement de la DLL) ;
- compteurs de création branchés aux sites réels : `bufcrea` (7),
  `enccrea` (8), `viewcrea` (8), `passcrea` (4 sites `BeginRenderPass`
  déjà comptés en `c_begin_pass`) — les compteurs 0.8.151 existants et
  `set_bind/set_vb/set_ib/set_pipe/draw_indexed` sont inchangés ;
- colonnes `viewcrea,bufcrea,enccrea,passcrea` ajoutées au CSV
  `callperf.csv` (une ligne/trame) et aux rapports stderr (cohérence
  somme des trames == globaux étendue aux 4 compteurs) ;
- sentinelles dans `uwp_entry.cpp` (patron `probe_gpu`) : voir §3.

Build (bac `unif-uwp-xl`, 16 vCPU, aucun build concurrent toléré) :
profil `gta` / `BLES02219`, `out-gta`, wgpu, `RelWithDebInfo`,
`-DPS3BASE_BUILD_ID=probe-mirror-<HHMM>`, strip `--strip-debug`, md5
journalisé avant la session. Valeurs du build livré : voir §6.

### Cohabitation ledger / mirror-phases / compteurs (sans double comptage)

- `ledger` → `PS3BASE_LEDGER_PROBE=1` : lu paresseusement
  (`ledger_probe_cached`). Les timers historiques du ledger
  (`lg_*`, `t_bf_*`, `drawprof`) et la chaîne mirror-phases partagent
  ce gate : les spans mirror sont **disjoints par construction**
  (une horloge, marques jointives, résidu = total − somme, imprimé) ;
  `sub_uni`/`sub_upload` restent **dans** `units`, jamais additionnés
  à la somme. Le flush de trame (`present_frame`/`readback`) est un
  compteur séparé (`frame_flush`), jamais attribué à un draw.
- `call_counters` → `PS3BASE_CALL_PERF=1` + `PS3BASE_CALL_COUNTERS=1` :
  lecture paresseuse après patch ; les `fetch_add` des compteurs
  d'appels sont des incréments séparés des timers (aucun temps n'est
  compté deux fois : les compteurs ne mesurent que des appels).
- Les deux sentinelles ensemble sont le régime voulu de la session :
  phases en µs/draw **et** appels/draw lus sur la même fenêtre de
  marche. Sentinelle absente = comportement de référence inchangé
  (aucune horloge `steady_clock` par draw, aucun CSV).

## 3. Sentinelles et preuve d'armement

| fichier `LocalState\` | env posée | effet |
|---|---|---|
| `ledger` (vide) | `PS3BASE_LEDGER_PROBE=1` | ledger historique + chaîne mirror-phases (`mirrorphases.csv`, fenêtre 3 s + aggregate au shutdown) |
| `call_counters` (vide) | `PS3BASE_CALL_PERF=1`, `PS3BASE_CALL_COUNTERS=1`, `PS3BASE_CALL_PERF_CSV=<LocalState>\callperf.csv`, `PS3BASE_MIRRORPHASES_CSV=<LocalState>\mirrorphases.csv` | `callperf.csv` (1 ligne/trame, cohérence imprimée) + métriques `copy/calls` du mirror |

Preuves obligatoires dans `ps3base.log` (sinon manche invalide, jamais
neutre) :

1. `build: id probe-mirror-<HHMM>` (ligne unique de build) ;
2. `runtime: LocalState\ledger found, PS3BASE_LEDGER_PROBE ARMED …` ;
3. `runtime: LocalState\call_counters found, call counters ARMED; CSV <LocalState>\callperf.csv + <LocalState>\mirrorphases.csv` ;
4. lignes `mirrorphases window …` / `mirrorphases aggregate …` et
   `callperf: CSV …` ;
5. `critpath: critical-path recording on` (critpath armé par défaut :
   `session.cpp` pose `GOWA_CRITPATH=1`, fichier `<session-dir>\critpath.bin`).

## 4. Procédure de session (après autorisation)

```sh
cd /root/Dev/ps3/moteur/ps3base2/.agents/worktrees/perf-final
# lien signé (bac de build Harbor, sandbox_fetch / sandbox_repo_serve) :
bash scripts/xbox-chunk150-session.sh <lien-signe-ps3base_uwp-probe-mirror.dll> mirror-a <md5-sonde> [taille]
# (ou DLL locale durable sous /root/Dev/ps3/artifacts : md5/taille calculés)
# sortie : /root/Dev/ps3/xbox-proof/mirror-session-mirror-a/
#   session.log  prev-md5.txt  share-md5.txt
#   ps3base.log  critpath.bin  mirrorphases.csv  callperf.csv  t0.png t30.png t60.png
```

Le script enchaîne, dans l'ordre :

1. pré-contrôles sans contact : md5/taille de la référence durable
   (`c36ba73b…` exigés), refus si la candidate **est** la référence ;
   md5 attendu de la sonde (calculé sur la DLL locale, ou fourni avec le
   lien signé) ; présence `smbclient`/`curl`/`python3` ; auth SMB directe
   (`/root/.xbox-smb`, aucun fichier créé) ;
2. verrou `flock -n` (fd 9) sur `console.lock` + CSRF portail ; refus si
   un `Grove.exe` étranger tourne ; arrêt du seul `unif` s'il traîne ;
3. porte d'entrée : relecture **en flux** du partage
   (`smbclient -Tc - | tar -xOf - | md5sum`, aucune copie locale),
   possession `c36ba73b…` exigée (sinon : restauration manuelle d'abord,
   aucune mesure) ;
4. déploiement de la DLL sonde par lien signé + pipe
   (`curl -fsL <lien> | smbclient … -c "put /dev/stdin ps3base_uwp.dll"`) +
   md5 relu en flux (`share-md5.txt`) ; aucune tolérance : md5 ≠ attendu
   ⇒ abort + restauration ;
5. `fps_overlay=3`, sentinelles `ledger` et `call_counters` (vides),
   `vpad.txt` `ly-@0.20:62` — chaque fichier déposé **et relu** avant
   lancement ;
6. lancement `unif`, nav `cross@` jusqu'au monde
   (`draws > 1 000 000` ET `flips > 2 000`), contrôle des 5 preuves du
   §3 dans le log (sinon manche invalide) ;
7. marche 60 s à `ly-@0.20:62`, captures `t0/t30/t60`, récupération de
   `ps3base.log`, `critpath.bin` (répertoire de session), `mirrorphases.csv`
   et `callperf.csv` (LocalState) ;
8. arrêt du seul paquet, suppression des sentinelles `ledger` et
   `call_counters`, **restauration `c36ba73b` prouvée par md5 relu**,
   « aucun Grove », verrou rendu. Le trap `EXIT` rejoue arrêt +
   restauration + verrou sur toute erreur ; restauration non prouvée
   ⇒ code 3 et alarme.

Critpath : il a déjà coûté +15 % sur le mirror (12/12). Ici il est
**conservé mais lu à part** : la décision mirror/compteurs se prend sur
`mirrorphases.csv` + `callperf.csv` ; `critpath.bin` sert de témoin
d'occupation (PPU attente RenderQueue), pas de mesure du mirror. Si le
surcoût est jugé rédhibitoire, deuxième manche sans critpath
(`GOWA_CRITPATH=0`) avant toute conclusion.

## 5. Métriques attendues et critère de décision

Fenêtre : marche 60 s à `ly-@0.20:62`, même extraction que la référence
`run2-ref` (26,37 fps, 37,9 ms/trame ; draw 23,7 ms, mirror 16,7–17,7 ms).
Lire les **ratios par draw** (les compteurs sont insensibles au pacing ;
le fps de session sonde est légèrement sous-estimé — critpath + sondes).

| métrique | source | lecture attendue |
|---|---|---|
| somme des spans / draw (µs) | `mirrorphases window/aggregate` | ≈ drawprof2 de référence (~19 µs médian console) ; résidu ≈ 0 |
| répartition `pre…tail` (µs/draw) | idem | poste dominant = `draw`/`vert`/`units` (à confirmer, réf. §MIRROR-BUDGET) |
| octets/draw (uni/vert/idx/tex) | idem | copies du mirror par poste |
| appels/draw (ring/wbuf/setvb/setib/setbind/pipe/bgcreate) | idem + `callperf.csv` | `set_bind ≤ 1/draw` attendu (max 1, 0 draw > 1) |
| créations/trame (`viewcrea/bufcrea/enccrea/passcrea`, `bgcrea`, `texcrea`) | `callperf.csv` (1 ligne/trame) | valeurs réelles (étaient 0/non comptées) ; cohérence `OK` exigée |
| `callperf: coherence … : OK` | stderr fin de run | **exigé** ; `ECART` = manche à refaire |
| fps / ms-image, vblanks/flip | compteurs flip / `slowframe` | palier 2 vb tenu |
| crashes / `DEVICE LOST` | log + processus | **0 exigé** |

**Décision :**

- **Exploitable** si : les 5 preuves du §3 sont dans le log, résidu
  mirror ≈ 0, cohérence callperf `OK`, 0 crash, palier vblank non
  dégradé. Alors les spans + appels/draw de cette session deviennent la
  référence chiffrée du mirror (µs/draw et appels/draw par poste).
- **Manche invalide** si : une preuve manque, `ECART`, résidu non nul
  significatif, ou crash/`DEVICE LOST` — à refaire, pas un résultat neutre.
- **Surcoût rédhibitoire** si : fps sonde dégradé > 15 % vs référence
  appariée — deuxième manche sans critpath avant conclusion.

## 6. Build livré (à compléter à la préparation)

| objet | valeur |
|---|---|
| build id | `probe-mirror-1439` (dans `ps3base.log` ligne 1 ; vérifié dans la DLL) |
| md5 DLL strippée | `b48fdd02510f5a9aef7267082c463493` |
| taille | 67 978 222 o |
| URL de publication | `http://192.168.101.249:3010/api/v1/transfer?sandbox=sbx_r3ntlfj2e7&path=%2Fworkspace%2Fprobe-mirror.dll&expires=1797088374801&token=XY4cfZWOcNm0jgxrz5pRRzx5dyB7HIyH83cmlf--jok` (expire 60 min après émission) |
| branche de base | `perf/mirror-phases` @ `5f862751` |
| patch | compteurs de création + accès paresseux + sentinelles `ledger`/`call_counters` (§2), + correctif `frame_arena.h` MinGW (`arena_aligned_alloc`, repris de `perf-draws-final` — sans lui la branche poussée ne compile pas en mingw, erreur `std::aligned_alloc`) |

## 7. Autorisation

☐ **Autorisation du superviseur obtenue le : ____** (à cocher avant tout
contact console/SMB ; ce protocole seul ne vaut pas autorisation).

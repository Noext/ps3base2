# Xbox — A/B bindlayout vs `c36ba73b` (protocole prêt, non exécuté)

**Statut : protocole prêt, build scellé (B propre), script de session final
prêt, AUCUNE session console lancée.**
Ce document prépare la session ; il ne vaut pas autorisation. Travaux en
amont : `XBOX-CHUNK150-PROTOCOL.md`, `runbook-gta-critere-1212.md`,
`/root/Dev/ps3/plan-mesure-gta-cand.md`, `BINDLAYOUT-BASE76.md`,
`BINDLAYOUT-CLEAN.md`, `BINDLAYOUT-CHUNK-D3D12.md`.

Question : le layout réfléchi par masque (`perf/bindlayout-clean`
`6613a56c`, −1,80 µs/draw p50 apparié sur rejeu RADV, 44→14,8
entrées/draw) tient-il sur Xbox/D3D12 elle-même, contre la référence
`c36ba73b` ?

Faits validés en amont (à ne pas redériver en session) :

- **Chunk 400 par défaut, ne rien poser** : aucune sentinelle/env chunk
  (ni 150, ni 400) — bras apparié A/B sur le défaut intégré 400
  (`BINDLAYOUT-CHUNK-D3D12.md` : meilleur des deux côtés, interaction
  nulle).
- **D3D12, B propre** : p50 draw **13→7** µs (A défaut → B défaut).
- **Monde Linux VERT** (`BINDLAYOUT-CLEAN.md`) : la B propre atteint le
  monde — `t0` CJ en course Grove Street, HUD complet (07:13, $350,
  radar), `t30`/`t60` CJ toujours en course (08:13), aucun noir/magenta ;
  base76 appariée idem ; captures `evidence/bls-blclean-t0.jpg`,
  `bls-blclean-t60.jpg` (+ base76 appariées). Journaux : 0 crash,
  0 erreur wgpu.
- **Rollback A après chaque manche** : restauration `c36ba73b` prouvée
  par md5 relu (§3), rejouée par le script après chaque manche et en
  trap `EXIT`.

### Provenance (vérifiée en lecture seule le 12/12)

| objet | valeur vérifiée |
|---|---|
| `c36ba73b` | = `76ae9448` (« base qui marche ») ; ancêtre de `perf/base76` (`0db9c388`) |
| `uwp_entry.cpp` | **identique** entre `perf/base76` et `c36ba73b` : `git diff` vide, md5 `93107cdba377ecd6b763b7c62d872120` des deux côtés (`runtime/src/platform/uwp_entry.cpp`) |
| conséquence | le build de la candidate B, bâti sur `perf/base76`, est identique à la référence **hors bindlayout** — le seul écart imputable reste le layout réfléchi |

### Règle de transfert — plus aucun dépôt intermédiaire sur noext

- bac → bac : liens signés + `sandbox_fetch` (jamais de dépôt dans `/tmp`)
- bac → VM Windows : lien + `curl.exe` sur la VM
- bac → partage Xbox : `curl -fsL <lien> | smbclient -A /root/.xbox-smb //192.168.100.100/xbox-dev -D gta-unif -c "put /dev/stdin ps3base_uwp.dll"`, puis md5 relu par `smbclient -Tc - | tar -xOf - | md5sum` (aucune copie locale)
- aucun fichier > 50 Mo dans `/tmp` ; artefacts dans `/root/Dev/ps3/artifacts`
- modèle de référence : `/root/Dev/ps3/xbox-proof/scripts/xbox-bindlayout-transfer.sh`

## 0. Vérification de branche (faite en lecture seule, 12/12)

| objet | valeur vérifiée |
|---|---|
| candidat | `perf/bindlayout-clean` `6613a56c47fe5d8b77e1316c561cbaa12fb5307f`, parent `0db9c388` (`perf/base76`) |
| diff `0db9c388..6613a56c` | **3 fichiers GPU** : `runtime/include/gpu/draw_capture.h` (6), `runtime/src/gpu/draw_capture.cpp` (19), `runtime/src/gpu/wgpu_backend.cpp` (273) — 279+/19− ; **`runtime/src/lv2/` = 0 ligne** |
| guard base76 | `grep guard` = **vide sur le diff** : guard base76 restauré (le paquet contaminé `4ac42364` — `object.h` + guard pré-fix + correctif MinGW local — est **abandonné**, remplacé par cette B propre) |
| arbre de base | `0db9c388` (`perf/base76`) ; `uwp_entry.cpp` identique entre `perf/base76` et `c36ba73b` (voir provenance ci-dessus) — écart imputable = bindlayout seul |
| build-id | `bindlayout-clean-1435` (profil `gta`/`BLES02219`, bac `unif-uwp-xl`, sondes OFF) |

### Sondes par défaut (prod, vérifié sur la DLL scellée)

Aucune instrumentation de mesure n'est active par défaut :
`PS3BASE_CALL_PERF`, `PS3BASE_CALL_COUNTERS`, `PS3BASE_WGPU_DRAW_PROBES`,
`PS3BASE_LEDGER_PROBE`, `PS3BASE_UNIFORM_PROBE`, `PS3BASE_PROBE_GPU` ne
sont lus que si la variable d'environnement est posée (en UWP packagé :
seulement via les sentinelles `LocalState`). Aucun CSV n'est écrit sans
`PS3BASE_CALL_PERF`. La DLL contient bien ces chaînes (2×
`PS3BASE_CALL_PERF`, 1× `PS3BASE_LEDGER_PROBE`) — ce sont des gates
runtime, éteints sans la variable, exactement comme dans `c36ba73b`
(qui contient `GOWA_CRITPATH` ×2 et `PS3BASE_LEDGER_PROBE` ×1 sans les
armer). Seul `layout_variants_on()` est ON par défaut — c'est la
fonctionnalité testée, désactivable par `PS3BASE_WGPU_LEGACY_LAYOUT=1`.

### Porte hôte de la DLL (faite, lecture seule)

```sh
D=/root/Dev/ps3/artifacts/xbox/ps3base_uwp-bindlayout-clean-1435.dll
md5sum "$D"          # 587b4646ac44bceacf97ffc9d9621b49
stat -c '%s' "$D"    # 63689728
grep -a -c 'bindlayout-clean-1435'      "$D"  # 1 (build-id en cache)
grep -a -c 'bin/gta/EBOOT.elf'          "$D"  # 1
grep -a -c 'Game/EBOOT.elf'             "$D"  # 0
grep -a -c 'BLES02219'                  "$D"  # 1
grep -a -c 'out-gta'                    "$D"  # 1 ; out-lego : 0
# pré-vol complet : /root/Dev/ps3/artifacts/xbox/bindlayout-clean-1435-preflight.txt
# machine 0x8664, 10 sections, delta PE = 0, ps3base_uwp_main exporté,
# wgpu_native.dll 53 fonctions — VERDICT OK (dll-preflight.py)
```

## 1. Constantes de session (reprises des protocoles validés)

| objet | valeur |
|---|---|
| verrou | `/root/Dev/ps3/console.lock` (`flock -n`, fd 9, ligne `agent ISO pid=…`, `fuser` vide) |
| portail | `https://192.168.100.6:11443` (CSRF cookie + en-tête) |
| paquet | `local.privategrove.unif_0.1.0.0_x64__6w2t429x7kbpe`, AUMID `local.privategrove.unif_6w2t429x7kbpe!App` |
| partage | `//192.168.100.100/xbox-dev`, dossier `gta-unif`, DLL `ps3base_uwp.dll` |
| auth SMB | `/root/.xbox-smb` passé directement à `smbclient -A` (jamais affiché) ; aucun fichier temporaire créé |
| référence A | `/root/Dev/ps3/artifacts/gta/dll-gta-ref-c36ba73b.dll`, md5 `c36ba73beeb2ce327c031a3249c4a6ff`, **69 076 418 o** (md5 relu le 12/12) |
| candidate B | build-id `bindlayout-clean-1435`, md5 `587b4646ac44bceacf97ffc9d9621b49`, **63 689 728 o** (§0) ; artefact durable `/root/Dev/ps3/artifacts/xbox/ps3base_uwp-bindlayout-clean-1435.dll` |
| nav / marche | `loop… cross@` jusqu'à `draws > 1 000 000` ET `flips > 2 000` ; marche `ly-@0.20:62`, 60 s (`t0/t30/t60`) |
| budget | 1 200 s bout en bout, garde 240 s pour la restauration |
| outil métriques | `/root/Dev/ps3/xbox-proof/scripts/xbox-metrics.py` (lecture seule, figé) ; fenêtre = **dernière** injection `ly- … for 62`, fit `t_inj+5,20 → t_inj+62,20` |

Interdits (inchangés) : `local.privatelego.*`, `local.privategrove.shell`
(étalon, aucun lancement). N'arrêter que le PFN `unif` ci-dessus ; refuser
si un `Grove.exe` d'un autre paquet tourne.

## 2. Séquence de session — script final (à exécuter seulement après autorisation)

Une seule session console, deux manches appariées dans la **même prise de
verrou** (règle projet : A/B dans la même minute autant que possible),
orchestrée par le script final :

```
/root/Dev/ps3/xbox-proof/scripts/xbox-bindlayout-ab-session.sh
```

Usage :

```sh
# pré-contrôles seuls (fichiers, md5, outils), AUCUN contact console/SMB :
xbox-bindlayout-ab-session.sh --dry-run
# session réelle (après autorisation §9) :
xbox-bindlayout-ab-session.sh [--tag <suffixe>] [--order AB|BA] [lien-signe-B|dll-locale-B]
```

Options (script) :

| option / variable | défaut | effet |
|---|---|---|
| `[B-source]` (1er arg. libre) | `/root/Dev/ps3/artifacts/xbox/ps3base_uwp-bindlayout-clean-1435.dll` | lien signé http(s) (pipe `curl\|smbclient`, md5 attendu requis) ou DLL locale durable ; jamais de copie dans `/tmp` |
| `[tag]` (2e arg. libre) | — | suffixe de sortie `/root/Dev/ps3/xbox-proof/bindlayout-session[-tag]` et de ligne de verrou |
| `--order AB\|BA` / `ORDER=` | `AB` | ordre des manches : A (`c36ba73b`) puis B (`bindlayout-clean-1435`), sans pause ; `BA` inverse (porte d'entrée `c36ba73b` exigée quand même) |
| `--dry-run` | — | pré-contrôles seuls : aucun contact console/SMB, aucun verrou ; source B absente/illisible ou md5 manquant pour un lien ⇒ exit 2 ; affiche le plan |
| `B_MD5=` / `B_SIZE=` | `587b4646ac44bceacf97ffc9d9621b49` / `63689728` | md5/taille attendus de B (lien signé : md5 obligatoire, 32 hex) |
| `A_DLL=` | `/root/Dev/ps3/artifacts/gta/dll-gta-ref-c36ba73b.dll` | référence A (md5/taille `c36ba73bee…`/`69076418` **fixes**, validés contre le fichier) |
| `EXPECT_B_ID=` | `bindlayout-clean-1435` | build-id attendu dans le log B (`EXPECT_A_ID=unversioned` pour A) |
| `NAV_SECONDS=` / `BUDGET=` | `300` / `2400` | délai nav→monde par manche / budget total deux manches |
| `WALK_SCHED=` | `ly-@0.20:62` | marche mesurée 60 s |
| `OUT=` | `/root/Dev/ps3/xbox-proof/bindlayout-session[-tag]` | sorties : `{session.log,prev-md5.txt,verdict.json,verdict.md,A\|B/{ps3base.log,t0.png,t30.png,t60.png,share-md5.txt,nav.log}}` |
| `METRICS_PY=`, `BASE=`, `PFN=`, `AUMID=`, `SMB_AUTH=` | voir l'en-tête du script | outil métriques, portail, paquet/AUMID, auth SMB (défaut `/root/.xbox-smb` passé en direct à `smbclient -A`) |

Codes retour : `0` session ok + verdict adopte/neutre/rejete ;
`1` abort en cours (restauration tentée par le trap) ; `2` pré-contrôle
refusé (rien touché) ; `3` restauration `c36ba73b` **non prouvée**
(alarme) ; `4` verdict invalide/indéterminé (build-id identiques inclus).

### Ordre AB/BA et garde-fous (automatiques)

1. **Porte d'entrée** : md5 du partage relu en flux tar (`smbclient -Tc -
   | tar -xOf - | md5sum`, aucune copie locale) — possession `c36ba73b…`
   exigée avant la première manche (sinon refus, restauration manuelle §3
   d'abord, aucune mesure).
2. **Verrou** `flock -n` fd 9 sur `/root/Dev/ps3/console.lock` + CSRF
   portail ; refus si un `Grove.exe` d'un **autre paquet** tourne ; arrêt
   du seul `unif` s'il traîne.
3. **Par manche** (ordre `AB` par défaut, `BA` possible) : nettoyage des
   sentinelles/sondes d'une session précédente (`chunk150`, `ledger`,
   `frameprof.csv`, `critpath.bin`) ; déploiement de la DLL de la manche
   (lien signé + pipe `curl | smbclient put /dev/stdin`, ou fichier local
   durable — jamais `/tmp`) ; md5 relu en flux sur le partage, ≠ attendu
   ⇒ abort + restauration ; `fps_overlay=3` + `vpad.txt` `ly-@0.20:62`
   déposés **et relus** (LocalState) ; **aucune** sentinelle de sonde
   (`probe_gpu`, `ledger`, `critpath`) — DLL prod ; **chunk : ne rien
   poser** (défaut intégré 400, bras apparié) ; lancement `unif`, nav
   `cross@` jusqu'au monde (`draws > 1 000 000` ET `flips > 2 000`) avec
   build-id journalisé vérifié (`bindlayout-clean-1435` en B,
   `unversioned` en A — autre valeur = manche invalide) ; marche 60 s,
   captures `t0/t30/t60.png`, `ps3base.log` récupéré (requis —
   `frameprof.csv`/`critpath.bin` présents = manche contaminée, abort) ;
   arrêt du seul paquet, « aucun Grove » confirmé.
4. **Rollback A après chaque manche** : restauration `c36ba73b` prouvée
   par md5 relu en flux après **chaque** manche et en trap `EXIT`
   (INT/TERM/HUP rejoue arrêt + restauration + verrou ; non prouvée ⇒
   code 3 et alarme).
5. **Fin de session** : refus si les build-id des deux logs sont
   **identiques** (même binaire des deux côtés ⇒ A/B invalide, exit 4) ;
   puis **verdict automatique** :

   ```sh
   python3 /root/Dev/ps3/xbox-proof/scripts/xbox-metrics.py --paired \
       "$OUT/A/ps3base.log" "$OUT/B/ps3base.log" --markdown --out "$OUT/verdict.json"
   ```

   critère §5 : fps **≥ +2 %** stable **ou** `draw` **−0,5 ms/image**,
   0 crash → `verdict.json`/`verdict.md` sous `$OUT`.

La procédure manuelle équivalente (secours si le script est indisponible)
est conservée en **annexe A** ci-dessous.

## 3. Sauvegarde / restauration `c36ba73b` (obligatoire, même en échec)

```sh
AUTH=/root/.xbox-smb   # smbclient -A en direct ; aucun fichier créé
REF=/root/Dev/ps3/artifacts/gta/dll-gta-ref-c36ba73b.dll
for i in 1 2 3; do
  timeout 240 smbclient -A "$AUTH" //192.168.100.100/xbox-dev -D gta-unif \
    -c "put $REF ps3base_uwp.dll" || true
  sleep 2
  # md5 relu PAR FLUX (aucune copie locale, aucun fichier déposé)
  GOT=$(timeout 240 smbclient -A "$AUTH" //192.168.100.100/xbox-dev -D gta-unif \
      -Tc - ps3base_uwp.dll 2>/dev/null | tar -xOf - 2>/dev/null | md5sum | cut -d' ' -f1)
  echo "md5 relu = $GOT"
  # ATTENDU : c36ba73beeb2ce327c031a3249c4a6ff (69 076 418 o) -> preuve acquise, break
  [ "$GOT" = "c36ba73beeb2ce327c031a3249c4a6ff" ] && break
  echo "restauration non conforme (essai $i/3)"; sleep 3
done
```

- **Preuve** : md5 relu `c36ba73b…` + 69 076 418 o sur le partage, après
  **chaque** manche et en sortie de session. Le script final (§2) rejoue
  cette restauration automatiquement après chaque manche et en trap
  `EXIT` ; le bloc ci-dessus reste la procédure manuelle en annexe A.
- **Échec après 3 essais** : alarme, ne plus lancer de manche, signaler le
  partage au superviseur (script : exit 3).

## 4. Métriques (même outil, même fenêtre, deux manches)

Extraction (`t_inj` = **dernière** ligne `vpad file: ly- at 0.20s for 62`) :

```sh
LOG=<run-dir>/ps3base.log
python3 - "$LOG" <<'PY'
import re, sys
lines=[l for l in open(sys.argv[1],encoding='utf-8',errors='replace') if 'vpad file: ly- at 0.20s for 62' in l]
t=float(re.search(r'^\S+\s+([0-9.]+)',lines[-1]).group(1))
print(f"t_inj={t:.6f} start={t+5.20:.2f} end={t+62.20:.2f}")
PY
python3 /root/Dev/ps3/xbox-proof/scripts/xbox-metrics.py "$LOG" --start <t_inj+5.20> --end <t_inj+62.20> \
  --json --out <run-dir>/metrics.json
# réf. connue : --start 112.83 --end 169.83 -> avg 26.37 fps, 1440 flips, 54.608 s eff.
```

| métrique | source (log, sans sonde) | lecture |
|---|---|---|
| fps / ms-image | `xbox-metrics.py` (flips/ durée eff.) | critère principal |
| `draw` ms/image + µs/draw | `slowframe: present gap … draw … draws …` + `renderer per frame: draw %.2f ms` | gain bindlayout attendu ici |
| mirror (bind) | inclus dans `draw` ; pas de ventilation sans `LEDGER_PROBE` (volontairement éteinte) | borne RADV prudente : −2,9 ms/image max |
| vblanks/flip, palier | compteurs flip / `slowframe` (gaps > 500 ms, gels) | palier 2 vb tenu, 0 SPIKE > 500 ms |
| p50/p95 draw | distribution des gaps `slowframe`/`draw` sur la fenêtre | stabilité, pas un coup de chance |
| crashes / `DEVICE LOST` | log + processus | **0 exigé** |
| captures | `t0/t30/t60.png` par manche | image non cassée (unités non déclarées §5) |

Fenêtre non calculable (pas de ligne `ly- … for 62`, log tronqué) = pas de
verdict, restauration §3 quand même. Jamais `flips / 57 s` : toujours
`flips / durée_effective` de l'outil.

## 5. Critère de décision

Comparaison appariée B vs A, même séance, même trajet `ly-@0.20:62`,
même fenêtre d'extraction.

- **Adopté** si B gagne **≥ 2 % de fps stable** (moyenne des deux
  comparaisons appariées de la séance) **ou** `draw` baisse de
  **≥ 0,5 ms/image** (soit ~0,5 µs/draw à ~1 041 draws/image), avec
  **0 crash**, palier vblank non dégradé, captures saines.
- **Neutre** si l'écart est < 2 % fps **et** < 0,5 ms `draw` : bruit,
  garder `c36ba73b`, ne pas conclure (le gain RADV −1,8 µs/draw p50 ne
  garantit rien sous D3D12).
- **Rejeté** si B dégrade fps ou `draw` ≥ 2 %, si un crash/`DEVICE LOST`
  survient, si une capture montre des unités cassées (§6), ou si le
  build-id attendu n'est pas journalisé (manche invalide, à refaire —
  pas un neutre).

## 6. Risques à surveiller

- **Layout réfléchi 44→14,8 entrées/draw** : le masque SPIR-V (`OpDecorate`
  Binding/DescriptorSet + `OpVariable`) ne lie que les paires déclarées.
  Une réflexion fausse (binding hors 16..19/80..83 vertex, 32..47/96..111
  fragment, set ≠ 0) omet une paire réellement lue → texture absente/noire
  sur le draw. Parade : captures `t0/t30/t60` comparées A/B à l'œil ;
  tout écart visuel = rejet même si fps gagne.
- **Unités non déclarées** : si un shader lit une unité sans la déclarer
  (ou via un chemin que la réflexion rate), le layout minimal la rend
  invalide au lieu de la lier en dummy comme le legacy 44. Symptôme :
  `DEVICE LOST` ou draws sautés en log. 0 tolérance : §5 rejet.
- **Shaders** : la clé de pipeline porte désormais `layout_mask` (fold +
  `==`) ; deux pipelines de même état mais de masques différents sont
  deux entrées (correct), mais un masque instable (réflexion dépendante
  du hash de programme) multiplie les créations → hitch au premier monde.
  Surveiller `pipelines`/`draws` et les gaps > 500 ms en nav.
- **BgKey v[56]** : le mot masque est ajouté après les tailles ; borne
  `bkey.n + 6 > 56` ⇒ rejet du draw (`return false`), jamais de clé
  tronquée. Un log `be_overflow`/draws sautés = signal d'alerte à relever.
- **Fallback legacy silencieux** : masque illisible (magic SPIR-V, ids
  ≥ bound) ⇒ `0` = layout unique 44, gain nul mais image saine. Si B ≈ A
  au µs près, vérifier dans le log l'absence de `bindlayout: variante …
  refusee` avant de conclure « neutre ».
- **Confusion d'artefacts** : la candidate est plus petite (63,7 Mo
  strippée `--strip-all`) que la référence (69,1 Mo non strippée) — ne
  jamais juger à la taille ; seul le md5 relu tranche (§0, §3).
- **Sonde traînante** : les sentinelles `probe_gpu`/`ledger`/`critpath`
  coûtent cher en mesure (+15 % mirror déjà vu pour `critpath`). Manche
  contaminée si un fichier `frameprof.csv`/`critpath.bin` apparaît ou si
  `probe_gpu ARMED` est journalisé : refaire la manche, pas un neutre.

## 7. Rollback

1. Arrêt du seul paquet `unif` (+ preuve « aucun Grove »).
2. Restauration `c36ba73b` (§3) — md5 `c36ba73bee…`, 69 076 418 o, relu.
3. Suppression des sentinelles déposées (`fps_overlay`, `vpad.txt` et
   toute sentinelle ajoutée en session), relecture du partage.
4. Verrou rendu (`free …`), session close avec md5 relu, captures et
   logs archivés sous `/root/Dev/ps3/xbox-proof/bindlayout-session[-tag]/`
   (sortie `$OUT` du script §2 ; artefacts durables, aucun fichier
   > 50 Mo dans `/tmp`, temporaires purgés au trap).

En cas d'échec de restauration après 3 essais : **arrêt complet**, alarme
superviseur, aucune autre manche avant réparation du partage.

## 8. Phrase d'alerte (à envoyer au superviseur AVANT la session)

> Session Xbox A/B bindlayout demandée : A=`c36ba73b`
> (md5 `c36ba73bee…`, 69 076 418 o) puis B=`bindlayout-clean-1435`
> (md5 `587b4646…`, 63 689 728 o) sur `gta-unif`, même séance via
> `xbox-bindlayout-ab-session.sh` (AB, verdict auto `--paired`), marche
> `ly-@0.20:62` 60 s ×2, chunk par défaut (ne rien poser), restauration
> `c36ba73b` prouvée par md5 relu après chaque manche, verrou
> `console.lock` à prendre. Critère : fps ≥ +2 % stable ou `draw` −0,5 ms,
> 0 crash. Autorisation ? (rien déployé pour l'instant)

## 9. Autorisation

☐ **Autorisation du superviseur obtenue le : ____** (à cocher avant tout
contact console/SMB ; ce protocole seul ne vaut pas autorisation).

## Annexe A — procédure manuelle (secours, si le script est indisponible)

Modèle : `scripts/xbox-chunk150-session.sh` / `probe-session.sh` du 12/12,
même enchaînement, deux manches appariées dans la **même séance console**
(règle projet : A/B dans la même minute autant que possible).

```sh
# A. garde verrou (lecture seule — ne rien prendre soi-même ici)
tail -n 1 /root/Dev/ps3/console.lock        # doit être 'free …'
fuser /root/Dev/ps3/console.lock            # doit ne rien afficher
ls -l /root/.xbox-smb                       # auth directe smbclient -A
md5sum /root/Dev/ps3/artifacts/gta/dll-gta-ref-c36ba73b.dll  # = c36ba73b…
md5sum /root/Dev/ps3/artifacts/xbox/ps3base_uwp-bindlayout-clean-1435.dll
```

Pour **chaque** manche (A puis B), dans l'ordre :

1. verrou `flock -n` (fd 9) + CSRF portail ; refus si `Grove.exe` étranger
   actif ; arrêt du seul `unif` s'il traîne.
2. porte d'entrée : relecture **en flux** du partage
   (`smbclient -Tc - | tar -xOf - | md5sum`, aucune copie locale) —
   possession `c36ba73b…` exigée avant la première manche (sinon :
   restauration manuelle d'abord, aucune mesure).
3. déploiement de la DLL de la manche par lien signé + pipe
   (`curl -fsL <lien> | smbclient … -c "put /dev/stdin ps3base_uwp.dll"`)
   + md5 relu en flux sur le partage ; ≠ attendu ⇒ abort, restauration §3.
4. `fps_overlay=3`, `vpad.txt` `ly-@0.20:62` — chaque fichier déposé **et
   relu** avant lancement. **Aucune** sentinelle de sonde (`probe_gpu`,
   `ledger`, `critpath`) ni de chunk (défaut 400 intégré, ne rien poser) :
   DLL prod, mesures par les compteurs toujours actifs (voir §4).
5. lancement `unif`, nav `cross@` jusqu'au monde (`draws > 1 000 000` ET
   `flips > 2 000`) ; `build: id bindlayout-clean-1435` (B) /
   `unversioned` (A) et `9 images, … fonctions` journalisés sinon manche
   invalide.
6. marche 60 s à `ly-@0.20:62`, captures `t0/t30/t60.png`, récupération de
   `ps3base.log` (requis) — `frameprof.csv`/`critpath.bin` ne doivent pas
   exister (DLL prod) ; leur présence = manche contaminée, à refaire.
7. arrêt du seul paquet, **restauration `c36ba73b` prouvée par md5 relu**
   (§3), « aucun Grove », verrou rendu. Le trap `EXIT` (INT/TERM/HUP)
   rejoue arrêt + restauration + verrou sur toute erreur ; restauration
   non prouvée ⇒ code 3 et alarme.

Ordre recommandé : **A (`c36ba73b`) d'abord, B (`bindlayout-clean-1435`)
ensuite**, dans la même prise de verrou, sans pause entre les deux
manches. Si le verrou est repris par LEGO entre les deux, refaire A
après B (ABBA) et ne comparer que les paires de la même séance.

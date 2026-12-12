# Xbox — A/B bindlayout vs `c36ba73b` (protocole prêt, non exécuté)

**Statut : protocole prêt, build scellé, AUCUNE session console lancée.**
Ce document prépare la session ; il ne vaut pas autorisation. Travaux en
amont : `XBOX-CHUNK150-PROTOCOL.md`, `runbook-gta-critere-1212.md`,
`/root/Dev/ps3/plan-mesure-gta-cand.md`, `BINDLAYOUT-BASE76.md`.

Question : le layout réfléchi par masque (`perf/bl76-bindlayout` `4ac42364`,
−1,80 µs/draw p50 apparié sur rejeu RADV, 44→14,8 entrées/draw) tient-il
sur Xbox/D3D12 elle-même, contre la référence `c36ba73b` ?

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
| candidat | `perf/bl76-bindlayout` `4ac42364a810c0f45af5d54a37249f801163dd99`, parent `b410ec28` |
| diff `b410ec28..4ac42364` | **3 fichiers** : `runtime/include/gpu/draw_capture.h`, `runtime/src/gpu/draw_capture.cpp`, `runtime/src/gpu/wgpu_backend.cpp` (279+/19−) |
| « 7 fichiers » | le delta `0db9c388..adcdfdcb` compte 7 fichiers ; 4 (`CMakeLists.txt`, `docs/progress.md`, `object.h`, `tests/pipekey_roundtrip.cpp`) sont **déjà** dans `b410ec28`/`76ae9448` — le paquet livré est bien 3 fichiers |
| arbre de base | `b410ec28` descend de `76ae9448` (= contenu `c36ba73b`) ; `0db9c388` n'en est **pas** un ancêtre (divergence `base76` parallèle) |
| `uwp_entry.cpp` | diff **vide** vs `76ae9448` : mêmes défauts d'entrée que la référence |
| correctif MinGW | `frame_arena.h` de `4ac42364` appelle `std::aligned_alloc` (absent MinGW) : la DLL ne compilait pas telle quelle. Le correctif `136ec542` (`_aligned_malloc` sous `_WIN32`, branche `perf-draws`) a été appliqué **localement au bac de build uniquement** — aucun autre fichier touché, aucune ligne bindlayout modifiée |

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
D=/root/Dev/ps3/artifacts/xbox/ps3base_uwp-bindlayout-1411.dll
md5sum "$D"          # 2596c37f4922f9f812229b18a6108369
stat -c '%s' "$D"    # 63688192
grep -a -c 'bindlayout-1411'            "$D"  # 1 (build-id en cache)
grep -a -c 'bin/gta/EBOOT.elf'          "$D"  # 1
grep -a -c 'Game/EBOOT.elf'             "$D"  # 0
grep -a -c 'BLES02219'                  "$D"  # 1
grep -a -c 'out-gta'                    "$D"  # 1 ; out-lego : 0
# machine 0x8664, 10 sections, symtab_ptr=0 (strippée --strip-all), delta=0,
# export ps3base_uwp_main présent, imports identiques à c36ba73b
# (11→12 DLL : +libwinpthread-1.dll, présent dans les deux)
```

## 1. Constantes de session (reprises des protocoles validés)

| objet | valeur |
|---|---|
| verrou | `/root/Dev/ps3/console.lock` (`flock -n`, fd 9, ligne `agent ISO pid=…`, `fuser` vide) |
| portail | `https://192.168.100.6:11443` (CSRF cookie + en-tête) |
| paquet | `local.privategrove.unif_0.1.0.0_x64__6w2t429x7kbpe`, AUMID `local.privategrove.unif_6w2t429x7kbpe!App` |
| partage | `//192.168.100.100/xbox-dev`, dossier `gta-unif`, DLL `ps3base_uwp.dll` |
| auth SMB | `/root/.xbox-smb` passé directement à `smbclient -A` (jamais affiché) ; aucun fichier temporaire créé |
| référence A | `/root/Dev/ps3/artifacts/xbox/c36ba73b-ref.dll`, md5 `c36ba73beeb2ce327c031a3249c4a6ff`, **69 076 418 o** (md5 relu le 12/12) |
| candidate B | build-id `bindlayout-1411`, md5 `2596c37f4922f9f812229b18a6108369`, **63 688 192 o** (§0) ; artefact durable `/root/Dev/ps3/artifacts/xbox/ps3base_uwp-bindlayout-1411.dll` |
| nav / marche | `loop… cross@` jusqu'à `draws > 1 000 000` ET `flips > 2 000` ; marche `ly-@0.20:62`, 60 s (`t0/t30/t60`) |
| budget | 1 200 s bout en bout, garde 240 s pour la restauration |
| outil métriques | `/root/Dev/ps3/xbox-proof/scripts/xbox-metrics.py` (lecture seule, figé) ; fenêtre = **dernière** injection `ly- … for 62`, fit `t_inj+5,20 → t_inj+62,20` |

Interdits (inchangés) : `local.privatelego.*`, `local.privategrove.shell`
(étalon, aucun lancement). N'arrêter que le PFN `unif` ci-dessus ; refuser
si un `Grove.exe` d'un autre paquet tourne.

## 2. Séquence de session (à exécuter seulement après autorisation)

Modèle : `scripts/xbox-chunk150-session.sh` / `probe-session.sh` du 12/12,
même enchaînement, deux manches appariées dans la **même séance console**
(règle projet : A/B dans la même minute autant que possible).

```sh
# 2a. garde verrou (lecture seule — ne rien prendre soi-même ici)
tail -n 1 /root/Dev/ps3/console.lock        # doit être 'free …'
fuser /root/Dev/ps3/console.lock            # doit ne rien afficher
ls -l /root/.xbox-smb                       # auth directe smbclient -A
md5sum /root/Dev/ps3/artifacts/xbox/c36ba73b-ref.dll  # = c36ba73b…
md5sum /root/Dev/ps3/artifacts/xbox/ps3base_uwp-bindlayout-1411.dll
```

Pour **chaque** manche (A puis B), dans l'ordre :

1. verrou `flock -n` (fd 9) + CSRF portail ; refus si `Grove.exe` étranger
   actif ; arrêt du seul `unif` s'il traîne.
2. porte d'entrée : relecture **en flux** du partage
   (`smbclient -Tc - | tar -xOf - | md5sum`, aucune copie locale) — possession
   `c36ba73b…` exigée avant la première manche (sinon : restauration
   manuelle d'abord, aucune mesure).
3. déploiement de la DLL de la manche par lien signé + pipe
   (`curl -fsL <lien> | smbclient … -c "put /dev/stdin ps3base_uwp.dll"`)
   + md5 relu en flux sur le partage ; ≠ attendu ⇒ abort, restauration §3.
4. `fps_overlay=3`, `vpad.txt` `ly-@0.20:62` — chaque fichier déposé **et
   relu** avant lancement. **Aucune** sentinelle de sonde (`probe_gpu`,
   `ledger`, `critpath`) : DLL prod, mesures par les compteurs toujours
   actifs (voir §4).
5. lancement `unif`, nav `cross@` jusqu'au monde (`draws > 1 000 000` ET
   `flips > 2 000`) ; `build: id bindlayout-1411` (B) / `unversioned` (A)
   et `9 images, … fonctions` journalisés sinon manche invalide.
6. marche 60 s à `ly-@0.20:62`, captures `t0/t30/t60.png`, récupération de
   `ps3base.log` (requis) — `frameprof.csv`/`critpath.bin` ne doivent pas
   exister (DLL prod) ; leur présence = manche contaminée, à refaire.
7. arrêt du seul paquet, **restauration `c36ba73b` prouvée par md5 relu**
   (§3), « aucun Grove », verrou rendu. Le trap `EXIT` (INT/TERM/HUP)
   rejoue arrêt + restauration + verrou sur toute erreur ; restauration
   non prouvée ⇒ code 3 et alarme.

Ordre recommandé : **A (`c36ba73b`) d'abord, B (`bindlayout-1411`) ensuite**,
dans la même prise de verrou, sans pause entre les deux manches. Si le
verrou est repris par LEGO entre les deux, refaire A après B (ABBA) et ne
comparer que les paires de la même séance.

## 3. Sauvegarde / restauration `c36ba73b` (obligatoire, même en échec)

```sh
AUTH=/root/.xbox-smb   # smbclient -A en direct ; aucun fichier créé
REF=/root/Dev/ps3/artifacts/xbox/c36ba73b-ref.dll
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
  **chaque** manche et en sortie de session.
- **Échec après 3 essais** : alarme, ne plus lancer de manche, signaler le
  partage au superviseur (équivalent `probe-session.sh` : exit 3).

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
   logs archivés sous `/root/Dev/ps3/xbox-proof/bindlayout/<run>/`
   (artefacts durables ; aucun fichier > 50 Mo dans `/tmp`, temporaires
   purgés au trap).

En cas d'échec de restauration après 3 essais : **arrêt complet**, alarme
superviseur, aucune autre manche avant réparation du partage.

## 8. Phrase d'alerte (à envoyer au superviseur AVANT la session)

> Session Xbox A/B bindlayout demandée : A=`c36ba73b`
> (md5 `c36ba73bee…`, 69 076 418 o) puis B=`bindlayout-1411`
> (md5 `2596c37f…`, 63 688 192 o) sur `gta-unif`, même séance, marche
> `ly-@0.20:62` 60 s ×2, restauration `c36ba73b` prouvée par md5 relu
> après chaque manche, verrou `console.lock` à prendre. Critère :
> ≥2 % fps stable ou `draw` −0,5 ms, 0 crash. Autorisation ? (rien
> déployé pour l'instant)

## 9. Autorisation

☐ **Autorisation du superviseur obtenue le : ____** (à cocher avant tout
contact console/SMB ; ce protocole seul ne vaut pas autorisation).

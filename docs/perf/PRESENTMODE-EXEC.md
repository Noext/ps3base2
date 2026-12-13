# PRESENTMODE-EXEC — session `presentmode-hist-0157` (préparation, aucun run)

Candidate la plus directe pour les stalls de tick (26,8 % des images de
marche à ≥4 vb, image prête qui attend). **Aucun run effectué pour cette
préparation ; commande vérifiée en `--dry-run` seulement** (« tour :
attente autre équipe » au dry-run, pré-contrôles OK, rc 0).

## Paquet relu en flux (13/12, aucun fichier copié sur noext)

Méthode : `smbclient //192.168.100.100/xbox-dev`, `get <fichier> -` consommé
en flux (`md5sum`+comptages sur le flux python, aucun `http.server`, rien
dans `/tmp`).

| Fichier NAS | Taille | md5 relu | `presentmode:` | `present_wait_us` | `sessionframes` | `GOWA_FRAMES_HIST` |
|---|---|---|---|---|---|---|
| `_candidates/gta/presentmode-hist-0157.dll` | 63 594 496 | `1bc80a0597e25654285b469fcd786066` | 1× ascii | 1× ascii | 3× ascii + 1× utf16le | 3× ascii + 1× utf16le |
| `_candidates/gta/frames-hist-2332.dll` (A) | 63 591 936 | `fbb1c43f067fded4ce823aa051a0584a` | 0 | 0 | 3× + 1× | 3× + 1× |
| `_candidates/gta/Grove-presentmode-0012.exe` | 296 960 | `fa0ce0c4def14dcd971fc8a228b050e7` | 1× ascii | 1× ascii | 0 | 0 |

JSON relus en flux : `presentmode-hist-0157.json` (`md5`/`taille` idem,
`commit d1860322` sur `66cd04f7`, base `76ae9448=c36ba73b`, préflight gta
OK, `session: fair --probe frames-hist (A=frames-hist-2332) + déploiement
EXE`) ; `Grove-presentmode-0012.json` idem (coquille réutilisée sans
reconstruction, levier `panel_dx.cpp` : `PS3BASE_PRESENT_MODE`,
`PS3BASE_PRESENT_IMAGES`, logs `presentmode: requested/got/images` +
`present_wait_us p50/p95/max`) ; `frames-hist-2332.json` (`commit 26b5b47b`,
sonde par sentinelle seule, `frames.bin GFRM1`).

⇒ `--probe frames-hist` **appariable** (contrairement à `presentmode-0012`
sans sonde) : deux bras avec `sessionframes`/`GOWA_FRAMES_HIST`, p99
A-vs-B sur `frames.bin` (jamais `log-averaged`).

## Commande de session complète (dry-run d'abord)

```sh
cd /root/Dev/ps3/moteur/ps3base2   # scripts/xbox-fair-ab-session.sh vert : XBOX_IMMUT=0 si l'arbre a des modifs non commitées de l'exécutant

# 0) dry-run sans contact (mêmes variables + --dry-run) — à faire en premier :
XBOX_IMMUT=0 OUT=/root/Dev/ps3/xbox-proof/fair-session-presentmode-hist-0157 \
  A_SRC=smb:_candidates/gta/frames-hist-2332.dll \
  A_MD5=fbb1c43f067fded4ce823aa051a0584a A_SIZE=63591936 EXPECT_A_ID=frames-hist-2332 \
  B_MD5=1bc80a0597e25654285b469fcd786066 B_SIZE=63594496 EXPECT_B_ID=presentmode-hist-0157 \
  BUDGET=480 \
  scripts/xbox-fair-ab-session.sh --dry-run --presentmode --probe frames-hist --order BA \
  smb:_candidates/gta/presentmode-hist-0157.dll presentmode-hist-0157

# 1) session réelle (BA, 480 s, même prise de verrou ; sans --dry-run) :
XBOX_IMMUT=0 OUT=/root/Dev/ps3/xbox-proof/fair-session-presentmode-hist-0157 \
  A_SRC=smb:_candidates/gta/frames-hist-2332.dll \
  A_MD5=fbb1c43f067fded4ce823aa051a0584a A_SIZE=63591936 EXPECT_A_ID=frames-hist-2332 \
  B_MD5=1bc80a0597e25654285b469fcd786066 B_SIZE=63594496 EXPECT_B_ID=presentmode-hist-0157 \
  BUDGET=480 \
  scripts/xbox-fair-ab-session.sh --presentmode --probe frames-hist --order BA \
  smb:_candidates/gta/presentmode-hist-0157.dll presentmode-hist-0157
```

Choix imposés par le paquet : B=`presentmode-hist-0157` (sonde+levier),
A=`frames-hist-2332` via override `A_SRC/A_MD5/A_SIZE/EXPECT_A_ID`
(sinon `--probe` refuse car A=`c36ba73b` est sans sonde),
`--presentmode` (déploie la coquille `Grove-presentmode-0012.exe` en
`gta-unif` seul), ordre **BA**, budget **480 s**. Sources `smb:` seules
(flux NAS→partage, jamais de copie >50 Mo sur noext, aucun `http.server`).

## Séquence exacte (ce que le script fair fait, en ordre)

1. **Audit partage d'abord** : `scripts/xbox-share-audit.sh` (lecture
   seule, flux) — refuser de démarrer si ≠0. Vérifie `gta-unif` (+
   `lego-unif`, `local.privategrove.shell` si exposé) : md5/taille de
   `ps3base_uwp.dll` et `Grove.exe`, présence de `GROVE-DIRTY.txt`.
   Le script fair rejoue son propre préflight Grove en porte d'entrée.
2. **Garde de tour + verrou** : `turn_guard_check gta` avant `flock -n`
   (fd9) et tout contact console/SMB ; refus tracé = arrêt propre.
3. **Préflight Grove.exe officiel** : md5 relu en flux de
   `gta-unif/Grove.exe` doit valoir `8014db23349261421a3bf6720441d8f1`
   (295 424 o), `GROVE-DIRTY.txt` absent ; écart ⇒ marqueur + exit 3,
   rien lancé (`GROVE-EXE-REF.md`/`GROVE-EXE-PREFLIGHT.md`).
4. **Sauvegarde de l'origine hors partage** : `grove_pm_deploy` exige
   `GROVE_ORIG=/root/Dev/ps3/artifacts/gta/Grove.exe.orig-8014db23`
   (durable, hors `/tmp`) md5/taille prouvés `8014db23…`/295424 **avant
   tout put** ; absente ⇒ récupérée en flux depuis le partage puis
   prouvée, sinon refus (2) **sans aucun put**. ⛔ **État au 13/12 :
   cette sauvegarde est ABSENTE sur noext** (`ls` + `md5sum` : introuvable)
   — le script la créera au premier `--presentmode` depuis le partage
   officiel (étape 3 prouvée juste avant), mais l'exécutant doit la
   vérifier présente/prouvée avant de lancer, jamais la deviner.
5. **Déploiement EXE+DLL** : coquille candidate `Grove-presentmode-0012.exe`
   (`fa0ce0c4…`, 296 960 o, flux `_candidates/gta`→`gta-unif/Grove.exe`,
   `GROVE_TOUCHED=1` armé dès la 1re tentative) puis relecture prouvant
   `fa0ce0c4…` ; porte d'entrée DLL : `c36ba73b` exigée sur le partage
   (md5 relu en flux) avant les manches. Manche B : DLL candidate
   déployée en flux NAS→`ps3base_uwp.dll`, md5/taille relus avant
   lancement, build-id `presentmode-hist-0157` journalisé exigé ;
   manche A : `frames-hist-2332` idem, `sessionframes armed` exigé par
   manche (sinon manche refusée). Entre manches : restauration
   `c36ba73b` prouvée (voir §6).
6. **Session** : BA (B puis A), marche mesurée 60 s/manche
   (`ly-@0.20:62`, fenêtre `t_inj+5,20→+62,20`), captures **t0/t30/t60
   automatiques** (`$OUT/{A,B}/t0.png|t30.png|t60.png`, montage `shoot`
   `t0`→`sleep 30`→`t30`→`sleep 30`→`t60`) — **obligatoires** (voir §8).
7. **Restauration prouvée** : fin de session **et** `trap EXIT`
   (INT/TERM/HUP) : `grove_pm_restore` redépose `GROVE_ORIG` en flux
   (`put Grove.exe`) puis `grove_final_check` relit en flux md5+taille
   `8014db23…`/295424 ; DLL restaurée `c36ba73b` (`c36ba73beeb2…`,
   69 076 418 o) prouvée par md5 relu en flux, « aucun Grove » confirmé,
   sentinelle `sessionframes`+`env.txt` retirés. Tout écart ⇒
   `GROVE-DIRTY.txt` déposé + exit 3, verdict non prononcé.
8. **Vérification finale indépendante** (après tout rc, y compris 1/3) :
   `scripts/xbox-share-audit.sh` doit rendre **0** (Grove `8014db23…`,
   pas de marqueur) et `share_md5` DLL = `c36ba73b…`. ≠0 ⇒ ne pas
   relancer : restaurer l'origine hors partage (md5 prouvé), relire
   jusqu'à conformité, supprimer `GROVE-DIRTY.txt` à la main seulement,
   journaliser (`GROVE-EXE-PREFLIGHT.md` §Nettoyage dirty).

## Codes de retour attendus

Script fair (`xbox-fair-ab-session.sh`, en-tête « Codes retour ») :

| rc | Sens |
|---|---|
| 0 | session ok + verdict adopte/neutre/rejete (compteurs + crosscheck) |
| 1 | abort en cours (`die`, restauration tentée par le trap) |
| 2 | pré-contrôle refusé (rien touché ; en `--dry-run`, aucun contact) — p. ex. `--probe` sans override A, md5/taille incohérents, tour refusé, sauvegarde origine absente/non prouvée |
| 3 | restauration `c36ba73b` **ou** `Grove.exe 8014db23…` NON prouvée (alarme, `GROVE-DIRTY.txt` si EXE) — partage potentiellement dirty, **ne pas relancer** avant §6-8 |
| 4 | verdict invalide/indéterminé (build-id identiques, sonde non armée / `hist_source=log-averaged` interdit, fenêtre inéquitable, `DEVICE LOST`/crash) |

Audit (`xbox-share-audit.sh`) : 0 conforme ; 2 fichier manquant/auth SMB
absente ; 3 `Grove.exe`≠`8014db23…` ou `GROVE-DIRTY.txt` présent. **Règle :
ne démarrer que sur audit 0, et exiger audit 0 en sortie.**

## Ce que la session prouve

Compteurs juges (log B, fenêtre 600 présentations) :
`presentmode: requested/got/images` + `present_wait_us p50/p95/max`,
comparés à `wait_ms` (lignes `framebudget:` si présentes dans le log,
sinon `n/a` — jamais estimé) et aux buckets/histogramme par image des
deux bras (`frames.bin` : part ≥4 vb / ≥50 ms, `hist_50_66_7`, p99).

| Issue | Lecture |
|---|---|
| **`present_wait_us` ≈ `wait_ms`** (corrélation p95/max, même fenêtre) | **La swapchain fait rater le tick** : l'image prête attend dans `Present`. Si en plus B fait baisser `present_wait_us` p95/max, `wait_ms` et les buckets ≥50 ms (avec `got` conforme à `requested`, appels `PS3BASE_PRESENT_MODE`/`IMAGES` effectifs) ⇒ levier efficace. |
| **`present_wait_us` ≪ `wait_ms`** (attente ailleurs, p. ex. réveil grille/timer) | Swapchain disculpée : le retard se joue hors `Present` (réveil/tick), journaliser l'écart — jamais conclure « présentmode inutile » sans ce rapport. |
| `present_wait_us` ≈ 0 / absent du log B | Levier non levé ou instrument mort ⇒ session invalide, pas un verdict. |

## Captures t0/t30/t60 + verdict tearing : OBLIGATOIRES

Défaut du levier = `Immediate` (`SyncInterval 0`) : risque de **tearing**
documenté au JSON (« verdict tearing Immediate », `GROVE-EXE-REF`).
Avant tout verdict d'adoption, comparer les captures des deux manches :

```sh
python3 /root/Dev/ps3/xbox-proof/scripts/xbox-capture-diff.py \
  --a <OUT_A> --b <OUT_B> --out capture-diff.md [--json r.json]
```

- verdicts tool : `identique` (RMSE=0), `acceptable` (PSNR ≥35 dB,
  RMSE ≤8), `divergent` (PSNR <25 dB / RMSE >20 / >10 % pixels /
  magenta ≥0,5 % / noir ≥90 %).
- **`divergent` ⇒ levier invalidé** (même si `present_wait_us` prouve la
  swapchain) ; noter explicitement toute irrégularité d'intervalles
  (`present_wait_us` p95/max + buckets) en plus du diff statique.
- Fidélité : runtime seulement, jamais le rendu (mêmes flips/draws ;
  `draws/flip` = contrôle/alerte >25 %, jamais motif d'invalidité).

## Trois façons dont cette session peut laisser le partage dirty

1. **Coquille non restaurée** : `put Grove.exe` refusé/partiel, ou
   `GROVE_ORIG` absente/non prouvée au déploiement, ou restauration
   `grove_pm_restore` non prouvée (md5 ≠ `8014db23…`) ⇒ partage sur la
   coquille candidate `fa0ce0c4…`.
2. **DLL non restaurée** : put partiel de `ps3base_uwp.dll`, ou kill
   du script entre déploiement et restauration avant que le `trap EXIT`
   ait pu prouver `c36ba73b` (relecture illisible/expire) ⇒ partage sur
   `presentmode-hist-0157` ou `frames-hist-2332`.
3. **Marqueur/sentinelles résiduels** : `GROVE-DIRTY.txt` déposé mais
   coquille restaurée ensuite sans suppression manuelle journalisée,
   ou sentinelle `sessionframes`/`env.txt` laissée (crash avant purge
   de tête de manche suivante) ⇒ la session suivante arme/mesure à tort.

**Vérification finale qui l'empêche** : `grove_final_check` + restauration
DLL prouvée en fin de session **et** rejouée en `trap EXIT`, puis
`xbox-share-audit.sh` indépendant devant rendre **0** (`Grove.exe`
`8014db23…`/295424, DLL `c36ba73b…`, aucun marqueur) — tout rc ≠0 laisse
`GROVE-DIRTY.txt` et interdit tout nouveau lancement jusqu'à restauration
manuelle prouvée (origine hors partage, relecture jusqu'à conformité,
suppression du marqueur à la main, journal).

## Règle de tour (rappel)

Nouvelle session GTA seulement si **une autre équipe (LEGO/forge) a pris
la console et rendu `free` depuis** la dernière session GTA, **ou
console libre ≥5 min** (`TURN-RULES.md`, garde
`scripts/xbox-turn-guard.sh` avant verrou `flock` et tout contact
console/SMB). Override supprimé : jamais de `console-turn-override`,
aucun retry/`flock` bouclé ni rafle du tour — refus tracé dans
`console-events.log`, arrêt propre.

**Garde-fous** : aucun run dans cette préparation ; flux SMB seuls, rien
>50 Mo sur noext, aucun `http.server` ; jamais `lego-unif` ni le paquet
`local.privategrove.shell` (GTA 0.8.282), `gta-unif` seul.

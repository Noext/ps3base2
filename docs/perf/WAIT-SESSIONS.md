# WAIT-SESSIONS — sessions des leviers d'attente (préparation, aucun run)

Prémisse `STALL-TIMING` (`4224751e`) : les ≥4 vb (318/1 187, 26,8 % de la
fenêtre `ly-` +5,2→+62,2 s, n=1 187 — **fenêtre de marche**, pas le log entier
4 173 ; 359/4 173 = 8,6 % sur B entier, ancien chiffre dilué par boot/menus) **ne sont pas du travail** —
draw 24,3 ms et submit 0,59 ms identiques aux 3 vb (24,5 / 0,62 ms), top1
12,1 ms des deux côtés, anti-corrélation lag1 −0,30, aucune périodicité,
aucun événement corrélé. L'image est prête et attend le tick suivant : les
sessions ci-dessous cherchent **pourquoi le tick est manqué**, pas « ce qui
coûte » (`WAIT-VS-DRAW` corrigé 13/12 : en marche, draw 3 vb = 347/1 187 =
**29,2 %**, attente ≥4 vb = **26,8 %**, 2 vb = 37,0 % seulement — attente
≈ draw en nombre, plus visible). Format
**mécanisme** (`WAIT-DECISION-TREE.md`) — une session BA (2 manches,
≈380–480 s, `BUDGET=480`), sans ABBA ni `--require-aa` ; le compteur du
levier juge en une session, `fps`/`spikes/min` ne tranchent pas.

**Seuil de référence (`REFERENCE-BAND` `190e3368`, n=4 frames).** |Δmoy|
≤4,6 ms (1 paire) = bruit. Gap moyen de la fenêtre de marche ci-dessus :
**48,0 ms**, contre **42,12 ± 1,67 ms** sur les quatre manches de référence —
écart +5,88 ms, hors bande. Scène (marche contenue) ou build
(framebudget-hist) ? Question ouverte, à trancher avant de lire tout Δ de
session sur cette fenêtre.
`--dry-run` d'abord pour chaque commande (même commande + `--dry-run`).
Remplacer `<id>`/`<tag>` ne sert à rien : les commandes ci-dessous sont
exactes, md5 relus en flux le 13/12 (voir §Vérification NAS).

## Vérification NAS (flux, md5/taille relus)

Méthode : `smbclient //192.168.100.100/xbox-dev` (`_candidates/gta`),
`get <fichier> -` consommé en flux (md5 + taille comptés sur le flux,
**aucune DLL copiée sur noext, aucun serveur HTTP**), JSON relus en flux.

| Candidate | Fichier NAS | Taille relue (o) | md5 relu en flux | État |
|---|---|---:|---|---|
| `fifospin-2304` | `fifospin-2304.dll` | 63 580 160 | `f3d51dbf53a465121d4859496567a615` | **conforme** (JSON idem) |
| `timeres-2345` | `timeres-2345.dll` | 63 579 648 | `991bc91ee5dd92a6073ca64dfcfb3ab4` | **conforme** (JSON idem) |
| `presentmode-0012` | `presentmode-0012.dll` | 67 834 391 | `fb2680f6cc7b189468cdcc0a5f836bde` | **conforme** (JSON idem) |
| `presentmode` (coquille) | `Grove-presentmode-0012.exe` | 296 960 | `fa0ce0c4def14dcd971fc8a228b050e7` | **conforme** (JSON idem) |
| `presentmode-hist-*` | — | — | — | **absent** (`ls *presentmode*` : seuls `presentmode-0012` + `Grove-presentmode-0012`) |
| `fifoprio-*` | — | — | — | **absent** (`ls *fifoprio*` vide, `_candidates/gta` et racine du partage) |
| `nopace-2342` | `nopace-2342.dll` (voir `VARIANT-NOPACE.md`, `perf/nopace` `ae114371`) | 68 606 719 | `b4da55494e15a3aba37e18b6c59e8c04` (flux bac = NAS = JSON, préflight gta OK) | **conforme, en réserve** (`ARTIFACTS-INDEX`) — discriminateur n°1 |

Commits (JSON NAS) : `fifospin-2304`=`3533c6b7`, `timeres-2345`=`49ae9664`,
`presentmode-0012`=`b2c2b742` sur `d785c146` ; base commune `76ae9448`
(= `c36ba73b`). `fifoprio` (non livré) : source prête, `5c58350c`
(`perf/fifoprio`, `fifoprio-wt`) — build + préflight + dépôt NAS restants.

## Sonde `--probe frames-hist` : non supportée par ces DLL

Chaînes cherchées en flux (ASCII + UTF-16LE) dans les DLL déployées :
`sessionframes`=0, `GOWA_FRAMES_HIST`=0, `env.txt`=0 sur les trois
(`fifospin` : `fifospin`×2 ; `timeres` : `wake_err_us`×1 ; `presentmode` :
`present_wait_us`×1). Témoin de méthode : `frames-hist-2332` porte les deux
chaînes (3× chacune). ⇒ **aucune session `--probe` appariable** pour ces
leviers : sessions mécanisme seul (log + `frames.bin` de base), preuve par
compteurs ci-dessous. Des combinés `-hist` existent pour d'autres leviers
(`framebudget-hist-0117`, `gridanchor-hist-0025`, `precreate-walk-hist-0126`,
`unifone-hist-2332`, `warmwalk-hist-0115`) — **aucun** pour `fifospin`,
`timeres`, `presentmode`, `fifoprio` : un `--probe` exigera un rebuild
combiné scellé.

## Commandes de session (format mécanisme, exactement)

```sh
cd /root/Dev/ps3/moteur/ps3base2   # scripts/xbox-fair-ab-session.sh (arbre de travail)

# 0) nopace-2342 — supprime l'attente de la grille 59,94 Hz (present dès prêt).
#    ⚠ captures obligatoires : hors grille ⇒ risque d'à-coups/tearing.
#    Kill-switch PS3BASE_NOPACE=0 = historique exact. Juge : ≥4 vb disparaissent ?
B_MD5=b4da55494e15a3aba37e18b6c59e8c04 B_SIZE=68606719 EXPECT_B_ID=nopace-2342 BUDGET=480 \
  scripts/xbox-fair-ab-session.sh --order BA \
  smb:_candidates/gta/nopace-2342.dll nopace-2342

# 1) fifospin-2304 — attente active bornée au flip (<1 ms de l'échéance vblank).
#    ⚠ préflight absent du JSON NAS : le rejouer (dll-preflight) AVANT lancement.
B_MD5=f3d51dbf53a465121d4859496567a615 B_SIZE=63580160 EXPECT_B_ID=fifospin-2304 BUDGET=480 \
  scripts/xbox-fair-ab-session.sh --order BA \
  smb:_candidates/gta/fifospin-2304.dll fifospin-2304

# 2) timeres-2345 — timeBeginPeriod(1) + sonde wake_err_us.
B_MD5=991bc91ee5dd92a6073ca64dfcfb3ab4 B_SIZE=63579648 EXPECT_B_ID=timeres-2345 BUDGET=480 \
  scripts/xbox-fair-ab-session.sh --order BA \
  smb:_candidates/gta/timeres-2345.dll timeres-2345

# 3) presentmode-0012 — mode/nombre d'images de présentation.
#    --presentmode déploie la COQUILLE Grove candidate dans la même session
#    (gta-unif seul : préflight md5 Grove.exe 8014db23349261421a3bf6720441d8f1/
#    295424 o avant/après, restauration prouvée, GROVE-EXE-REF.md) ;
#    captures t0/t30/t60 obligatoires (risque tearing, défaut Immediate).
B_MD5=fb2680f6cc7b189468cdcc0a5f836bde B_SIZE=67834391 EXPECT_B_ID=presentmode-0012 BUDGET=480 \
  scripts/xbox-fair-ab-session.sh --presentmode --order BA \
  smb:_candidates/gta/presentmode-0012.dll presentmode-0012
```

`fifoprio` : **pas de commande lançable** (paquet absent). Après build
scellé + préflight gta + dépôt NAS (`<id>.dll`/`<id>.json`, md5/taille relus
en flux), la session sera le même gabarit BA :

```sh
# FUTUR — ne lancer qu'avec le md5/taille réellement déposés sur le NAS :
B_MD5=<md5_JSON> B_SIZE=<taille_dir> EXPECT_B_ID=fifoprio-<id> BUDGET=480 \
  scripts/xbox-fair-ab-session.sh --order BA \
  smb:_candidates/gta/fifoprio-<id>.dll fifoprio-<id>
```

Chaque session : `--dry-run` d'abord (pré-contrôles seuls), puis la même
commande sans `--dry-run`. Verrou/verdict mécanisme inchangés ; md5 de la
DLL déployée relu en flux par le script avant chaque manche (`B_MD5`/
`B_SIZE` scellés ci-dessus — ne jamais deviner depuis le runbook).

## Tableau des sessions d'attente

| Candidate | Commande (bloc ci-dessus) | Durée | Compteur qui juge | Valeur attendue si le levier marche | Invalidation |
|---|---|---|---|---|---|
| `nopace-2342` | bloc 0 (`B_MD5=b4da5549…`, BA) | 480 s (BA) | lignes `nopace: presents=N waits=0 grid_us p50/max` (600 prés.) + part ≥4 vb / buckets ≥50 ms vs référence ; captures obligatoires | `waits=0` et ≥4 vb disparaissent ⇒ **la grille est la cause** du tick manqué ; si ≥4 vb persistent malgré `waits=0`, grille disculpée | à-coups/tearing aux captures ⇒ invalide comme levier (même si ≥4 vb↓) ; compteur partiel (pas de ligne dédiée) : ne jamais estimé |
| `fifospin-2304` | bloc 1 (`B_MD5=f3d51dbf…`, BA, sans `--probe`/sans `--presentmode`) | 480 s (BA) | `fifospin: spins=N sleeps=M` (fenêtres flips 60) + `wait_ms` (lignes `framebudget` si présentes, sinon `n/a` — jamais estimé) | `spins`↑ (attente active <1 ms effective), `sleeps` résiduels seuls loin de l'échéance ; `wait_ms`↓ sur les ≥50 ms | `spins`↑ mais `wait_ms`/buckets ≥50 ms inchangés ⇒ cause GPU/present, levier disculpé ; si `PS3BASE_FIFO_SPIN=0` reproduit l'historique, le spin est la seule variable |
| `timeres-2345` | bloc 2 (`B_MD5=991bc91e…`, BA) | 480 s (BA) | `wake_err_us` **p95/max** (aussi p50, n/tick) — famille `timer` de `xbox-mechanism.py`, parsée automatiquement | p95/max ↓ vs référence ±3 ms (≈3000 µs) observée sur `76ae9448` ; 3-vb ↓ | p95/max inchangés (≈±3 ms) ou n=0/absent ⇒ levier disculpé |
| `presentmode-0012` | bloc 3 (`B_MD5=fb2680f6…`, `--presentmode`, BA) | 480 s (BA, coquille incluse) | `presentmode: requested/got/images` + `present_wait_us` **p50/p95/max** (fenêtre 600) + `wait_ms` si présent | `present_wait_us`≈`wait_ms` ⇒ **la swapchain fait rater le tick** ; puis `present_wait_us` p95/max ↓, `wait_ms`↓, `got` conforme à `requested` | `present_wait_us`≈0 ⇒ disculpé ; `got`≠`requested` inexpliqué, tearing aux captures t0/t30/t60, ou coquille non restaurée (exit 3/GROVE-DIRTY) ⇒ session invalide |
| `fifoprio-<id>` ⛔ absent | gabarit futur ci-dessus (md5 à sceller) | 480 s (BA) | priorité effective `fifoprio: prio=… set=… get=… off=…` + `fifoprio 5s: idle_sleeps … spin_hits … spin/sleep …` (résidu FIFO/`gap−draw`) | `prio=15` (TIME_CRITICAL) `set=ok get=15 off=0` ; `idle_sleeps/s`↓ sur les ≥50 ms, résidu ↓ | `set=FAIL`/`get=-1`, `idle_sleeps` inchangé, ou priorité posée sans effet sur `wait` ⇒ disculpé |

Lecture des compteurs : `timeres` est parsée par `xbox-mechanism.py`
(famille `timer`, `wake_err_us n/p95/max`) ; `fifospin`/`presentmode`/
`fifoprio` se lisent directement dans le log de manche (lignes ci-dessus) —
absence = `n/a`, jamais estimée. `wait_ms` n'existe que si des lignes
`framebudget:` sont dans le log (sonde `framebudget-0014`, absente de ces
DLL) : sinon le juge reste le compteur propre du levier + buckets
`gap >50 ms` de `frames.bin`/repli log.

## Ordre des discriminateurs (pourquoi le tick est manqué)

Image prête, tick raté : chaque session lève **une** cause possible du
raté. Gains **non additifs** — une cause confirmée retire des images aux
autres. Ordre imposé :

1. **`nopace-2342`** (prêt, en réserve) — supprime l'attente de grille.
   Si les ≥4 vb disparaissent, **la grille est la cause** ; s'ils
   persistent (`waits=0`), la grille est disculpée. ⚠ Risque d'à-coups :
   captures obligatoires, tearing = levier invalidé. Kill-switch
   `PS3BASE_NOPACE=0` (= historique exact).
2. **`fifoprio`** ⛔ (source `5c58350c`, **paquet absent**) — réveil du
   thread FIFO (TIME_CRITICAL) : `idle_sleeps`↓ + `wait`↓ accuse un
   réveil tardif/preempté. À ordonnancer seulement après build scellé +
   préflight + dépôt NAS relus en flux. Kill-switch
   `PS3BASE_FIFO_PRIO=0` (sentinelle `LocalState\fifoprio_off`).
3. **`presentmode-0012`** (prêt, session plus lourde) — swapchain :
   `present_wait_us`≈`wait_ms` accuse la swapchain de faire rater le
   tick. Exige le swap de coquille `gta-unif`, risque tearing (Immediate),
   captures t0/t30/t60. Kill-switch `PS3BASE_PRESENT_MODE=0`.
4. **`gridanchor-0011` / `timeres-2345`** (prêts) — précision/dérive du
   réveil : `err_us` p95/max≈`wait_ms` (dérive de grille) ou
   `wake_err_us` grand (résolution timer) accusent ; déjà petits ⇒
   disculpés. `fifospin-2304` (prête, préflight à rejouer) en réserve :
   `spins/sleeps` tranche le réveil actif, kill-switch
   `PS3BASE_FIFO_SPIN=0` ; `timeres` kill-switch `PS3BASE_TIMER_RES=0`.

Si 1 disculpe la grille et 2–3 restent négatifs (compteurs bougés, `wait`
inchangé), le tick manqué n'est ni grille, ni réveil FIFO, ni swapchain :
revisiter la prémisse avant tout nouveau levier.

## Absents / non lançables (ne pas ordonnancer)

- **`fifoprio-*` : aucun paquet sur le NAS** (ni DLL ni JSON, racine du
  partage incluse). Source prête (`fifoprio-wt`, `perf/fifoprio`,
  `5c58350c` : TIME_CRITICAL sur le seul thread FIFO, compteurs
  `fifoprio:`/`fifoprio 5s:`) — build + préflight + dépôt requis.
- **`presentmode-hist-*` : absent** (seuls `presentmode-0012.dll/.json` et
  la coquille `Grove-presentmode-0012.exe/.json` existent).
- **DLL sans sonde `sessionframes`** : `fifospin-2304`, `timeres-2345`,
  `presentmode-0012` (preuve §Sonde) — `--probe frames-hist` impossible
  sans rebuild combiné scellé ; ne pas présenter une session `--probe`
  qui mourrait sur « sessionframes armed » absent en manche B.
- **`fifospin-2304` : préflight absent du JSON NAS** — à rejouer
  (`dll-preflight`, profil gta) avant lancement ; md5/taille/commit du
  JSON, eux, sont présents et relus conformes ci-dessus.

## Seuils, tour, reste inexpliqué

**Bruit (`REFERENCE-BAND` `190e3368`, n=4).** 1 paire : |Δmoy| ≤4,6 ms,
|Δp99| ≤25,7 ms, |Δp99,9| ≤91 ms = bruit ; spikes hors ÷1,75/×1,75 (ABBA
÷1,49). **Le max n'est jamais un critère.** Référence contemporaine
obligatoire (A `frames-hist`, ABBA) — sans elle, session invalide.

**Tour (`TURN-RULES`).** Nouvelle session GTA seulement si autre équipe a
rendu `free` depuis, ou console libre ≥5 min. Override supprimé, jamais
de retry/boucle ni de rafle : verrou pris = arrêt propre.

**Inexpliqué.** Les 8,6 % de stalls à 4–8 vb en début de fenêtre
(359/4 173 B, 14,9–141,4 ms individuels) et l'absence de cause
événementielle (`SLOWCREATE` 0, `shader dumped` sans lien, uploads/`fs`
égaux des deux classes) : aucun compteur actuel ne prédit le tick raté.

**Fidélité/garde-fous** : runtime seulement, jamais le rendu (mêmes flips,
mêmes draws) ; `presentmode` touche la coquille `gta-unif` seule, jamais
`local.privategrove.shell` ni `lego-unif` (`GROVE-EXE-REF.md`). Flux seuls,
rien >50 Mo sur noext, aucun `http.server`, aucun run dans cette préparation.

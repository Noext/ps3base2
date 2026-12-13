# WAIT-SESSIONS — sessions des leviers d'attente (préparation, aucun run)

Prémisse `WAIT-VS-DRAW` (session 01:48) : les images à **≥4 vb (8,6 %)**
sont de vraies stalls d'attente (43–118 ms) ; le draw explique les **3 vb
(18 %)**. Cette fiche prépare les sessions des leviers d'attente prêts ou en
build : **format mécanisme** (`WAIT-DECISION-TREE.md`) — une session BA
(2 manches, ≈380–480 s, `BUDGET=480`), sans ABBA ni `--require-aa` ; le
compteur du levier juge en une session, `fps`/`spikes/min` ne tranchent pas.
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
| `fifospin-2304` | bloc 1 (`B_MD5=f3d51dbf…`, BA, sans `--probe`/sans `--presentmode`) | 480 s (BA) | `fifospin: spins=N sleeps=M` (fenêtres flips 60) + `wait_ms` (lignes `framebudget` si présentes, sinon `n/a` — jamais estimé) | `spins`↑ (attente active <1 ms effective), `sleeps` résiduels seuls loin de l'échéance ; `wait_ms`↓ sur les ≥50 ms | `spins`↑ mais `wait_ms`/buckets ≥50 ms inchangés ⇒ cause GPU/present, levier disculpé ; si `PS3BASE_FIFO_SPIN=0` reproduit l'historique, le spin est la seule variable |
| `timeres-2345` | bloc 2 (`B_MD5=991bc91e…`, BA) | 480 s (BA) | `wake_err_us` **p95/max** (aussi p50, n/tick) — famille `timer` de `xbox-mechanism.py`, parsée automatiquement | p95/max ↓ vs référence ±3 ms (≈3000 µs) observée sur `76ae9448` ; 3-vb ↓ | p95/max inchangés (≈±3 ms) ou n=0/absent ⇒ levier disculpé |
| `presentmode-0012` | bloc 3 (`B_MD5=fb2680f6…`, `--presentmode`, BA) | 480 s (BA, coquille incluse) | `presentmode: requested/got/images` + `present_wait_us` **p50/p95/max** (fenêtre 600) + `wait_ms` si présent | `present_wait_us` p95/max ↓, `wait_ms`↓ ; `got` conforme à `requested` | `present_wait_us`≈0 ⇒ disculpé ; `got`≠`requested` inexpliqué, tearing aux captures t0/t30/t60, ou coquille non restaurée (exit 3/GROVE-DIRTY) ⇒ session invalide |
| `fifoprio-<id>` ⛔ absent | gabarit futur ci-dessus (md5 à sceller) | 480 s (BA) | priorité effective `fifoprio: prio=… set=… get=… off=…` + `fifoprio 5s: idle_sleeps … spin_hits … spin/sleep …` (résidu FIFO/`gap−draw`) | `prio=15` (TIME_CRITICAL) `set=ok get=15 off=0` ; `idle_sleeps/s`↓ sur les ≥50 ms, résidu ↓ | `set=FAIL`/`get=-1`, `idle_sleeps` inchangé, ou priorité posée sans effet sur `wait` ⇒ disculpé |

Lecture des compteurs : `timeres` est parsée par `xbox-mechanism.py`
(famille `timer`, `wake_err_us n/p95/max`) ; `fifospin`/`presentmode`/
`fifoprio` se lisent directement dans le log de manche (lignes ci-dessus) —
absence = `n/a`, jamais estimée. `wait_ms` n'existe que si des lignes
`framebudget:` sont dans le log (sonde `framebudget-0014`, absente de ces
DLL) : sinon le juge reste le compteur propre du levier + buckets
`gap >50 ms` de `frames.bin`/repli log.

## Ordre recommandé (par nombre d'images visées)

Les quatre leviers se disputent **le même vivier** : les 8,6 % d'images
≥4 vb (stalls d'attente 43–118 ms). Gains **non additifs** — une hypothèse
confirmée retire des images aux autres. Ordre par directness sur ce vivier
et readiness :

1. **`fifospin-2304`** (prêt, préflight à rejouer) — vise directement le
   réveil tardif au flip, cause des trous 40–64 ms documentés ; `spins/
   sleeps` tranche en une session BA. Kill-switch `PS3BASE_FIFO_SPIN=0`.
2. **`timeres-2345`** (prêt, officielle) — même vivier par la précision du
   réveil (±3 ms) ; effet borné à la résolution timer 1 ms, `wake_err_us`
   p95/max en juge direct. Kill-switch `PS3BASE_TIMER_RES=0`.
3. **`presentmode-0012`** (prêt, session plus lourde) — vivier par la file
   de présentation ; ne passe qu'après disculpation spin/timer, car il
   exige le swap de coquille et porte le risque tearing (Immediate).
   Kill-switch `PS3BASE_PRESENT_MODE=0` (= historique SyncInterval 1/Fifo).
4. **`fifoprio`** ⛔ (source `5c58350c`, **paquet absent**) — même vivier
   par la priorité du thread FIFO ; à ordonnancer seulement après build
   scellé + préflight + dépôt NAS relus en flux. Kill-switch
   `PS3BASE_FIFO_PRIO=0` (sentinelle `LocalState\fifoprio_off`).

Si 1+2 disculpent le réveil (compteurs bougés, `wait` inchangé), le vivier
≥4 vb bascule vers present/GPU : `presentmode` (3) devient la session
prioritaire, `fifoprio` (4) reste subordonné à sa livraison.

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

**Fidélité/garde-fous** : runtime seulement, jamais le rendu (mêmes flips,
mêmes draws) ; `presentmode` touche la coquille `gta-unif` seule, jamais
`local.privategrove.shell` ni `lego-unif` (`GROVE-EXE-REF.md`). Flux seuls,
rien >50 Mo sur noext, aucun `http.server`, aucun run dans cette préparation.

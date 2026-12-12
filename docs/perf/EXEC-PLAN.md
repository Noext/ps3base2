# EXEC-PLAN — file de sessions Xbox (décisions superviseur du 12/12, sur `76ae9448`)

Script : `/root/Dev/ps3/xbox-proof/scripts/xbox-fair-ab-session.sh`.
A fixe = `c36ba73b` (= `76ae9448`, md5 `c36ba73beeb2ce327c031a3249c4a6ff`,
69 076 418 o) ; chaque B = **un levier seul** sur `76ae9448` (jamais base76),
source `smb:_candidates/gta/<id>.dll` (`smbclient //192.168.100.100/xbox-dev`,
auth `/root/.config/xbox-smb-rw.auth`), déployée en flux, md5 relu avant
chaque manche.

## Protocole (12/12)

- **ABBA en une session**, budget **960 s** (4 manches A1 B1 B2 A2,
  `--order ABBA`).
- Fenêtre `ly-@0.20:62` (vpad figé ci-dessous) : **mêmes entrées aux mêmes
  timings** pour A et B, purge des caches avant chaque manche.
- **Restauration `c36ba73b` prouvée** (md5 relu en flux) après chaque manche
  (trap EXIT ; exit 3 = alarme : restaurer à la main, ne pas relancer).
- `draws/flip` = **contrôle de comparabilité, alerte à 25 %** — ce n'est plus
  une porte : au-delà, signaler et juger avec prudence.
- **Verdict par image**, à côté du fps : `% ≥50 ms`, nombre d'images
  ≥50 ms, nombre d'images ≥100 ms, `p99`, `max`.
- **Seuil d'adoption** : Δfps ≥5 % apparié (IC excluant 0) **et** images
  ≥50 ms en baisse ≥30 % (ou 0 des deux côtés).
- **Dérive** : A1↔A2 et B1↔B2 ≤4 %.
- **Alerte** : manche de référence >5 % sous la médiane des références
  connues (session 0 A/A et sessions précédentes) — manche A anormale :
  signaler, ne pas lire comme un effet.

Mesures qui fondent le protocole (12/12, `TRIAGE.md`) : le taux ≥50 ms de la
référence varie de 2,2 à 12,5 % entre sessions ; `pollless` : ≥50 ms 1,09 %
(B) vs 1,88–2,20 % (réf. A/A), fps +15 % observé − ~9 % de biais d'ordre
≈ +6 %, paire appariée invalide (draws/flip −14,2 %) ⇒ ABBA même session.

Préparation (1 fois, avant la session 0) :

```sh
printf 'ly-@0.20:62\n' > /root/Dev/ps3/xbox-proof/vpad-frozen.txt   # vpad figé, réutilisé partout
```

## Session 0 — A/A témoin `witness-1950` (ABBA, obligatoire)

```sh
FAIR_VPAD_FILE=/root/Dev/ps3/xbox-proof/vpad-frozen.txt \
/root/Dev/ps3/xbox-proof/scripts/xbox-fair-ab-session.sh --aa --order ABBA \
  smb:_candidates/gta/witness-1950.dll aa
```

B témoin figé (`witness-1950`, md5 `078a9bb5926204a7d0c6e8a62d18beab`,
63 578 112 o, même code que A). En ABBA même session, mesure le **biais
résiduel après correction par l'encadrement** et le bruit des métriques par
image ; produit `aa-noise.json` = seuil de significativité des sessions
suivantes. Pré-requis : `--dry-run` exit 0, verrou `free (forge …)`.
Succès : exit 0 + verdict `pas-de-biais`/`bruit-mesure` ; sinon refaire avant
de mesurer.

## Sessions 1–4 (ordre superviseur du 12/12)

Commun : session 0 valide, `--require-aa --order ABBA`, même
`FAIR_VPAD_FILE`, budget 960 s, `--dry-run` d'abord (exit 2 = md5/size
illisibles, rien touché). **Adoption** = seuil ci-dessus (Δfps ≥5 % IC∌0 et
≥50 ms ↓≥30 % ou 0/0), dérive ≤4 %, preuve pixel de la classe passée
(a = P0 ; b = P1 en session ; c/c* = P2 **avant** le verdict fps ; d = P3).
Manche de référence >5 % sous la médiane des références connues ou
draws/flip au-delà de 25 % = alerte, pas rejet automatique. Dossier de
session archivé dans `sessions/AAAAMMJJ-HHMM-<tag>` **avant** la session
suivante (le script réécrit le sien). Build-id `unversioned` au log =
session invalide d'avance (smoke-tester avant tout A/B dans ce cas).

### S1 — `pollless-2120` (polls wgpu supprimés ; confirmation)

```sh
AA_NOISE_FILE=/root/Dev/ps3/xbox-proof/fair-session-aa/aa-noise.json FAIR_VPAD_FILE=/root/Dev/ps3/xbox-proof/vpad-frozen.txt \
B_MD5=530358f9fac90480e67323bd9fa987f2 B_SIZE=63578624 EXPECT_B_ID=pollless-2120 \
/root/Dev/ps3/xbox-proof/scripts/xbox-fair-ab-session.sh --require-aa --order ABBA smb:_candidates/gta/pollless-2120.dll pollless-2120
```

- Remplace `pollless-1927` (même `9487ca86`, restrip `--strip-all` sans queue
  COFF ; 1927 retirée, ne pas tester).
- Preuve pixel : classe **a** → P0. Kill-switch `PS3BASE_POLL_CHUNK=0`
  (résidu `poll_boundary()` aux frontières chunk/frame : retour base
  approximatif).
- Succès : Δfps ≥5 % (IC∌0) et ≥50 ms ↓≥30 % (ou 0/0), dérive ≤4 %.
- Rejet : deadlock/fence bloquée, DEVICE LOST, seuil non atteint.

### S2 — `submitbatch2-2126` (1 `QueueSubmit`/trame)

```sh
AA_NOISE_FILE=/root/Dev/ps3/xbox-proof/fair-session-aa/aa-noise.json FAIR_VPAD_FILE=/root/Dev/ps3/xbox-proof/vpad-frozen.txt \
B_MD5=8784aeb0d12126728ae08637f74d6c3d B_SIZE=63579648 EXPECT_B_ID=submitbatch2-2126 \
/root/Dev/ps3/xbox-proof/scripts/xbox-fair-ab-session.sh --require-aa --order ABBA smb:_candidates/gta/submitbatch2-2126.dll submitbatch2-2126
```

- Classe **c*** → P2 **avant** toute session ; tout écart = rejet.
  Kill-switch `PS3BASE_SUBMIT_BATCH=0` (off prouvé = historique).
- Succès : submits/trame ↓, `submit_span` ↓, Δfps ≥5 % IC∌0, ≥50 ms ↓≥30 %,
  P2 passe.
- Rejet : ordre de rendu faux (captures), tout écart P2, DEVICE LOST.

### S3 — `unifone-2206` (bloc uniforme contigu par draw)

```sh
AA_NOISE_FILE=/root/Dev/ps3/xbox-proof/fair-session-aa/aa-noise.json FAIR_VPAD_FILE=/root/Dev/ps3/xbox-proof/vpad-frozen.txt \
B_MD5=7fef010b685f931426d3c6fe3d5e51d0 B_SIZE=63579136 EXPECT_B_ID=unifone-2206 \
/root/Dev/ps3/xbox-proof/scripts/xbox-fair-ab-session.sh --require-aa --order ABBA smb:_candidates/gta/unifone-2206.dll unifone-2206
```

- Classe **c** → P2 avant verdict fps. Kill-switch `PS3BASE_UNIF_ONE=0` =
  historique exact (4 reserves/copies par bloc).
- Succès : ligne `unifone:` avec reserves ≈ draws et directes = 0, Δfps ≥5 %
  IC∌0, ≥50 ms ↓≥30 %, P2 passe.
- Rejet : tout écart P2 (offset/alignement), DEVICE LOST.

### S4 — `statememo-2023` (bind group + VB/IB memoïsés)

```sh
AA_NOISE_FILE=/root/Dev/ps3/xbox-proof/fair-session-aa/aa-noise.json FAIR_VPAD_FILE=/root/Dev/ps3/xbox-proof/vpad-frozen.txt \
B_MD5=bec0359fa4ea988612d410bc2b90b07d B_SIZE=63579648 EXPECT_B_ID=statememo-2023 \
/root/Dev/ps3/xbox-proof/scripts/xbox-fair-ab-session.sh --require-aa --order ABBA smb:_candidates/gta/statememo-2023.dll statememo-2023
```

- Classe **b** → P1 en session (`xbox-capture-diff.py`, 0 px différent hors
  bruit témoin S0 ; contre-épreuve `PS3BASE_STATE_MEMO=0`).
- Succès : ligne `statememo: saved …` croissant en scène, draw médian ↓,
  Δfps ≥5 % IC∌0, ≥50 ms ↓≥30 % (ou 0/0), P1 passe.
- Rejet : saved = 0 (mémo inopérant), artefact visuel sur captures, P1 ≠ 0.

## Réserve — vague 2

Kill-switch = variable d'environnement (`=0` coupe le levier), vérifié en
source et en DLL (`KILLSWITCH-AUDIT.md`, branche `docs/killswitch-audit`) ;
`fifospin`/`finishgate` lus en source (branches `perf/fifospin`,
`perf/finishgate`). Avant toute session : `--dry-run` exit 0, build-id lu
≠ `unversioned`, preuve pixel de la classe passée d'abord, protocole
ci-dessus (960 s, verdict par image, seuil Δfps/≥50 ms).

| Candidate | Kill-switch | Classe / preuve | Notes |
|---|---|---|---|
| `texmemo2-2134` (md5 `a0e5b18b887ac0864abfeba05ebeb16e`, 63 581 184 o) | `PS3BASE_TEX_MEMO=0` | c → P2 avant fps | off documenté (résidu : 1 ligne de log non gatée) ; voisin de S4 statememo — un seul mémo bind en pile |
| `vslots2-2156` (md5 `aaa60b325a92d8cdba8f253f7ea78617`, 63 578 624 o) | `PS3BASE_VSLOTS=0` | c → P2 avant fps | off documenté (résidu : compteurs) ; cumulable avec texmemo2 si disjoints |
| `ringbatch-2137` (md5 `dfbdea2cc987ada3576cce93fe6f2798`, 63 579 648 o) | `PS3BASE_RING_BATCH=0` | c → P2 avant fps | off prouvé = flush historique |
| `earlypresent-2040` (md5 `8a39852423a882f6ccc100612dd0c8a2`, 63 579 648 o) | `PS3BASE_EARLY_PRESENT=0` | d → P3 avant fps | off prouvé = ordre de base |
| `sublock-2140` (md5 `bab27c6075bfd51e7df4194071e5a2f7`, 63 579 136 o) | `PS3BASE_2VB_LOCK=0` | d → P3 avant fps | reportée : latence ajoutée ≤16,7 ms, aucun travail en moins ; requalifier seulement si gigue de cadence prouvée dominante |
| `procprio-2117` (md5 `0d3dcac122f2f3afe937a8d64a260b82`, 63 579 136 o) | `PS3BASE_PROC_PRIO=0` ou sentinelle `LocalState\procprio_off` | a → P0 | off prouvé (aucun `SetPriorityClass`) |
| `guestprio` | `PS3BASE_GUEST_PRIO=0` ou sentinelle `LocalState\guestprio_off` | a → P0 | **aucune DLL sur le NAS** : construire/déposer avant tout test ; kill-switch documenté en code |
| `fifospin` | `PS3BASE_FIFO_SPIN=0` | à fixer au dépôt | branche `perf/fifospin` (`3533c6b7`, spin borné sur l'échéance vblank) ; DLL à déposer/vérifier sur le NAS avant lancement |
| `finishgate` | `PS3BASE_FINISH_GATE=0` (= historique exact) | à fixer au dépôt | branche `perf/finishgate` (`c4329807`, Finish de chunk gaté) ; DLL à déposer/vérifier sur le NAS avant lancement |

## À retirer / écartées (rien supprimé du NAS)

- **Rejetées** : `chunk800-1807` (−4 % ; `chunk0-2050`/`chunk1600-1812`
  prédits ≤ pire), `interleave-1720` (rejet provisoire), `vtxoffload-1916`
  (rejetée, doublon d'`interleave`).
- **Remplacée** : `pollless-1927` → `pollless-2120` (même `9487ca86`,
  restrip `--strip-all` sans queue COFF). Ne pas tester 1927.
- **win32** (crash boot prouvé) : `texthreads-1811` (`fdb55195`) et
  `e458dfb0-2026-12-12` ppuprio (`64877ba5` ; rebuild posix =
  `ppuprio-posix-2041`). Reconstruire posix ou rien.
- **Doublons / unversioned** : `asyncpipe-1931` = `asyncpipe-posix-2043`
  (`698af0d8` ; l'extracteur lit « unversioned », chaîne bien présente —
  smoke-test avant tout A/B, sinon session invalide d'avance) ;
  `vtxcache2-1839` sans JSON complet, neutre déjà jugée ;
  `flipdecouple-1656` rejeté (−15,6 %) ;
  `precreate-probe-2021`/`precreate-1711d` remplacées.
- **Hors `76ae9448`** (absentes de la base, non livrables) : `guard`/
  `guardless`, `passes`, `crossflush`, `submitbatch` v1, `encoderreuse`,
  `flushless`.
- **tgz** (`wgpu-native-unifone`, `guestprio-*`, `out-gta-unifone`,
  `clearless-tree`) : pas des candidates, hors périmètre.
- Non ordonnancées par la décision du 12/12 (cf. `TRIAGE.md`) :
  `clearless-2011`, `chunkbudget-2056`, `texbatch-2050`, `pollonce-2110`,
  `fifoaffinity-1918`, `putspin-2015`, `ppuprio-posix-2041`,
  `texthreads-1919`, `texbudget-2145`, `ringsize-2144`, sonde
  `frames-timeline-2050` (session T).

## À l'exécution (rappels)

- **Verrou (garde de tour)** : aucune session sans `free` du détenteur
  précédent — `tail -n 1 /root/Dev/ps3/console.lock` affiche
  `free … (forge …)` et `fuser` est vide. Le script ouvre `console.lock` en
  `>>` (fd 9, `flock -n`) — ne jamais tronquer (`>` interdit).
- **Alternance GTA/LEGO** : une GTA puis une LEGO, jamais deux instances ;
  LEGO = file séparée (profil lego, réf `a34257f7`), hors de ce plan.
- **16 min maximum** par session (budget protocole 960 s).
- **Archivage** : dossier rangé dans `sessions/AAAAMMJJ-HHMM-<tag>` avant la
  session suivante — le script réécrit le sien (`: > session.log`, manches
  écrasées).
- Restauration `c36ba73b` prouvée par md5 relu en flux après chaque manche
  et en trap ; exit 3 ou `restore=FAILED` ⇒ restaurer à la main (commandes
  dans l'en-tête du script) et ne pas relancer.
- Aucun fichier >50 Mo dans `/tmp`, aucun serveur HTTP : tout passe en flux
  (`smbclient`/`curl` du script).

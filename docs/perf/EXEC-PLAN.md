# EXEC-PLAN — file de sessions Xbox prête à lancer (sur `76ae9448`)

État NAS réel (`NAS-AUDIT.md`, inventaire flux du 12/12) : **18 candidates
lançables** (`witness-1950` témoin + 6 leviers S1–S6 + 11 hors-file), plus
la sonde `frames-timeline-2050` (session T). Tout le
reste est doublon, win32 ou unversioned non clos — voir « À retirer ».

Script : `/root/Dev/ps3/xbox-proof/scripts/xbox-fair-ab-session.sh`.
A fixe = `c36ba73b` (= `76ae9448`, md5 `c36ba73beeb2ce327c031a3249c4a6ff`,
69 076 418 o) ; chaque B = **un levier seul** sur `76ae9448` (jamais base76),
source `smb:_candidates/gta/<id>.dll` (`smbclient //192.168.100.100/xbox-dev`,
auth `/root/.config/xbox-smb-rw.auth`), déployée en flux, md5 relu avant
chaque manche. Fenêtre mesurée `ly-` +5,20 s → +62,20 s, purge des caches
avant chaque manche, restauration `c36ba73b` prouvée après chaque manche
(trap EXIT ; exit 3 = alarme, ne pas relancer). **Ne pas prendre le verrou
avant `free … (forge …)`** : `tail -n 1 /root/Dev/ps3/console.lock` affiche
`free … (forge …)` et `fuser` est vide. **Alternance : une GTA, puis une
LEGO** — jamais deux instances ; LEGO = file séparée (profil lego, réf
`a34257f7`), hors de ce plan.

Préparation (1 fois, avant la session 0) :

```sh
printf 'ly-@0.20:62\n' > /root/Dev/ps3/xbox-proof/vpad-frozen.txt   # vpad figé, réutilisé partout
```

Randomisation des manches : `--order ABBA` (A1 B1 B2 A2) — chaque bras est
mesuré deux fois, aux deux extrémités de la session, ce qui annule une
dérive lente de la machine pendant la session. Session 0 `--aa` : le script
ramène `ABBA` à `BA` (2 manches) ; `--order ABA` explicite = A1 B A2
(3 manches) si dérive à encadrer.

Références (lire avant tout lancement) : `FINAL-RUNBOOK.md` (critère
30 fps verrouillés, 2 sessions même build), `OBJECTIVE-EVIDENCE.md`
(artefacts et tableau de preuve), protocole fair A/B appliqué par
`xbox-fair-ab-session.sh` (`--order ABBA`, `--require-aa`, équité
draws/flip ≤10 %, fenêtre ≤10 %, A1/A2 ≤2 %), `FIDELITY-MATRIX.md`
(classes pixel et preuves P0/P1/P2/P3), `NAS-AUDIT.md` (état NAS),
`XBOX-TIMELINE-SESSION.md` (session T), `PREFLIGHT-ABI.md` (pré-vol posix).

## Session 0 (obligatoire) — A/A témoin

```sh
FAIR_VPAD_FILE=/root/Dev/ps3/xbox-proof/vpad-frozen.txt \
/root/Dev/ps3/xbox-proof/scripts/xbox-fair-ab-session.sh --aa --order ABBA \
  smb:_candidates/gta/witness-1950.dll aa
```

B témoin figé par le script (`witness-1950`, md5
`078a9bb5926204a7d0c6e8a62d18beab`, 63 578 112 o, build-id `witness-1950`,
même code que A — pré-vol OK, build-id lu).
Produit : `/root/Dev/ps3/xbox-proof/fair-session-aa/aa-noise.json`
(Δfps, Δdraws/flip, Δslowframes) = **seuil de significativité** de toutes
les sessions suivantes (`seuil_significativite`), et bruit des captures
témoins pour P1 (`FIDELITY-MATRIX.md`).
- Pré-requis : vpad figé déposé ; `--dry-run` exit 0 (md5/taille illisibles
  = exit 2, rien touché) ; verrou `free (forge …)`.
- Succès/rejet : exit 0 + verdict `pas-de-biais`/`bruit-mesure` exigés ;
  sinon refaire avant de mesurer. Aucun Δfps S1–S6 n'est lisible sans
  cette session.

## Session T (obligatoire avant S1, mesure seule) — timeline `frames-timeline-2050`

```sh
FRAMES_MD5=a30f2e6cb3ad40841dd660c0f1a1e638 FRAMES_SIZE=63591936 EXPECT_ID=frames-timeline-2050 \
/root/Dev/ps3/xbox-proof/scripts/xbox-frametimeline-session.sh --dry-run \
  smb:_candidates/gta/frames-timeline-2050.dll timeline
FRAMES_MD5=a30f2e6cb3ad40841dd660c0f1a1e638 FRAMES_SIZE=63591936 EXPECT_ID=frames-timeline-2050 \
/root/Dev/ps3/xbox-proof/scripts/xbox-frametimeline-session.sh \
  smb:_candidates/gta/frames-timeline-2050.dll timeline
```

Sonde seule, pas un levier : `frames-timeline-2050`
(md5 `a30f2e6cb3ad40841dd660c0f1a1e638`, 63 591 936 o, build-id
`frames-timeline-2050`) = `c36ba73b` (`76ae9448`) + sonde `frametimeline`
(branche `perf/sessionframes`, `c96b3134` + correctif `08d3889e`) ; rebuild
corrigé de l'ancien `frames-timeline-1812` (`3bd75e20`, 67 847 315 o,
`--strip-debug` + queue COFF), recette posix témoin (`--strip-all`, delta PE
0, 12 DLL identiques à `witness-1950`, KERNEL32=77) — voir
`XBOX-FRAMES-PROBE.md`. Le script dépose et relit la sentinelle
`LocalState\sessionframes` (la DLL pose `GOWA_FRAMETIMELINE=1`,
`GOWA_SLOW_FRAME_MS=0`, `GOWA_CRITPATH=0`), mesure 120 s, récupère
`LocalState\session\` (`frametimeline.csv` + `frames.bin` +
`frametimeline-summary.txt`) et restaure `c36ba73b` prouvée. Constantes :
fenêtre `ly-` +5,20 s → +62,20 s, nav `cross@` jusqu'au monde.
- Pré-requis : md5 relu en flux ≠ `c36ba73b`, pré-vol posix OK ; `--dry-run`
  d'abord (exit 2 = rien touché) ; archiver (`mv`) tout ancien dossier
  `frametimeline-session*/` avant rerun (le script réécrit le sien).
- Succès/rejet (détail `XBOX-TIMELINE-SESSION.md` §5) : `frametimeline.csv`
  non vide + en-tête `frame,` + `|residual_ms| ≤ 5 ms` + `sessionframes
  armed` au log + build-id `frames-timeline-2050` (≠ `unversioned`) + 0
  `DEVICE LOST` + restauration prouvée. Échec = mesure invalide (exit 4),
  à refaire ; ne pas enchaîner sur S1 avec une timeline invalide.

## Sessions 1–6 (ordre = gain attendu décroissant)

Commun à toutes : `--require-aa` (lit l'`aa-noise.json` de la session 0 via
`AA_NOISE_FILE=`), `--order ABBA`, même `FAIR_VPAD_FILE`. **Adoption** =
équité `comparable` (draws/flip ≤10 %, fenêtre ≤10 %, A1/A2 ≤2 %) **et**
Δfps B−A > seuil A/A **et** histo ≥50 ms B < A (si le levier vise autre
chose, son compteur ci-dessous fait foi). Le `verdict.json` « compteurs »
du script ne juge que le levier *precreate* : hors precreate, ne pas le
lire seul — trancher sur `fair-verdict.json` + `metrics-paired.json`.
**Rejet** commun : exit 4 (invalide), DEVICE LOST/crash, Δfps ≤ seuil A/A,
ou preuve pixel de la classe échouée (`FIDELITY-MATRIX.md` : classe a =
P0 ; b = P1 en session ; c = P2 **avant** le verdict fps ; d = P3).
**Preuve** commune : dossier archivé
`/root/Dev/ps3/xbox-proof/fair-session-<tag>/` (`session.log`,
`prev-md5.txt`, `verdict.json`, `fair-verdict.json`, `metrics-paired.json`,
par manche `{A1,B1,B2,A2}` : `ps3base.log`, `share-md5.txt`, `purge.log`,
`precreate-extract.txt`, `fair-extract.txt`, captures t0/t30/t60).
`--dry-run` d'abord (exit 2 = md5/size illisibles, rien touché). Archiver
(`mv`) le dossier **avant** la session suivante : le script réécrit le sien.
Build-id `unversioned` au log = session invalide d'avance : smoke-tester
(`xbox-boot-smoke.sh`) avant tout A/B dès que le pré-vol lit
« unversioned » (aucune des S1–S6 n'est dans ce cas ; voir « À retirer »).

**Jugement par mécanisme (13/12, `MECHANISM-PROTOCOL.md`)** : `spikes/min`
sur 16 min est trop bruité pour valider un levier seul ; chaque famille
se juge sur **son compteur de mécanisme** (une session suffit, sans ABBA ;
`pipecache` = 2 boots consécutifs de la même DLL) et rapporte **max et
p99.9** en plus de `spikes/min` (ex. A max 581 ms → B 180/198 ms). Le
total (`spikes/min`, p99) ne sert qu'au verdict final de la pile, sur
route déterministe et fenêtres longues. Les commandes S0–S6 ci-dessous
sont inchangées ; seule la lecture du verdict change.

### S1 — `statememo-2023` (**écarté (inopérant)** — voir `STATEMEMO-DEAD.md` ; ne pas lancer)

```sh
AA_NOISE_FILE=/root/Dev/ps3/xbox-proof/fair-session-aa/aa-noise.json FAIR_VPAD_FILE=/root/Dev/ps3/xbox-proof/vpad-frozen.txt \
B_MD5=bec0359fa4ea988612d410bc2b90b07d B_SIZE=63579648 EXPECT_B_ID=statememo-2023 \
/root/Dev/ps3/xbox-proof/scripts/xbox-fair-ab-session.sh --require-aa --order ABBA smb:_candidates/gta/statememo-2023.dll statememo-2023
```

- Pré-requis : session 0 valide ; build-id `statememo-2023` lu au pré-vol
  (préflight OK).
- Preuve pixel : classe **b** → P1 en session (`xbox-capture-diff.py`, 0 px
  différent hors bruit témoin S0 ; contre-épreuve `PS3BASE_STATE_MEMO=0`).
- Succès : ligne `statememo: saved … emitted …` avec saved croissant en
  scène, draw médian ↓, Δfps > seuil, histo ≥50 ms ≤ A, P1 passe.
- Rejet : saved = 0 (mémo inopérant) ou artefact visuel sur t0/t30/t60
  (invalidation manquante) ou P1 ≠ 0.

### S2 — `pollless-2120` (polls wgpu supprimés ; confirmation)

```sh
AA_NOISE_FILE=/root/Dev/ps3/xbox-proof/fair-session-aa/aa-noise.json FAIR_VPAD_FILE=/root/Dev/ps3/xbox-proof/vpad-frozen.txt \
B_MD5=530358f9fac90480e67323bd9fa987f2 B_SIZE=63578624 EXPECT_B_ID=pollless-2120 \
/root/Dev/ps3/xbox-proof/scripts/xbox-fair-ab-session.sh --require-aa --order ABBA smb:_candidates/gta/pollless-2120.dll pollless-2120
```

- `pollless-2120` remplace `pollless-1927` (même commit `9487ca86`,
  restripée `--strip-all` sans queue COFF ; 1927 retirée, ne pas tester).
- Pré-requis : session 0 valide ; préflight OK.
- Preuve pixel : classe **a** → P0 (captures t0/t30/t60 routine).
- Succès : Δfps > seuil A/A avec draws/flip comparable (le +6,64 % apparié
  historique était non comparable : 1291 vs 1088 → invalide en fair).
- Rejet : deadlock/fence bloquée, DEVICE LOST, ou Δfps ≤ seuil.
- Confirmation si indécis : même commande avec
  `B_MD5=f215d6169b95f3646a269625d37f69c0 B_SIZE=68619211 EXPECT_B_ID=pollless-probe-2009`,
  source `smb:_candidates/gta/pollless-probe-2009.dll`, sentinelle
  `sessionframes` pré-déposée (le script ne la dépose pas ; `frames.bin`/
  `frametimeline.csv` à récupérer à la main via le portail).
  Pré-vol : l'extracteur lit « unversioned » (chaîne présente vérifiée) —
  smoke-tester avant A/B (voir « À retirer »).

### S3 — `clearless-2011` (clear différé/sauté, gain borné ≤0,5 ms/img)

```sh
AA_NOISE_FILE=/root/Dev/ps3/xbox-proof/fair-session-aa/aa-noise.json FAIR_VPAD_FILE=/root/Dev/ps3/xbox-proof/vpad-frozen.txt \
B_MD5=8439c557931c962c6eb294542e2192d5 B_SIZE=63580672 EXPECT_B_ID=clearless-2011 \
/root/Dev/ps3/xbox-proof/scripts/xbox-fair-ab-session.sh --require-aa --order ABBA smb:_candidates/gta/clearless-2011.dll clearless-2011
```

- Pré-requis : session 0 valide ; préflight OK.
- Preuve pixel : classe **b** → P1 en session (contre-épreuve
  `PS3BASE_CLEARLESS=0`).
- Succès : compteurs `cl_deferred`/`cl_skipped` > 0, record/draw ↓,
  Δfps > seuil ou histo ≥50 ms ↓, P1 passe.
- Rejet : 0 clear sauté, ou diff visuel sur captures (clear sauté à tort).

### S4 — `chunkbudget-2056` (flush à budget temps, anti-rejet chunk800)

```sh
AA_NOISE_FILE=/root/Dev/ps3/xbox-proof/fair-session-aa/aa-noise.json FAIR_VPAD_FILE=/root/Dev/ps3/xbox-proof/vpad-frozen.txt \
B_MD5=ed7c509e8a2e8ad65a8eb384da145a3e B_SIZE=63578624 EXPECT_B_ID=chunkbudget-2056 \
/root/Dev/ps3/xbox-proof/scripts/xbox-fair-ab-session.sh --require-aa --order ABBA smb:_candidates/gta/chunkbudget-2056.dll chunkbudget-2056
```

- Pré-requis : session 0 valide ; préflight OK, build-id lu.
- Preuve pixel : classe **a** → P0 (+ draws/flip comparables).
- Succès : lignes `chunk … [budget_us]` présentes, record ↓ **sans**
  dégradation du submit médian ni du % à 3 vb (profil du rejet chunk800).
- Rejet : histo ≥50 ms ≥ A, ou submit médian ↑ au-delà du bruit A/A.

### S5 — `texbatch-2050` (uploads texture en file bornée, ≤1 ms médian)

```sh
AA_NOISE_FILE=/root/Dev/ps3/xbox-proof/fair-session-aa/aa-noise.json FAIR_VPAD_FILE=/root/Dev/ps3/xbox-proof/vpad-frozen.txt \
B_MD5=ec613397cad765877b15f7f149ab2018 B_SIZE=63580160 EXPECT_B_ID=texbatch-2050 \
/root/Dev/ps3/xbox-proof/scripts/xbox-fair-ab-session.sh --require-aa --order ABBA smb:_candidates/gta/texbatch-2050.dll texbatch-2050
```

- Pré-requis : session 0 valide ; préflight OK.
- Preuve pixel : classe **c** → **P2 évalué avant de lire le fps** (P1 +
  readback scène figée bit-identique + PPM hash/histogramme identiques,
  captures début de marche).
- Succès : pics ≥50 ms de début de marche ↓ vs A, `upload_bytes`
  inchangé, draw médian stable/↓, P2 passe.
- Rejet : texture stale/noire sur captures, histo ≥50 ms ≥ A, ou P2 échoue
  (le Δfps est alors ignoré).

### S6 — `pollonce-2110` (pollless + poll de fin de chunk supprimé)

```sh
AA_NOISE_FILE=/root/Dev/ps3/xbox-proof/fair-session-aa/aa-noise.json FAIR_VPAD_FILE=/root/Dev/ps3/xbox-proof/vpad-frozen.txt \
B_MD5=0032ed50bcdfda153cc157247758d12b B_SIZE=67831095 EXPECT_B_ID=pollonce-2110 \
/root/Dev/ps3/xbox-proof/scripts/xbox-fair-ab-session.sh --require-aa --order ABBA smb:_candidates/gta/pollonce-2110.dll pollonce-2110
```

- Pré-requis : S2 non rejetée (delta seul vs pollless ; si S2 rejetée, S6
  saute — plus agressif sur le même mécanisme).
- Preuve pixel : classe **a** → P0.
- Succès : Δfps > seuil vs A et record < S2 ; 0 deadlock, 0 fence bloquée.
- Rejet : stall rings/fences, DEVICE LOST, Δfps ≤ seuil.

## Hors file lançables (pré-vol OK, après S1–S6)

Commandes prêtes (`smb:_candidates/gta/<id>.dll` ; `--require-aa
--order ABBA`, `AA_NOISE_FILE=`/`FAIR_VPAD_FILE=` comme S1–S6, `--dry-run`
d'abord). Commun : session 0 valide ; build-id lu au log ≠ `unversioned`
(sinon smoke-test avant A/B et session invalide) ; alternance GTA/LEGO et
verrou `free (forge …)` comme ci-dessus.

### `submitbatch2-2126` — 1 `QueueSubmit(N)`/trame (classe c*)

```sh
AA_NOISE_FILE=/root/Dev/ps3/xbox-proof/fair-session-aa/aa-noise.json FAIR_VPAD_FILE=/root/Dev/ps3/xbox-proof/vpad-frozen.txt \
B_MD5=8784aeb0d12126728ae08637f74d6c3d B_SIZE=63579648 EXPECT_B_ID=submitbatch2-2126 \
/root/Dev/ps3/xbox-proof/scripts/xbox-fair-ab-session.sh --require-aa --order ABBA smb:_candidates/gta/submitbatch2-2126.dll submitbatch2-2126
```

- Pré-requis : déposé au 12/12 (était « non disponible » le 12/12 matin) ;
  préflight OK. P2 **avant toute session** (classe c*) : tout écart = rejet ;
  `submit_span` doit ↓ et submit médian ne pas suivre le profil chunk800.
- Succès : submits/trame ↓, `submit_span` ↓, P2 passe.
- Rejet : ordre de rendu faux (captures), DEVICE LOST, tout écart P2.

### `texmemo2-2134` — mémo bind textures (classe c)

```sh
AA_NOISE_FILE=/root/Dev/ps3/xbox-proof/fair-session-aa/aa-noise.json FAIR_VPAD_FILE=/root/Dev/ps3/xbox-proof/vpad-frozen.txt \
B_MD5=a0e5b18b887ac0864abfeba05ebeb16e B_SIZE=63581184 EXPECT_B_ID=texmemo2-2134 \
/root/Dev/ps3/xbox-proof/scripts/xbox-fair-ab-session.sh --require-aa --order ABBA smb:_candidates/gta/texmemo2-2134.dll texmemo2-2134
```

- Pré-requis : déposé le 12/12, préflight OK ; P2 avant toute session ;
  voisin de S1 (recouvrement bind : garder un seul mémo en pile).
- Succès : compteurs saved/emitted du bloc `bind_for` > 0, phase before ↓,
  P2 passe.
- Rejet : mauvaise texture liée (captures) ou tout écart P2.

### `fifoaffinity-1918` — affinité RSX FIFO (classe a)

```sh
AA_NOISE_FILE=/root/Dev/ps3/xbox-proof/fair-session-aa/aa-noise.json FAIR_VPAD_FILE=/root/Dev/ps3/xbox-proof/vpad-frozen.txt \
B_MD5=e1b2c015116aa41c2f787525e303c2ae B_SIZE=63580160 EXPECT_B_ID=fifoaffinity-1918 \
/root/Dev/ps3/xbox-proof/scripts/xbox-fair-ab-session.sh --require-aa --order ABBA smb:_candidates/gta/fifoaffinity-1918.dll fifoaffinity-1918
```

- Pré-requis : préflight OK ; P0.
- Succès : Δfps > seuil, 0 crash.
- Rejet : crash ou `unversioned` au log.

### `putspin-2015` — spin sur put RSX (classe a)

```sh
AA_NOISE_FILE=/root/Dev/ps3/xbox-proof/fair-session-aa/aa-noise.json FAIR_VPAD_FILE=/root/Dev/ps3/xbox-proof/vpad-frozen.txt \
B_MD5=53f762bce7a83fff37cb4f7730d7ef68 B_SIZE=63579648 EXPECT_B_ID=putspin-2015 \
/root/Dev/ps3/xbox-proof/scripts/xbox-fair-ab-session.sh --require-aa --order ABBA smb:_candidates/gta/putspin-2015.dll putspin-2015
```

- Pré-requis : préflight OK ; P0.
- Succès : Δfps > seuil, attente `put` ↓.
- Rejet : starvation/deadlock, Δfps ≤ seuil.

### `ppuprio-posix-2041` — priorité threads PPU (classe a, unversioned)

```sh
AA_NOISE_FILE=/root/Dev/ps3/xbox-proof/fair-session-aa/aa-noise.json FAIR_VPAD_FILE=/root/Dev/ps3/xbox-proof/vpad-frozen.txt \
B_MD5=80b0b453c00cab1f4dd6aa0c6dbc63ac B_SIZE=63579136 EXPECT_B_ID=ppuprio-posix-2041 \
/root/Dev/ps3/xbox-proof/scripts/xbox-fair-ab-session.sh --require-aa --order ABBA smb:_candidates/gta/ppuprio-posix-2041.dll ppuprio-posix-2041
```

- Pré-requis : **smoke-test obligatoire** (`xbox-boot-smoke.sh`) — le
  pré-vol lit « unversioned » (chaîne présente) ; si le log affiche
  `build: id unversioned`, session invalide d'avance. P0.
- Succès : smoke prouve le build-id au log, Δfps > seuil.
- Rejet : `unversioned` au log, crash.

### `procprio-2117` — priorité processus (classe a)

```sh
AA_NOISE_FILE=/root/Dev/ps3/xbox-proof/fair-session-aa/aa-noise.json FAIR_VPAD_FILE=/root/Dev/ps3/xbox-proof/vpad-frozen.txt \
B_MD5=0d3dcac122f2f3afe937a8d64a260b82 B_SIZE=63579136 EXPECT_B_ID=procprio-2117 \
/root/Dev/ps3/xbox-proof/scripts/xbox-fair-ab-session.sh --require-aa --order ABBA smb:_candidates/gta/procprio-2117.dll procprio-2117
```

- Pré-requis : prévol amendé tolérance ciblée (KERNEL32=78
  `SetPriorityClass` seul ajouté) OK ; P0.
- Succès : Δfps > seuil.
- Rejet : pré-vol refusé, crash/`unversioned`.

### `texthreads-1919` — threads texture =8 posix (classe c)

```sh
AA_NOISE_FILE=/root/Dev/ps3/xbox-proof/fair-session-aa/aa-noise.json FAIR_VPAD_FILE=/root/Dev/ps3/xbox-proof/vpad-frozen.txt \
B_MD5=c4aa47fc55e75aee445608e5c4301c1f B_SIZE=63579136 EXPECT_B_ID=texthreads-1919 \
/root/Dev/ps3/xbox-proof/scripts/xbox-fair-ab-session.sh --require-aa --order ABBA smb:_candidates/gta/texthreads-1919.dll texthreads-1919
```

- Pré-requis : préflight OK, build-id lu ; P2 avant A/B (classe c).
- Succès : uploads parallèles sans écart, Δfps > seuil.
- Rejet : tout écart P2, DEVICE LOST.

### `earlypresent-2040` — tail après Present (classe d)

```sh
AA_NOISE_FILE=/root/Dev/ps3/xbox-proof/fair-session-aa/aa-noise.json FAIR_VPAD_FILE=/root/Dev/ps3/xbox-proof/vpad-frozen.txt \
B_MD5=8a39852423a882f6ccc100612dd0c8a2 B_SIZE=63579648 EXPECT_B_ID=earlypresent-2040 \
/root/Dev/ps3/xbox-proof/scripts/xbox-fair-ab-session.sh --require-aa --order ABBA smb:_candidates/gta/earlypresent-2040.dll earlypresent-2040
```

- Pré-requis : préflight OK, build-id lu ; P3 (readback complet avant
  présent) avant verdict fps — classe d.
- Succès : `flip_wait` ↓, Δfps > seuil, P3 tolérance zéro.
- Rejet : tout écart P3 (image partielle).

### `sublock-2140` — verrou présentation 2 vb (classe d, reportée)

```sh
AA_NOISE_FILE=/root/Dev/ps3/xbox-proof/fair-session-aa/aa-noise.json FAIR_VPAD_FILE=/root/Dev/ps3/xbox-proof/vpad-frozen.txt \
B_MD5=bab27c6075bfd51e7df4194071e5a2f7 B_SIZE=63579136 EXPECT_B_ID=sublock-2140 \
/root/Dev/ps3/xbox-proof/scripts/xbox-fair-ab-session.sh --require-aa --order ABBA smb:_candidates/gta/sublock-2140.dll sublock-2140
```

- Pré-requis : P3 avant requalification ; reportée (latence ajoutée
  ≤16,7 ms, aucun travail en moins) ; incompatible `pollonce` (S6).
  À requalifier seulement si la gigue de cadence est prouvée dominante.
- Succès : gigue de cadence ↓ (p99, vblanks/flip), P3 tolérance zéro.
- Rejet : tout écart P3, latence ajoutée mesurée, Δfps ≤ seuil.

### `texbudget-2145` — budget cache tex 768 Mo

```sh
AA_NOISE_FILE=/root/Dev/ps3/xbox-proof/fair-session-aa/aa-noise.json FAIR_VPAD_FILE=/root/Dev/ps3/xbox-proof/vpad-frozen.txt \
B_MD5=90351e58ac5b33a84ee6a8a1b724d6dc B_SIZE=63578624 EXPECT_B_ID=texbudget-2145 \
/root/Dev/ps3/xbox-proof/scripts/xbox-fair-ab-session.sh --require-aa --order ABBA smb:_candidates/gta/texbudget-2145.dll texbudget-2145
```

- Pré-requis : préflight OK, build-id lu ; classe pixel non portée par
  `FIDELITY-MATRIX.md` — la mesurer sur captures P0/P1 avant adoption
  (rendu identique attendu : évictions/re-uploads ↓, spikes début de
  marche ↓) ; risque VRAM (768 Mo vs 512 Mo de référence).
- Succès : évictions/uploads ↓, pics ≥50 ms ↓, 0 artefact.
- Rejet : OOM/allocation wgpu, texture stale, Δfps ≤ seuil.

### `ringbatch-2137` — batch ring uploads (classe c)

```sh
AA_NOISE_FILE=/root/Dev/ps3/xbox-proof/fair-session-aa/aa-noise.json FAIR_VPAD_FILE=/root/Dev/ps3/xbox-proof/vpad-frozen.txt \
B_MD5=dfbdea2cc987ada3576cce93fe6f2798 B_SIZE=63579648 EXPECT_B_ID=ringbatch-2137 \
/root/Dev/ps3/xbox-proof/scripts/xbox-fair-ab-session.sh --require-aa --order ABBA smb:_candidates/gta/ringbatch-2137.dll ringbatch-2137
```

- Pré-requis : préflight OK ; P2 avant A/B (classe c).
- Succès : emits ring ↓, Δfps > seuil, P2 passe.
- Rejet : tout écart P2, DEVICE LOST.

### `vslots2-2156` — vertex entrelacé 1 buffer (classe c)

```sh
AA_NOISE_FILE=/root/Dev/ps3/xbox-proof/fair-session-aa/aa-noise.json FAIR_VPAD_FILE=/root/Dev/ps3/xbox-proof/vpad-frozen.txt \
B_MD5=aaa60b325a92d8cdba8f253f7ea78617 B_SIZE=63578624 EXPECT_B_ID=vslots2-2156 \
/root/Dev/ps3/xbox-proof/scripts/xbox-fair-ab-session.sh --require-aa --order ABBA smb:_candidates/gta/vslots2-2156.dll vslots2-2156
```

- Pré-requis : checks préflight OK (pas de champ préflight au JSON) ;
  P2 avant A/B (classe c).
- Succès : 1 buffer/draw vérifié, Δfps > seuil, P2 passe.
- Rejet : tout écart P2 (mauvais VB/offset).

### `gpustamp-2212` — sonde fence GPU, mesure seule (hors A/B perf)

```sh
# Lecture seule, aucun levier : sessionframes armée (sentinelle
# LocalState\sessionframes, GOWA_FRAMETIMELINE=1, GOWA_SLOW_FRAME_MS=0),
# puis lire session\frames.bin (champ gpu, float ms, lag-one-frame)
# et session\frametimeline.csv (gpu_done_ns,gpu_ms,gpu_submit).
# smb:_candidates/gta/gpustamp-2212.dll
B_MD5=6c728c38554216511d3ffdd2664872ef B_SIZE=63592960 EXPECT_B_ID=gpustamp-2212 \
/root/Dev/ps3/xbox-proof/scripts/xbox-fair-ab-session.sh --require-aa --order ABBA smb:_candidates/gta/gpustamp-2212.dll gpustamp-2212
```

- Pré-requis : préflight OK (12 DLL, KERNEL32=77) ; sonde seule, aucun
  changement de comportement ; `docs/perf/VARIANT-GPUSTAMP.md`.
- Lecture : frames ≥50 ms à `gpu_ms` élevé = exécution GPU réelle ;
  `gpu_ms` faible + residual élevé = attente FIFO/vblank ; `0/0` =
  completion non observée avant emit (jamais d'appariement faux).
- Rejet : `gpu` toujours à 0 en D3D12 (callback jamais observé) — à
  rapporter sans relancer le run.

## À l'exécution (rappels)

- Verrou : le script ouvre `console.lock` en `>>` (fd 9, `flock -n`) —
  ne jamais tronquer ce fichier (`>` interdit ; `>>` seul, ou rien).
  **Ne pas prendre le verrou avant `free … (forge …)`** (voir en-tête).
- Une GTA puis une LEGO : jamais deux instances ; LEGO = file séparée
  (profil lego, réf `a34257f7`), hors de ce plan.
- Restauration `c36ba73b` prouvée par md5 relu en flux après chaque
  manche et en trap ; exit 3 ou `restore=FAILED` ⇒ restaurer à la main
  (commandes dans l'en-tête du script) et ne pas relancer.
- Dossier de session archivé (`mv fair-session-<tag>`) avant la suivante :
  le script réécrit le sien (`: > session.log`, manches écrasées).
- Aucun fichier >50 Mo dans `/tmp`, aucun serveur HTTP : tout passe par
  les flux `smbclient`/`curl` du script.

## À retirer (proposition — rien supprimé, cf. `NAS-AUDIT.md`)

- **win32 (crash boot prouvé**, cf. `PREFLIGHT-ABI.md`) : `texthreads-1811`
  (`fdb55195`, présente mais win32), `e458dfb0-2026-12-12` ppuprio
  (`64877ba5`, présente mais win32 ; rebuild posix = `ppuprio-posix-2041`).
  Reconstruire posix ou rien.
- **Doublons** (garder un seul par levier) : `asyncpipe-1931` =
  `asyncpipe-posix-2043` (`698af0d8`, 63 584 768 o) ; `vtxoffload-1916` =
  `interleave-1720` ; `pollless-2120` remplace `pollless-1927` (même
  `9487ca86`, restrip `--strip-all`) ; `chunk1600-1812`/`chunk0-2050`
  prédits ≤ chunk800 rejeté ; `vtxcache2-1839` sans JSON (md5
  `57268e84` de `PREFLIGHT-ABI.md`, neutre déjà jugée).
- **Build-id lu « unversioned » par l'extracteur du pré-vol** (chaîne bien
  présente dans le binaire, disposition adjacente trompeuse) :
  `asyncpipe-posix-2043`, `ppuprio-posix-2041`, `pollless-probe-2009`.
  Smoke-tester (`xbox-boot-smoke.sh`) avant tout A/B ; si le log affiche
  `build: id unversioned`, la session est invalide d'avance. Tant que le
  smoke-test n'a pas prouvé la chaîne au log, garder un seul fichier par
  levier (`asyncpipe` : ni 1931 ni 2043 ; `pollless` : 2120 ; vertex : ni
  l'un ni l'autre sans retest motivé).
- **Sans JSON complet / remplacées** : `async-20261212` (0 o au moment de
  l'audit ; DLL 63 584 768 o déposée ensuite, md5
  `b188c1f6a836ceb6b7c13c938d4dc652`, même commit `698af0d8` que
  `asyncpipe-1931`/`-posix-2043` — doublon asyncpipe, classe c, P2 exigée),
  `ringsize-2144` (tronquée 16 777 216 o à l'audit ; DLL 63 578 624 o et
  `ringsize-2144.json` déposés ensuite, md5
  `106ab5961eb8281e891544b055cb00d5`, ring d'upload 64→128 Mo, préflight OK
  — lançable hors file dès relecture du md5 en flux ; classe pixel à fixer
  P0/P1, risque VRAM), `precreate-probe-2021`/`precreate-1711d` remplacées
  (préflight absent/1 ligne). `ppuprio-20261212` (md5
  `d27e97980f1639b107d1b1f1907a44ea`, 63 579 136 o, commit `e458dfb0`) :
  rebuild posix du ppuprio win32, build-id distinct de `ppuprio-posix-2041`
  — un seul ppuprio à la fois, smoke-test si « unversioned » au log.
- **Architecture base76** (absente de `76ae9448`, non livrable) :
  `guard`/`guardless`, `passes` (`LivePass`), `crossflush`, `submitbatch`
  v1, `encoderreuse`, `flushless` — cf. réalignement `docs/perf/` du
  worktree `perf-final` (`ARCH-ALIGNMENT.md`).
- **Déjà jugées** : `chunk800-1807` rejeté (−4 % ; `chunk0-2050`/`chunk1600-1812`
  prédits ≤ pire), `interleave-1720` rejeté provisoire (retest seulement si
  la session 0 invalide les BA), `flipdecouple-1656` rejeté (−15,6 %),
  `vtxcache2-1839` neutre, `precreate-probe-2021` (préflight « strings »
  seul, hors file).
- **`sublock`** : reportée malgré le dépôt `sublock-2140` (voir sa fiche
  hors file) ; verrouille la présentation à 2 vb (latence ajoutée
  ≤16,7 ms, aucun travail en moins) : à requalifier seulement si la gigue
  de cadence est prouvée dominante.
- **tgz** (`wgpu-native-unifone`, `guestprio-*`, `out-gta-unifone`,
  `clearless-tree`) : pas des candidates, hors périmètre (`NAS-AUDIT.md`).

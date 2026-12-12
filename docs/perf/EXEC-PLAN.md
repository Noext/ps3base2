# EXEC-PLAN — file de sessions Xbox prête à lancer (sur `76ae9448`)

Script : `/root/Dev/ps3/xbox-proof/scripts/xbox-fair-ab-session.sh`.
A fixe = `c36ba73b` (= `76ae9448`, md5 `c36ba73beeb2ce327c031a3249c4a6ff`,
69 076 418 o) ; chaque B = **un levier seul** sur `76ae9448` (jamais base76),
source `smb:_candidates/gta/<id>.dll`, déployée en flux, md5 relu avant
chaque manche. Fenêtre mesurée `ly-` +5,20 s → +62,20 s, purge des caches
avant chaque manche, restauration `c36ba73b` prouvée après chaque manche
(trap EXIT ; exit 3 = alarme, ne pas relancer). Ne lancer que lorsque le
verrou affiche `free … (forge …)` (`tail -n 1 /root/Dev/ps3/console.lock`,
`fuser` vide) — et une GTA, puis une LEGO (ici : que des GTA/BLES02219).

Préparation (1 fois, avant la session 0) :

```sh
printf 'ly-@0.20:62\n' > /root/Dev/ps3/xbox-proof/vpad-frozen.txt   # vpad figé, réutilisé partout
```

## Session 0 (obligatoire) — A/A témoin

```sh
FAIR_VPAD_FILE=/root/Dev/ps3/xbox-proof/vpad-frozen.txt \
/root/Dev/ps3/xbox-proof/scripts/xbox-fair-ab-session.sh --aa --order ABBA \
  smb:_candidates/gta/witness-1950.dll aa
```

B témoin figé par le script (`witness-1950`, md5
`078a9bb5926204a7d0c6e8a62d18beab`, 63 578 112 o, même code que A).
Attention : en mode `--aa` le script ramène `ABBA` à `BA` (2 manches) ;
`--order ABA` explicite = A1 B A2 (3 manches) si dérive à encadrer.
Produit : `/root/Dev/ps3/xbox-proof/fair-session-aa/aa-noise.json`
(Δfps, Δdraws/flip, Δslowframes) = **seuil de significativité** de toutes
les sessions suivantes (`seuil_significativite`). Exit 0 + verdict
`pas-de-biais`/`bruit-mesure` exigés ; sinon refaire avant de mesurer.

## Sessions 1–6 (ordre = gain attendu décroissant)

Commun à toutes : `--require-aa` (lit l'`aa-noise.json` de la session 0 via
`AA_NOISE_FILE=`), `--order ABBA`, même `FAIR_VPAD_FILE`. **Adoption** =
équité `comparable` (draws/flip ≤10 %, fenêtre ≤10 %, A1/A2 ≤2 %) **et**
Δfps B−A > seuil A/A **et** histo ≥50 ms B < A (si le levier vise autre
chose, son compteur ci-dessous fait foi). Le `verdict.json` « compteurs »
du script ne juge que le levier *precreate* : hors precreate, ne pas le
lire seul — trancher sur `fair-verdict.json` + `metrics-paired.json`.
**Rejet** commun : exit 4 (invalide), DEVICE LOST/crash, Δfps ≤ seuil A/A.
**Preuve** commune : dossier archivé
`/root/Dev/ps3/xbox-proof/fair-session-<tag>/` (`session.log`,
`prev-md5.txt`, `verdict.json`, `fair-verdict.json`, `metrics-paired.json`,
par manche `{A1,B1,B2,A2}` : `ps3base.log`, `share-md5.txt`, `purge.log`,
`precreate-extract.txt`, `fair-extract.txt`, captures t0/t30/t60).
`--dry-run` d'abord (exit 2 = md5/size illisibles, rien touché). Archiver
(`mv`) le dossier **avant** la session suivante : le script réécrit le sien.

### S1 — `statememo-2023` (record : bind group + VB/IB, poste 16,5 ms/img)

```sh
AA_NOISE_FILE=/root/Dev/ps3/xbox-proof/fair-session-aa/aa-noise.json FAIR_VPAD_FILE=/root/Dev/ps3/xbox-proof/vpad-frozen.txt \
B_MD5=bec0359fa4ea988612d410bc2b90b07d B_SIZE=63579648 EXPECT_B_ID=statememo-2023 \
/root/Dev/ps3/xbox-proof/scripts/xbox-fair-ab-session.sh --require-aa --order ABBA smb:_candidates/gta/statememo-2023.dll statememo-2023
```

- Succès : ligne `statememo: saved … emitted …` avec saved croissant en
  scène, draw médian ↓, Δfps > seuil, histo ≥50 ms ≤ A.
- Rejet : saved = 0 (mémo inopérant) ou artefact visuel sur t0/t30/t60
  (invalidation manquante ; contrôle `PS3BASE_STATE_MEMO=0`).
- Preuve : compteur saved/emitted dans `B*/ps3base.log` + captures.

### S2 — `pollless-2120` (polls wgpu supprimés ; confirmation)

```sh
AA_NOISE_FILE=/root/Dev/ps3/xbox-proof/fair-session-aa/aa-noise.json FAIR_VPAD_FILE=/root/Dev/ps3/xbox-proof/vpad-frozen.txt \
B_MD5=530358f9fac90480e67323bd9fa987f2 B_SIZE=63578624 EXPECT_B_ID=pollless-2120 \
/root/Dev/ps3/xbox-proof/scripts/xbox-fair-ab-session.sh --require-aa --order ABBA smb:_candidates/gta/pollless-2120.dll pollless-2120
```

- `pollless-2120` remplace `pollless-1927` (même commit `9487ca86`,
  restripée `--strip-all` sans queue COFF ; 1927 retirée, ne pas tester).
- Succès : Δfps > seuil A/A avec draws/flip comparable (le +6,64 % apparié
  historique était non comparable : 1291 vs 1088 → invalide en fair).
- Rejet : deadlock/fence bloquée, DEVICE LOST, ou Δfps ≤ seuil.
- Confirmation si indécis : même commande avec
  `B_MD5=f215d6169b95f3646a269625d37f69c0 B_SIZE=68619211 EXPECT_B_ID=pollless-probe-2009`,
  source `smb:_candidates/gta/pollless-probe-2009.dll`, sentinelle
  `sessionframes` pré-déposée (le script ne la dépose pas ; `frames.bin`/
  `frametimeline.csv` à récupérer à la main via le portail).
  Pré-vol : l'extracteur lit « unversioned » (chaîne présente vérifiée) —
  smoke-tester avant A/B (voir « Candidates à écarter »).

### S3 — `clearless-2011` (clear différé/sauté, gain borné ≤0,5 ms/img)

```sh
AA_NOISE_FILE=/root/Dev/ps3/xbox-proof/fair-session-aa/aa-noise.json FAIR_VPAD_FILE=/root/Dev/ps3/xbox-proof/vpad-frozen.txt \
B_MD5=8439c557931c962c6eb294542e2192d5 B_SIZE=63580672 EXPECT_B_ID=clearless-2011 \
/root/Dev/ps3/xbox-proof/scripts/xbox-fair-ab-session.sh --require-aa --order ABBA smb:_candidates/gta/clearless-2011.dll clearless-2011
```

- Succès : compteurs `cl_deferred`/`cl_skipped` > 0, record/draw ↓,
  Δfps > seuil ou histo ≥50 ms ↓.
- Rejet : 0 clear sauté, ou diff visuel sur captures (clear sauté à tort ;
  contrôle `PS3BASE_CLEARLESS=0`).

### S4 — `chunkbudget-2056` (flush à budget temps, anti-rejet chunk800)

```sh
AA_NOISE_FILE=/root/Dev/ps3/xbox-proof/fair-session-aa/aa-noise.json FAIR_VPAD_FILE=/root/Dev/ps3/xbox-proof/vpad-frozen.txt \
B_MD5=ed7c509e8a2e8ad65a8eb384da145a3e B_SIZE=63578624 EXPECT_B_ID=chunkbudget-2056 \
/root/Dev/ps3/xbox-proof/scripts/xbox-fair-ab-session.sh --require-aa --order ABBA smb:_candidates/gta/chunkbudget-2056.dll chunkbudget-2056
```

- Succès : lignes `chunk … [budget_us]` présentes, record ↓ **sans**
  dégradation du submit médian ni du % à 3 vb (profil du rejet chunk800).
- Rejet : histo ≥50 ms ≥ A, ou submit médian ↑ au-delà du bruit A/A.

### S5 — `texbatch-2050` (uploads texture en file bornée, ≤1 ms médian)

```sh
AA_NOISE_FILE=/root/Dev/ps3/xbox-proof/fair-session-aa/aa-noise.json FAIR_VPAD_FILE=/root/Dev/ps3/xbox-proof/vpad-frozen.txt \
B_MD5=ec613397cad765877b15f7f149ab2018 B_SIZE=63580160 EXPECT_B_ID=texbatch-2050 \
/root/Dev/ps3/xbox-proof/scripts/xbox-fair-ab-session.sh --require-aa --order ABBA smb:_candidates/gta/texbatch-2050.dll texbatch-2050
```

- Succès : pics ≥50 ms de début de marche ↓ vs A, `upload_bytes`
  inchangé, draw médian stable/↓.
- Rejet : texture stale/noire sur captures, ou histo ≥50 ms ≥ A.

### S6 — `pollonce-2110` (pollless + poll de fin de chunk supprimé)

```sh
AA_NOISE_FILE=/root/Dev/ps3/xbox-proof/fair-session-aa/aa-noise.json FAIR_VPAD_FILE=/root/Dev/ps3/xbox-proof/vpad-frozen.txt \
B_MD5=0032ed50bcdfda153cc157247758d12b B_SIZE=67831095 EXPECT_B_ID=pollonce-2110 \
/root/Dev/ps3/xbox-proof/scripts/xbox-fair-ab-session.sh --require-aa --order ABBA smb:_candidates/gta/pollonce-2110.dll pollonce-2110
```

- Prérequis : S2 non rejetée (delta seul vs pollless ; si S2 rejetée, S6
  saute — plus agressif sur le même mécanisme).
- Succès : Δfps > seuil vs A et record < S2 ; 0 deadlock, 0 fence bloquée.
- Rejet : stall rings/fences, DEVICE LOST, Δfps ≤ seuil.

## Conditionnelles — non disponibles (aucun paquet NAS déposé au 12/12)

Vérifié par inventaire `_candidates/gta/` (ni `.dll` ni `.json`) : ne pas
lancer, aucun placeholder à compléter.
- **`texmemo2`** (bind 3,19 µs/draw, mesuré bas) : **non disponible**.
  Critères si scellée un jour : succès = compteurs saved/emitted du bloc
  `bind_for` + phase before ↓ ; rejet = mauvaise texture liée (captures).
  Gain potentiel comparable à S1 : si scellée tôt, elle passe devant S5.
- **`submitbatch2`** (1 `QueueSubmit(N)`/trame) : **non disponible**.
  Critères si scellée un jour : succès = submits/trame ↓, `submit_span` ↓ ;
  rejet = ordre de rendu faux (captures) ou DEVICE LOST.
Le script refuse (exit 2) tant que `B_MD5` est vide pour une source `smb:` :
ne jamais passer un md5 deviné.

## À l'exécution (rappels)

- Verrou : le script ouvre `console.lock` en `>>` (fd 9, `flock -n`) —
  ne jamais tronquer ce fichier (`>` interdit ; `>>` seul, ou rien).
- Une GTA puis une LEGO : jamais deux instances ; LEGO = file séparée
  (profil lego, réf `a34257f7`), hors de ce plan.
- Restauration `c36ba73b` prouvée par md5 relu en flux après chaque
  manche et en trap ; exit 3 ou `restore=FAILED` ⇒ restaurer à la main
  (commandes dans l'en-tête du script) et ne pas relancer.
- Dossier de session archivé (`mv fair-session-<tag>`) avant la suivante :
  le script réécrit le sien (`: > session.log`, manches écrasées).
- Aucun fichier >50 Mo dans `/tmp`, aucun serveur HTTP : tout passe par
  les flux `smbclient`/`curl` du script.

## Candidates à écarter

- **win32 (crash boot prouvé**, cf. `PREFLIGHT-ABI.md`) : `asyncpipe-1837`
  (`28d1a0b6`, absente du NAS — remplacée par `asyncpipe-1931`/`-posix-2043`
  posix), `texthreads-1811` (`fdb55195`, présente mais win32),
  `e458dfb0-2026-12-12` ppuprio (`64877ba5`, présente mais win32 ; rebuild
  posix = `ppuprio-posix-2041`), `precreate-1711b`/`1711c` (absentes du NAS).
  Reconstruire posix ou rien.
- **Doublons** (garder un seul par levier) : `asyncpipe-1931` =
  `asyncpipe-posix-2043` (`698af0d8`, 63 584 768 o) ; `vtxoffload-1916` =
  `interleave-1720` ; `texthreads-1919` réfuté (= 1811 en posix) ;
  `precreate-1711d` remplacée par la probe ; `pollless-2120` remplace
  `pollless-1927` (même `9487ca86`, restrip `--strip-all`).
- **Build-id lu « unversioned » par l'extracteur du pré-vol** (chaîne bien
  présente dans le binaire, disposition adjacente trompeuse) :
  `asyncpipe-posix-2043`, `ppuprio-posix-2041`, `pollless-probe-2009`.
  Smoke-tester (`xbox-boot-smoke.sh`) avant tout A/B ; si le log affiche
  `build: id unversioned`, la session est invalide d'avance.
- **Hors file** (scellées posix, pré-vol OK, non lancées) : `fifoaffinity-1918`
  (`e1b2c015`), `putspin-2015` (`53f762bc`), `ppuprio-posix-2041` (`80b0b453`),
  `procprio-2117` (`0d3dcac1` ; KERNEL32=78 `SetPriorityClass` seul ajouté —
  exige le pré-vol amendé tolérance ciblée), `texthreads-1919` (`c4aa47fc`).
- **Architecture base76** (absente de `76ae9448`, non livrable) :
  `guard`/`guardless`, `passes` (`LivePass`), `crossflush`, `submitbatch`
  v1, `encoderreuse`, `flushless` — cf. réalignement `docs/perf/` du
  worktree `perf-final` (`ARCH-ALIGNMENT.md`).
- **Déjà jugées** : `chunk800-1807` rejeté (−4 % ; `chunk0-2050`/
  `chunk1600-1812` prédits ≤ pire), `interleave-1720` rejeté provisoire
  (retest seulement si la session 0 invalide les BA), `flipdecouple-1656`
  rejeté (−15,6 %), `vtxcache2-1839` neutre, `precreate-probe-2021`
  (préflight « strings » seul, hors file).
- **`sublock`** : **non disponible** (aucun paquet NAS déposé, vérifié
  12/12) et reportée ; verrouille la présentation à 2 vb (latence ajoutée
  ≤16,7 ms, aucun travail en moins) : à requalifier seulement si la gigue
  de cadence est prouvée dominante.

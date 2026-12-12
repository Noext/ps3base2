# NIGHT-QUEUE — GTA nuit (docs, aucun run)

**Seulement si** console libre, ni LEGO/forge prêt (GTA priorité 3),
≤16 min, libre ≥5 min, rien prêt <15 min. `--dry-run` d'abord.

**Verdict/image** : Δfps ≥5 % apparié **ou** ≥50 ms ↓≥30 % (0/0 ok).
Variance boot ±10 % : session seule = « **prometteur / non
concluant** » ; ABBA/BA unique = screening. Pixel d'abord :
a=P0, b=P1, c=P2 avant fps, d=P3. `DEVICE LOST` = invalide.

## 1. `-live` d'abord (intra-session, caméra fixe)

Un démarrage, sentinelle relue /60 frames, **off→on→off 60 s**,
caméra fixe. ⚠️ **Aucune `*-live` sur NAS (flux vérifié)** :
builds+MD5 scellés avant toute ligne ; ne rien inventer.

```sh
LIVE_MD5=<scellé> LIVE_SIZE=<o> LIVE_SENTINEL=<nom>_off EXPECT_ID=<id> \
  /root/Dev/ps3/xbox-proof/scripts/xbox-live-ab-session.sh --dry-run \
  smb:_candidates/gta/<id>-live.dll <tag>   # puis sans --dry-run
```

| # | Candidate | Kill-switch boot + sentinelle | Classe | Invalide si |
|---|---|---|---|---|
| 1 | `texmemo2-live` (`47a82c08`) | `PS3BASE_TEX_MEMO=0` ; `texmemo_off` | c→P2 | séq.≠off,on,off, <300 img/régime, P2≠0, `DEVICE LOST` |
| 2 | `ringbatch-live` (`76819987`) | `PS3BASE_RING_BATCH=0` ; `ringbatch_off` | c→P2 | idem |
| 3 | `pollless-live` (`e0932472`) | `PS3BASE_POLL_CHUNK=0` ; `pollchunk_off` | a→P0 | idem + deadlock/fence |
| 4 | `unifone-live` (`5ca7fc86`) | `PS3BASE_UNIF_ONE=0` ; `unifone_off` | c→P2 | idem |
| 5 | `putspin-live` (`a4ea8419`) | `PS3BASE_PUT_SPIN=0` ; `putspin_off` | a→P0 | idem + starvation |

Dérive off1/off2 >2 % ⇒ off1 rejetée.

## 2. Sondes (mesure seule, `--probe frames-hist`, ABBA 16 min ou BA ≤10 min screening)

| # | Candidate | MD5 / taille / EXPECT_B_ID | Kill-switch | Classe | Invalide si |
|---|---|---|---|---|---|
| 6 | `frames-hist-2155` | `95c30d24be91d190ac6776d48f3ab249`/63591936/`frames-hist-2155` | — (sentinelle `sessionframes`) | a→P0 | pas de `sessionframes armed` ; `hist_source=log-averaged` |
| 7 | `timers-2205` | `5b9533f01c4447a68bacb7b3e6afea1e`/63588352/`timers-2205` | `PS3BASE_TIMERS_PROBE=0` | a→P0 | <600 fr./1000 draws, poste nul, `sum7draw` incohérent |
| 8 | `gpustamp-2212` | `6c728c38554216511d3ffdd2664872ef`/63592960/`gpustamp-2212` | sentinelle `sessionframes` | a→P0 | `gpu`=0 partout en D3D12 |
| 9 | `slowdraw` | **non déposée** (`2a396f32`) : build+MD5 avant ligne | `PS3BASE_SLOWDRAW=0` | a→P0 | pas de lignes `slowdraw:` |

Sans sonde, `%≤33,4`/`p99` = `n/a`.

## 3. Leviers classiques (`--order ABBA` 16 min ; BA ≤10 min = screening)

```sh
AA_NOISE_FILE=/root/Dev/ps3/xbox-proof/fair-session-aa/aa-noise.json \
FAIR_VPAD_FILE=/root/Dev/ps3/xbox-proof/vpad-frozen.txt \
B_MD5=<md5> B_SIZE=<o> EXPECT_B_ID=<id> \
/root/Dev/ps3/xbox-proof/scripts/xbox-fair-ab-session.sh --require-aa \
  --order ABBA smb:_candidates/gta/<id>.dll <tag>  # --dry-run d'abord
```

| # | Candidate (`smb:_candidates/gta/<id>.dll`) | MD5/taille/EXPECT_B_ID | Kill-switch | Classe | Invalide si |
|---|---|---|---|---|---|
| 10 | `pollless-2120` | `530358f9fac90480e67323bd9fa987f2`/63578624/`pollless-2120` | `PS3BASE_POLL_CHUNK=0` | a→P0 | deadlock/fence, `DEVICE LOST` |
| 11 | `submitbatch2-2126` | `8784aeb0d12126728ae08637f74d6c3d`/63579648/`submitbatch2-2126` | `PS3BASE_SUBMIT_BATCH=0` | c*→P2 avant fps | écart P2, `DEVICE LOST` |
| 12 | `unifone-2206` | `7fef010b685f931426d3c6fe3d5e51d0`/63579136/`unifone-2206` | `PS3BASE_UNIF_ONE=0` | c→P2 | écart P2, `DEVICE LOST` |
| 13 | `finishgate-2242` | `214ede3f3552f1d32d9f25dbd8dfad70`/63580160/`finishgate-2242` | `PS3BASE_FINISH_GATE=0` | à fixer (P2 prudent) | fence bloquée, famine ring |
| 14 | `fifospin-2304` | `f3d51dbf53a465121d4859496567a615`/63580160/`fifospin-2304` | `PS3BASE_FIFO_SPIN=0` | à fixer (P0 attendu) | spins≫ + fps↓ |

Adoption = pixel + dérive ≤4 % + seuil, « prometteur » non répété.

## Garde-fous

Verrou append (`>>` fd9, jamais `>`), attendre `free (gta …)`.
Restauration `c36ba73b` prouvée/mancher trap ; exit 3 : main,
zéro relance. Alternance GTA→LEGO. **Aucun >50 Mo noext/`/tmp`,
aucun serveur HTTP** : flux seul, git direct vers bac.

# VARIANT-FIFOSPIN-HIST — fifospin + histogramme portable (build only, aucun run)

Branche `perf/fifospin-hist` depuis `3533c6b7` (= `perf/fifospin` sur
`76ae9448` = `c36ba73b`), commit `54dfd82e`. Application de
`docs/perf/hist-portable.patch` (sentinelle seule, inerte quand désarmé) à
`3533c6b7` : les compteurs `fifospin: spins/sleeps` inchangés (vérifié par
`git diff` : aucun hunk fifospin touché).

Motif : `WAIT-SESSIONS.md` (`0290f06b`) — `fifospin-2304` ne porte aucune
chaîne `sessionframes`/`GOWA_FRAMES_HIST`, donc pas de `p99.9` ni de
`frames.bin` en session, alors que le verdict exige `max` et `p99.9` pour
chaque levier. Ce combiné scelle la session BA `--probe frames-hist` du
levier fifospin contre le bras A officiel `frames-hist-2332`.

## Artefact déposé

`_candidates/gta/fifospin-hist-0214.dll` (63 592 448 o, md5
`be040318f544fcdd0f038021e666caf9`, relu en flux NAS = bac) +
`fifospin-hist-0214.json` (md5 `04757b9afaa091fe8e130fe03843af6c`, relu en
flux). Build-id `fifospin-hist-0214`, `PS3BASE_BUILD_ID=fifospin-hist-0214`.

Bac neuf `gta-fifospin-hist-0209` (`sbx_5gezpl7v3w`, xlarge, source clonée
GitHub `origin` public `perf/fifospin-hist` @`54dfd82e`), recette corrigée
POSIX (toolchain explicite md5 `8374f61c…`, `poll_wait.h` build-local md5
`d213cbd5…`, `out-gta` + wgpu repris du bac témoin `witness-posix`, md5
vérifiés), cible unique `ps3base_uwp`, `RelWithDebInfo`, `-j8`, strip.

Preflight `--profile gta` : `VERDICT: OK` (12 DLL, `KERNEL32=77`, exports
6/6, `wgpu_native=51`, build-id exact à l'ancre). Chaînes binaires (ASCII +
UTF-16LE, strip `--strip-all`) : `fifospin:` (1 ASCII), `sessionframes`
(3 ASCII + 1 UTF-16LE), `GOWA_FRAMES_HIST` (3 ASCII + 1 UTF-16LE),
`sessionframes armed` (2 ASCII), build-id (1 ASCII). Le pré-contrôle
binaire `--probe frames-hist` accepte donc ce bras B, contrairement à
`fifospin-2304` (0 hit `sessionframes`/`GOWA_FRAMES_HIST`).

## Critère de session (format mécanisme, une session BA)

Compteur qui juge : `fifospin: spins=N sleeps=M` (fenêtres flips 60,
`lv2/rsx.cpp`) — `spins`↑ = attente active <1 ms de l'échéance vblank
effective, `sleeps` résiduels seuls loin de l'échéance.

`wait_ms` : **absent de cette DLL** (pas de sonde `framebudget:`) = `n/a`,
jamais estimé. Le juge reste `spins/sleeps` + histogramme par image.

Histogramme (sentinelle `LocalState\sessionframes` seule) :
`session/frames.bin` (`GFRM1`), `session/frametimeline.csv` (1 ligne/image :
`gap_ms`, `put_wait_us`, `sema_wait_us`, `sync_wait_us`, `stageu_us`,
`submit_us`), `session/frametimeline-summary.txt` (`hist_*` 5 buckets
demi-ouverts + `gap_ms p50/p90/p95/p99/max`, `hist_total`).

Verdict sur la session BA complète (2 manches, `--probe frames-hist`
contre `frames-hist-2332`) :

- **mécanisme** : `spins`↑ avec `sleeps` résiduels seuls loin de
  l'échéance ⇒ le spin <1 ms est effectif ; si `PS3BASE_FIFO_SPIN=0`
  reproduit l'historique, le spin est la seule variable ;
- **effet** : `max` et `p99.9` (gap par image, `frames.bin`/`frametimeline.csv`)
  en baisse B vs A, `spikes/min` (gap ≥50 ms/min) et buckets ≥50 ms en
  baisse concordante — le superviseur exige `max` et `p99.9` pour chaque
  verdict, `fps`/`spikes/min` seuls ne tranchent pas ;
- **disculpation** : `spins`↑ mais `max`/`p99.9`/buckets ≥50 ms inchangés
  ⇒ cause GPU/present, levier fifospin disculpé.

Invalidateurs : `sessionframes armed` absent, `frames.bin` absent ou
`hist_source=log-averaged`, `hist_total` ≠ flips de la fenêtre, `fifospin:`
absent du log de manche, fenêtre effective divergente > 10 %,
build-id mismatch, `DEVICE LOST`/crash (restaurer `c36ba73b` avant
relance).

## Commande de session (dry-run d'abord, aucun run ici)

```sh
cd /root/Dev/ps3/xbox-proof
A_SRC='smb:_candidates/gta/frames-hist-2332.dll' \
A_MD5=fbb1c43f067fded4ce823aa051a0584a \
A_SIZE=63591936 \
EXPECT_A_ID=frames-hist-2332 \
B_MD5=be040318f544fcdd0f038021e666caf9 \
B_SIZE=63592448 \
EXPECT_B_ID=fifospin-hist-0214 \
./scripts/xbox-fair-ab-session.sh --probe frames-hist --order BA \
  'smb:_candidates/gta/fifospin-hist-0214.dll'
```

Budget BA par défaut 480 s (2 manches, une session). Même commande avec
`--dry-run` d'abord. Restauration `c36ba73b` après chaque manche prouvée
par md5 en flux (exit 3 = restauration non prouvée ⇒ arrêt). Kill-switch :
`PS3BASE_FIFO_SPIN=0` = historique exact (`sleep_ms(0)` seul, aucun
`sleep_until_ns` supplémentaire).

**Rendu identique par construction** : seul le réveil est plus précis
(spin borné <1 ms à l'échéance vblank au lieu de dormir ; mêmes flips,
mêmes draws, même file de présentation). L'histogramme ne fait que
mesurer (1 branche/hook désarmé, 0 effet GPU/rendu). Aucun run dans
cette livraison.

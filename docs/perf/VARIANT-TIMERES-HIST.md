# VARIANT-TIMERES-HIST — timeres + histogramme portable (build only, aucun run)

Branche `perf/timeres-hist` depuis `perf/timeres` (`49ae9664` sur
`76ae9448` = `c36ba73b`), commits `f6d69900` (patch histogramme portable,
sentinelle seule, inerte quand désarmé) + `5c73182c`
(`docs/perf/hist-portable.patch` 59 666 o versionné). La ligne
`timeres: wake_err_us p50/p95/max n period_us` est inchangée
(`hostsleep.cpp`, fenêtre 60 ticks, kill-switch `PS3BASE_TIMER_RES=0`) ;
`timeBeginPeriod(1)` réaffirmé au premier sommeil inchangé.

Motif (`WAIT-SESSIONS.md` `0290f06b`) : `timeres-2345` ne porte pas
`sessionframes` (0 hit ASCII+UTF16LE, témoin méthode `frames-hist-2332`
3×) → aucune session `--probe` appariable, pas de p99.9, alors que le
superviseur l'exige (max/p99.9 partout,
`MECHANISM-PROTOCOL.md`/`EXEC-PLAN.md`). Ce combiné fournit le bras B
`--probe frames-hist` du levier timeres.

## Artefact déposé

`_candidates/gta/timeres-hist-0205.dll` (63 593 984 o, md5
`fbdaec7fc4555a672adc6417a000ca0c`, relu en flux NAS = bac) +
`timeres-hist-0205.json` (md5/taille relus en flux, conformes).
Build-id `timeres-hist-0205`, `PS3BASE_BUILD_ID=timeres-hist-0205`.

Bac neuf `gta-timeres-hist-0205` (`sbx_ymwts6ye2k`, xlarge, source clonée
GitHub `origin` public `perf/timeres-hist`, code amené par `git push`
direct — aucun bundle/archive >50 Mo sur noext), recette corrigée POSIX
(toolchain explicite md5 `8374f61c…`, `poll_wait.h` build-local md5
`d213cbd5…`, `out-gta` + wgpu repris du bac `gta-framebudget-hist-0117`,
md5 wgpu `f4c6a94c…` vérifié), cible unique `ps3base_uwp`,
`RelWithDebInfo`, `EXPORT_GATE=OFF`, `-j8`, strip.

Preflight `--profile gta` : `VERDICT: OK` (12 DLL importées == référence,
`KERNEL32=77`, `WINMM=1`, exports 6/6, `wgpu_native=51`, build-id exact à
l'ancre, delta PE = 0). Chaînes binaires (ASCII + UTF-16LE) :
`timeres:` (3 ASCII), `wake_err_us` (1 ASCII), `sessionframes`
(3 ASCII + 1 UTF16LE), `GOWA_FRAMES_HIST` (3 ASCII + 1 UTF16LE),
`sessionframes armed` (2 ASCII). Le pré-contrôle binaire
`--probe frames-hist` accepte donc ce bras B, contrairement à
`timeres-2345` (0 hit) qui mourrait sur « sessionframes armed » absent
en manche B.

## Ce que la session prouve

Critère levier (compteur propre, lu par `xbox-mechanism.py` famille
`timer`) : `wake_err_us` **p95/max** en baisse vs référence ≈ ±3 ms
(3000 µs) observée sur `76ae9448` (`FLIP-WAIT-EVIDENCE`) ; p50/n/`period_us`
en contexte. Critère histogramme (bras A `frames-hist-2332` officiel,
apparie via `--probe frames-hist`) : images à **3 vblanks** (33,4–50 ms,
le vivier draw de `WAIT-VS-DRAW` : 18 %) et ≥4 vb en baisse,
**gap** p50/p90/p95/p99/max, **spikes/min**, **p99.9** (et max) sur
`frames.bin` GFRM1 + `frametimeline-summary.txt` (`hist_*` 5 buckets).
Un levier confirmé retire des images aux autres (vivier commun 8,6 % ≥4 vb,
gains non additifs) : p95/max baissés avec gap/p99.9 inchangés ⇒
disculpé sur l'effet image malgré la précision du réveil.

Invalidateurs : `sessionframes armed` absent, `frames.bin` absent ou
`hist_source=log-averaged`, `hist_total` ≠ flips fenêtre, fenêtre
effective divergente > 10 %, build-id mismatch, `timeres:`/
`wake_err_us` absents ou n=0, `DEVICE LOST`/crash (restaurer
`c36ba73b` avant relance). Kill-switch sonde/levier :
`PS3BASE_TIMER_RES=0` (chemin historique octet pour octet).

## Commande de session (dry-run d'abord, aucun run ici)

```sh
cd /root/Dev/ps3/moteur/ps3base2   # scripts/xbox-fair-ab-session.sh (arbre de travail)
A_SRC='smb:_candidates/gta/frames-hist-2332.dll' \
A_MD5=fbb1c43f067fded4ce823aa051a0584a \
A_SIZE=63591936 \
EXPECT_A_ID=frames-hist-2332 \
B_MD5=fbdaec7fc4555a672adc6417a000ca0c \
B_SIZE=63593984 \
EXPECT_B_ID=timeres-hist-0205 BUDGET=480 \
  scripts/xbox-fair-ab-session.sh --probe frames-hist --order BA \
  'smb:_candidates/gta/timeres-hist-0205.dll'
```

Même commande avec `--dry-run` d'abord (pré-contrôles seuls), puis sans
`--dry-run`. Budget BA par défaut 480 s (2 manches, une session, format
mécanisme, sans ABBA ni `--require-aa`). Restauration `c36ba73b` après
chaque manche prouvée par md5 en flux (exit 3 = restauration non prouvée
⇒ arrêt).

**Rendu identique par construction** : runtime seulement, jamais le
rendu (mêmes flips, mêmes draws) — les hooks histogramme sont no-op
désarmés (1 branche/hook, 0 `now_ns()`, 0 ligne/fichier/allocation) et
`timeBeginPeriod(1)` ne touche ni le tick ni la file de présentation.

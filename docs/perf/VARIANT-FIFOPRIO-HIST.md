# VARIANT-FIFOPRIO-HIST — fifoprio + histogramme portable (build only, aucun run)

Branche `perf/fifoprio-hist` depuis `5c58350c` (= `perf/fifoprio` sur
`76ae9448` = `c36ba73b`), commit `e5bf714c`. Application de
`docs/perf/hist-portable.patch` (sentinelle seule, inerte quand désarmé)
à `5c58350c` : la ligne `fifoprio: prio=… set=ok get=…` et les compteurs
`idle_sleeps`/`spin_hits` inchangés (vérifié par `git diff` : aucun hunk
fifoprio touché par le patch — seuls hunks hist dans `lv2/rsx.cpp` :
include `frametimeline.h`, `flip_done`/`flip_requested`/`present_done`,
`SemaWaitTimer`, `fifo_starved`/`packet_consumed`, `vblank_tick` ;
`uwp_entry.cpp` : bloc `sessionframes` ajouté **après** le bloc
`fifoprio_off` conservé intact).

Motif : `fifoprio-0210` (md5 `2492e66a…`) est livrée **sans sonde
`sessionframes`** — pas de p99.9 ni de distribution des vblanks, alors
que c'est le seul levier de réveil réellement distinct (le thread FIFO
est déjà en `HIGHEST` sur la base). Ce combiné scelle la session BA
`--probe frames-hist` du levier fifoprio contre le bras A officiel
`frames-hist-2332`.

## Artefact déposé

`_candidates/gta/fifoprio-hist-0256.dll` (63 592 960 o, md5
`30cf13e66afdcb2bedb84d9f278d4ed8`, relu en flux NAS = bac) +
`fifoprio-hist-0256.json` (md5 `e21a864131e6ea4ec44b7d35b5f8ff6b`,
relu en flux) + `fifoprio-hist-0256-preflight.txt`.
Build-id `fifoprio-hist-0256`, `PS3BASE_BUILD_ID=fifoprio-hist-0256`.

Bac neuf `gta-fifoprio-hist-0250` (`sbx_4di6jn6agk`, xlarge, source
clonée GitHub `origin` public `perf/fifoprio-hist` @`e5bf714c`, code
amené par `git push` direct — aucun bundle/archive >50 Mo sur noext),
recette corrigée POSIX (toolchain explicite md5 `8374f61c…`,
`poll_wait.h` build-local md5 `d213cbd5…`, `out-gta` + wgpu repris du
NAS `_candidates/gta` en flux `smbclient` **dans le bac**, md5 vérifiés :
`spu_registry ce0d697d…`, `wgpu_native 31dbe7d2…`), cible unique
`ps3base_uwp`, `RelWithDebInfo`, `EXPORT_GATE=OFF`, `-j8`, strip.

Preflight `--profile gta` : `VERDICT: OK` (12 DLL, `KERNEL32=77`,
exports 6/6, `wgpu_native=51`, build-id exact à l'ancre, delta PE=0,
Aucun `TlsAlloc`/`ConditionVariable`, GCC 14-posix). Chaînes binaires
(ASCII + UTF-16LE, strip `--strip-all`, relues en flux python dans le
bac) : `fifoprio:` (1 ASCII), `fifoprio 5s:` (1 ASCII),
`idle_sleeps`/`spin_hits` (1 ASCII chacun), `sessionframes`
(3 ASCII + 1 UTF-16LE), `GOWA_FRAMES_HIST` (3 ASCII + 1 UTF-16LE),
`sessionframes armed` (2 ASCII), build-id (1 ASCII).
`xbox-hist-verify.py` en flux NAS : **ARMABLE** (exit 0), compteurs
`fifoprio:`/`idle_sleeps`/`spin_hits` présents — le pré-contrôle
binaire `--probe frames-hist` accepte donc ce bras B, contrairement
à `fifoprio-0210` (0 hit `sessionframes`/`GOWA_FRAMES_HIST`).

## Ce que la session prouve

Levier famille **b** (anti-spike, attente au flip) : on ne juge **pas**
sur `draw`. Compteur propre (mechanisme) : `fifoprio: prio=15 set=ok`
au boot (sinon variante inerte : rejeter) + fenêtre 5 s
`fifoprio 5s: idle_sleeps …/s spin_hits …/s spin/sleep … total_spin …`
(`spin_hits` = yields d'`idle_wait` avant le sleep, `idle_sleeps` =
sleeps ; le ratio dit si le réveil est dans le spin ou dans le sleep).
Histogramme (sentinelle `LocalState\sessionframes` seule) :
`session/frames.bin` (`GFRM1`), `session/frametimeline.csv` (1
ligne/image : `gap_ms`, `draw_ms`, `put_wait_us`, `sema_wait_us`,
`sync_wait_us`, `stageu_us`, `submit_us`), `session/frametimeline-summary.txt`
(`hist_*` 5 buckets demi-ouverts + `gap_ms p50/p90/p95/p99/max`,
`hist_total`).

Verdict sur la session BA complète (2 manches, `--probe frames-hist`
contre `frames-hist-2332` officiel, A/B même minute, charge relevée
avant mesure) :

| Métrique | Attendu si le résidu est un réveil FIFO | Réf. `c36ba73b` / `VARIANT-FIFOPRIO.md` |
|---|---|---|
| résidu `gap − draw` (`gap_ms − draw_ms` par image) | **↓** (images à résidu ≥24,6 ms en baisse) | résidu prédit F1 0,72 (`PERFRAME-REGRESSION`) |
| spikes/min (gap ≥50 ms/min) | **↓** | 2,8 % ≥50 ms |
| `gap` max et p99.9 (et p99/p95/p50) | **↓**, resserré | frame méd. 39,8 ms |
| `idle_sleeps/s` (fenêtres 5 s) | ↓ si le réveil était retardé | sleeps/s 123–203 (`WAIT-MAP`) |
| `draw_ms` | **inchangé** (témoin négatif : si `draw` bouge, ce n'est pas ce levier) | 22,0 ms |
| `fifoprio: prio=15 set=ok` au boot | présent (sinon variante inerte : rejeter) | — |

- **Adopter** : résidu/`wait_ms`-équivalent et spikes-min/max/p99.9 en
  baisse à `draw` constant, `idle_sleeps/s` en baisse concordante.
- **Rejeter** : aucun effet (le résidu n'est pas un retard de réveil du
  FIFO) ou prix ci-dessous (famine audio/PPU).
- **Disculper le levier** : `prio=15 set=ok` confirmé mais résidu/max/
  p99.9/buckets ≥50 ms inchangés ⇒ cause ailleurs (GPU/present/submit),
  levier fifoprio disculpé.

Invalidateurs : `sessionframes armed` absent, `frames.bin` absent ou
`hist_source=log-averaged` (INTERDIT comme preuve), `hist_total` ≠
flips de la fenêtre, fenêtre effective divergente > 10 %, build-id
mismatch, `fifoprio:` absent ou `set=FAIL` en manche B, `DEVICE LOST`/
crash (restaurer `c36ba73b` avant relance). Kill-switch levier sans
rebuild : `PS3BASE_FIFO_PRIO=0` (sentinelle `LocalState\fifoprio_off`)
= `HIGHEST` exact = comportement `76ae9448`. `wait_ms` au sens
`framebudget:` : **absent de cette DLL** (pas de sonde `framebudget:`)
= `n/a`, jamais estimé — le juge reste le résidu `gap − draw` lu dans
`frametimeline.csv` + histogramme par image.

## Risque — famine audio/PPU à surveiller

`TIME_CRITICAL` (15) est le niveau dynamique maximal en classe
`NORMAL` : si le FIFO sature un cœur (spin `idle_wait` 256 yields puis
sleep 1 ms), il peut affamer les threads PPU et **l'audio**. Surveiller
dans la session : **`audiops3`** (crachis/trous audio), fps global
(baisse = famine), `idle_sleeps/s` anormalement bas avec CPU FIFO à
100 %. Filet sans rebuild : poser `LocalState\fifoprio_off` (vide) →
retour `HIGHEST` exact. Si famine observée : rejeter la variante (ne
pas monter davantage — aucun niveau supérieur en classe `NORMAL`).

## Commande de session (dry-run d'abord, aucun run ici)

```sh
cd /root/Dev/ps3/xbox-proof
A_SRC='smb:_candidates/gta/frames-hist-2332.dll' \
A_MD5=fbb1c43f067fded4ce823aa051a0584a \
A_SIZE=63591936 \
EXPECT_A_ID=frames-hist-2332 \
B_MD5=30cf13e66afdcb2bedb84d9f278d4ed8 \
B_SIZE=63592960 \
EXPECT_B_ID=fifoprio-hist-0256 \
./scripts/xbox-fair-ab-session.sh --probe frames-hist --order BA \
  'smb:_candidates/gta/fifoprio-hist-0256.dll'
```

Même commande avec `--dry-run` d'abord (pré-contrôles seuls), puis sans
`--dry-run`. Budget BA par défaut 480 s (2 manches, une session, format
mécanisme, sans ABBA ni `--require-aa`). Restauration `c36ba73b` après
chaque manche prouvée par md5 en flux (exit 3 = restauration non
prouvée ⇒ arrêt). Kill-switch à chaud : `PS3BASE_FIFO_PRIO=0` =
historique exact (`HIGHEST` seul, aucun `sleep_until_ns`
supplémentaire) ; sentinelle `sessionframes` seule arme l'histogramme.

**Rendu identique par construction** : seul l'ordonnanceur hôte choisit
quand le thread FIFO tourne (un cran dynamique au-dessus de `HIGHEST`,
déjà la base) — aucun pixel, aucun ordre de draw, aucune valeur guest
ne change ; mêmes flips, mêmes draws, même file de présentation.
L'histogramme ne fait que mesurer (1 branche/hook désarmé, 0
`now_ns()`/0 ligne/0 fichier désarmé ; armé : `steady_clock`+
`fprintf`/`fflush` par image). Aucun run dans cette livraison.

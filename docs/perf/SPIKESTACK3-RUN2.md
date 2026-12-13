# SPIKESTACK3-RUN2 — pile vs base (aucun run)

Question : `mirror-lite` garde-t-il son effet gap empilé, et `pipecache` révisé (solo apparié nul) ajoute-t-il quelque chose ?

## Pré-vol (flux NAS)

`xbox-nas-verify.py spikestack3-0554 frames-hist-2332` → **ARMABLE**.

| | A | B |
|---|---|---|
| id | `frames-hist-2332` | `spikestack3-0554` |
| md5 | `fbb1c43f067fded4ce823aa051a0584a` | `9ccd1043548d0f8531ce74cc7c1a6e49` |
| taille | 63 591 936 o | 63 637 504 o |

B : cpt 5/5 ; chaînes `stack3:` ×1, `mirrorlite:` ×1, `stageulite:` ×1, `sessionframes` ×3+UTF16 ×1.

## ABBA détaché

Console libre ≥300 s après `free` :

```sh
cd /root/Dev/ps3/xbox-proof && A_SRC='smb:_candidates/gta/frames-hist-2332.dll' A_MD5=fbb1c43f067fded4ce823aa051a0584a A_SIZE=63591936 EXPECT_A_ID=frames-hist-2332 B_MD5=9ccd1043548d0f8531ce74cc7c1a6e49 B_SIZE=63637504 EXPECT_B_ID=spikestack3-0554 WALK_SCHED='ly-@0.20:25' CHARGE_BAND=1000 BUDGET=960 ./scripts/xbox-session-detached.sh --owner gta --tag spikestack3 ./scripts/xbox-fair-ab-session.sh --probe frames-hist --order ABBA 'smb:_candidates/gta/spikestack3-0554.dll' spikestack3-0554
```

## Lecture (A vs B, cette session)

`xbox-gap-verdict.py`, `xbox-window-check.py` :

- Δgap apparié ≈ −1,95 ms ⇒ effet `mirror-lite` conservé, `pipecache` nul : pile réduite au seul acquis.
- Δ≥3 vb apparié < 0 pt ; `stack3:` avec facteurs `pipecache=1 mirror=1 stageu=1` ; `hash_hit_pct` ≈99 %.

## Invalideurs

IC Δgap incluant 0, `DEVICE_LOST`, ≥4 vb dégradé, fenêtre non exploitable.

## Piège

Ne pas comparer à la session `mirror-lite` (autre jour/charge) : seul A vs B ici tranche.

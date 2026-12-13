# STAGEU-LITE-RUN — `stageu-lite-0617` (aucun run)

Lot `_STAGEU` seul, image-identique ; 1–2 µs/draw attendus. Flux seuls.

## Pré-vol (relu en flux)

- B : md5 `0ca4aab49a515acb8aa750b37dcfe8fb`, 63 591 936 o.
- `xbox-hist-verify.py smb:_candidates/gta/stageu-lite-0617.dll --counters 'stageulite:'` → **ARMABLE**.
- A `frames-hist-2332` md5 `fbb1c43f067fded4ce823aa051a0584a` ; script prod `c79ef84f…`.
- Console libre ≥300 s après `free`, sinon exit 2.

## Lancement détaché — ABBA 960, fenêtre 20 s

```sh
cd /root/Dev/ps3/xbox-proof && A_SRC='smb:_candidates/gta/frames-hist-2332.dll' A_MD5=fbb1c43f067fded4ce823aa051a0584a A_SIZE=63591936 EXPECT_A_ID=frames-hist-2332 B_MD5=0ca4aab49a515acb8aa750b37dcfe8fb B_SIZE=63591936 EXPECT_B_ID=stageu-lite-0617 WALK_SCHED='ly-@0.20:25' CHARGE_BAND=999 BUDGET=960 ./scripts/xbox-session-detached.sh --owner gta --tag stageu-lite ./scripts/xbox-fair-ab-session.sh --probe frames-hist --order ABBA 'smb:_candidates/gta/stageu-lite-0617.dll' stageu-lite-0617
```

## Attendu

`stageulite:` `writes`/`bytes`>0 aux deux bras ; `undef=0` ; `DEVICE_LOST=0` ; `avg` −1–2 µs/draw.

## Lecture

- **`avg` seul** décide (incrémental par fenêtre) ; jamais `p50` (médiane de 64 échantillons, non représentative — leçon `mirror-lite`).
- **`xbox-window-check` avant de conclure** : fenêtres 20 s comparables (≥300 img/manche, |A1−A2|≤5 pts) ; jamais la durée totale (piège `counterbatch`/`pipecache`).

## Pixel + décision

Même seed/trajet t0/t30/t60 : `xbox-capture-diff.py --a <cap-A> --b <cap-B> --check` ; écart = rejet, même si Δ vert.

Δ `avg` ≤−1 µs/draw, IC excluant 0, pixel identique → **levier** (`ringmap`, `frustumcull`) ; sinon **clos**.

# TEXMEMO2-SESSION — `texmemo2-hist-0322` (aucun run)

Flux SMB relu (aucun fichier local) : B `29eef997bff37169c464c244bf90b050`/63 594 496 o = JSON ;
`texmemo:` 1/0, `sessionframes` 3/1, `GOWA_FRAMES_HIST` 3/1 (ascii/utf16le) — **ARMABLE**.
A `frames-hist-2332` (`fbb1c43f…`/63 591 936 o) : `sessionframes` 3/1, `GOWA_FRAMES_HIST` 3/1.
Borne `record` sourcée : 1,24 ms/image (`DRAW-COST@ec0b1939`).

```sh
cd /root/Dev/ps3/xbox-proof && A_SRC='smb:_candidates/gta/frames-hist-2332.dll' A_MD5=fbb1c43f067fded4ce823aa051a0584a A_SIZE=63591936 EXPECT_A_ID=frames-hist-2332 B_MD5=29eef997bff37169c464c244bf90b050 B_SIZE=63594496 EXPECT_B_ID=texmemo2-hist-0322 CHARGE_BAND=1000 BUDGET=960 ./scripts/xbox-session-detached.sh --owner gta --tag texmemo2-hist ./scripts/xbox-fair-ab-session.sh --probe frames-hist --order ABBA 'smb:_candidates/gta/texmemo2-hist-0322.dll' texmemo2-hist-0322
# variante BA rapide : --order BA, BUDGET=480 (dry-run d'abord)
```

Fenêtre `ly-@0.20:25` (défaut), garde `CHARGE_BAND=1000`, `--probe frames-hist`, détaché.

**Verdict attendu** — `% ≥3 vb` et `% ≥4 vb` **ajustés à 1000 draws/image**
(`xbox-load-adjusted.py --reference-load 1000`, Δ Newcombe, `frames.bin` exigé),
`Δ draw ms` B−A (`xbox-record-delta.py`/`xbox-ms-per-draw.py`). Seuils 6,1 pts
simple / 4,3 pts ABBA poolé, `|A1−A2| ≤5 pts`.

**Preuve pixel obligatoire** : captures t0/t20 comparées (`xbox-capture-diff.py`) ;
`divergent` (noir/magenta, PSNR <25) = texture périmée = **rejet**, quel que soit le gain.
`texmemo: saved` absent/`saved=0` ⇒ invalide.

**Borne 1,24 ms** ≈ 2 pts de `≥3 vb` : sous le seuil 6,1 pts d'une session simple →
probablement non concluant en BA. Préférer **ABBA**, et **si vb sous le seuil,
lire en ms/draw, pas en vb** (Δdraw IC<0 + captures identiques = mécanisme prouvé).

Tour : GTA seulement après `free` autre équipe ou 5 min libre (`TURN-RULES.md`) ;
aucun override/retry. Aucun run, aucune console.

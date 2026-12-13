# RINGMAP-SESSION — `ringmap-0455` (préparation, aucun run, aucune console)

## Paquet relu en flux (SMB, aucun fichier local, aucun serveur HTTP)

- B `_candidates/gta/ringmap-0455.dll` : md5 `e99314bc1d2c78eddbc717971d1d309b`
  / **63 594 496 o** = JSON NAS compagnon (`build_id=ringmap-0455`,
  commit `cc4c0ed2`, branche `perf/ringmap`).
  `xbox-hist-verify.py --counters 'ringmap:,PS3BASE_RING_MAP'` =
  **ARMABLE** (exit 0) : `ringmap:` 3/0, `PS3BASE_RING_MAP` 1/0,
  `sessionframes` 3/1, `GOWA_FRAMES_HIST` 3/1, `sessionframes armed` 2/0
  (ASCII/UTF-16LE).
- A `frames-hist-2332.dll` : md5 `fbb1c43f067fded4ce823aa051a0584a`
  / 63 591 936 o, relu en flux conforme au JSON.

Levier (détail `VARIANT-RINGMAP.md`) : ring `mappedAtCreation` sans
CopyDst, écritures directes aux offsets dans la range mappée, dé-map
avant les 3 submits consommateurs (chunk/fin de trame/readback) et les
2 sites de reuse, repli latché sur `g_stageu`+`QueueWriteBuffer` si
range refusée, kill-switch `PS3BASE_RING_MAP=0` = historique exact.

## Commande de session exacte (détaché, fenêtre `ly-@0.20:25`)

Dry-run d'abord (pré-contrôles seuls, aucun contact console/SMB, aucun
verrou) — **exécuté dans cette préparation : exit 0 en ABBA 960 comme en
BA 480** (le « REFUS tour » affiché au dry-run est attendu et sans effet ;
au lancement réel, le wrapper détaché revérifie le tour, exit 2 sinon) :

```sh
cd /root/Dev/ps3/xbox-proof && A_SRC='smb:_candidates/gta/frames-hist-2332.dll' A_MD5=fbb1c43f067fded4ce823aa051a0584a A_SIZE=63591936 EXPECT_A_ID=frames-hist-2332 B_MD5=e99314bc1d2c78eddbc717971d1d309b B_SIZE=63594496 EXPECT_B_ID=ringmap-0455 WALK_SCHED='ly-@0.20:25' CHARGE_BAND=1000 BUDGET=960 ./scripts/xbox-session-detached.sh --owner gta --tag ringmap ./scripts/xbox-fair-ab-session.sh --probe frames-hist --order ABBA 'smb:_candidates/gta/ringmap-0455.dll' ringmap-0455
# variante BA rapide : BUDGET=480, --order BA (même commande, dry-run d'abord)
```

## Invariants à vérifier (ligne `ringmap:`, fenêtre 5000 draws)

- `writes == mapped + fallback` ;
- `copy_saved_bytes == direct` (octets non copiés via `g_stageu`) ;
- `fallback == 0` ;
- ligne fenêtre `appels/trame:` : `wbuf` en baisse, `submit` inchangé.

## Verdict

- `% ≥3 vb` = `hist_33_4_50/hist_total` et `% ≥4 vb` =
  `(hist_50_66_7+hist_ge66_7)/hist_total`, **ajustés @1000**
  (`xbox-load-adjusted.py --reference-load 1000`, Δ Newcombe,
  `frames.bin` exigé) : seuils 6,1 pts (BA) / 4,3 pts (ABBA poolé),
  `|A1−A2| ≤ 5 pts` ;
- `Δ draw ms` B−A négatif (`draw_ms` `frametimeline.csv` / `record`
  `frames.bin`) ; gain attendu 1,5–2,5 ms/image — si les vb restent sous
  le seuil, lire en ms/draw (mécanisme prouvé si invariants verts,
  Δdraw IC<0 et captures identiques).

## Preuve pixel — obligatoire

Captures t0/t20 des deux bras (`xbox-capture-diff.py`) **identiques**
exigées ; contre-épreuve sans rebuild : `PS3BASE_RING_MAP=0` doit rendre
à l'identique. **Risque exact : si un dé-map manque, le GPU lit des
octets non versés → image corrompue sans crash ; c'est pourquoi la preuve
pixel est obligatoire.** Une corruption de mapping ne panique pas : elle
se voit. Écart pixel = rejet, quel que soit le gain.

## Invalidations

`sessionframes armed` absent ; `frames.bin` absent ou
`hist_source=log-averaged` ; `hist_total` ≠ flips fenêtre ; fenêtre
effective divergente > 10 % ; build-id mismatch ; `ringmap:` absent ou
`writes=0` ; `fallback > 0` persistant ; `writes != mapped + fallback` ;
`copy_saved_bytes != direct` avec `fallback=0` ; écart pixel ;
`DEVICE LOST`/crash ; restauration `c36ba73b` non prouvée par md5 en
flux (exit 3 = arrêt, ne pas relancer).

## Règle de tour

GTA seulement après `free` de l'autre équipe **ou 5 min (300 s) libre**
après tout `free` (`TURN-RULES.md`) ; aucun override/retry. Référence A
contemporaine obligatoire : A rejoué dans la même session, jamais de
baseline historique.

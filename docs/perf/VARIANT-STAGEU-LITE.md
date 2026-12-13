# VARIANT-STAGEU-LITE — lot `_STAGEU` seul + histogramme portable (build only, aucun run)

Branche `perf/stageu-lite` depuis `76ae9448` (= `c36ba73b`) : commits hist
portable cherry-pickés de `perf/sessionframes` (`1ec34bf0`, `c7a41f04`,
`3a0a9fe3`), doc de session `457f193d`, port isolé `1a7e9b80`, correctifs
`4c1a7160` (déclaration ambiguë de `sul_emit_window` supprimée) et
`adf7a413` (`GOWA_FRAMES_HIST` canonique posé par la sentinelle). Tête
buildée : `adf7a413608c4c2908ce3651aa26922bfe614ba5`.

## Mécanisme (lot `_STAGEU` seul, ON par défaut)

Port du seul lot `_STAGEU` de `5a750c03` (+ correctif audit `e732ac37`) sur
la base, derrière `PS3BASE_STAGEU_LITE` (défaut ON si absent ou différent de
`0`, lu paresseusement au premier draw via `SULI`) :

- `StageU` manuel (`mbuf`/`mcap`/`msize`) : `ensure()` par `realloc` double
  la capacité sans écrire les trous — plus le zero-fill de
  `vector::resize` sur les fenêtres uniformes (~24 Ko/draw refusés en mode
  cache) ;
- copie double voie `stageu_write` (uniformes dans `bind_for`, vertex/index
  dans `ring_upload`) avec repli `wgpuQueueWriteBuffer` direct si l'alloc
  manuelle échoue (octets jamais perdus) ;
- réservation au span exact `ring_reserve(size, 0)` et binding uniforme
  déclaré à la taille exacte `size` copiée (jamais la fenêtre `kWindow`) ;
- en mode cache, les 4 tailles uniformes entrent dans la clé historique
  `string`/`map` (inchangées) : le binding déclarant la taille exacte, deux
  draws de tailles différentes ne partagent plus un groupe. C'est le
  correctif `e732ac37`, pas le lot `_BGKEY`.

Aucun autre lot mirror-lite n'est porté : `_BGKEY`, `_BE`, `_PROBES`,
`_DUMMY`, `_CLOCKS`, `_MISC` sont absents (clé `BgKey`, tableau `be` fixe et
sondes historiques inchangés ; voir `git diff 76ae9448..HEAD`).

Histogramme portable : timer `StageuTimer` dans `stageu_flush` (les deux
voies couvertes), `submit_begin()`/`submit_end()` autour du submit final de
`present_frame` (`ring_note_submit()` conservé), sentinelle
`LocalState\sessionframes` seule dans `uwp_entry` (pose `GOWA_SESSION`/
`GOWA_SESSION_DIR`/`GOWA_FRAMES_HIST` canonique + `GOWA_FRAMETIMELINE`
historique, `GOWA_SLOW_FRAME_MS=0`, `GOWA_CRITPATH=0`), sorties
`session/frames.bin` (GFRM1), `frametimeline.csv`,
`frametimeline-summary.txt` inchangées.

## Compteurs

Toutes les 5000 draws, dans `ps3base.log` :

```
stageulite: writes=… bytes=… zero_fill_saved=… undef=… draws=…
```

- `writes` : octets copiés par la voie lite (uniformes + vertex/index) ;
- `bytes` : octets versés par les flush lite ;
- `zero_fill_saved` : `(kWindow 8160 − size)` cumulé sur les 4 blocs par
  draw en mode cache — les octets que `resize()` zero-fillait à chaque draw ;
- `undef` : bindings déclarés plus grands que `size` copié — doit rester
  à `0` (`Stats.undef_window_bytes`, invariant `e732ac37`).

## Kill-switch

`PS3BASE_STAGEU_LITE=0` = historique exact `76ae9448` : `vector`+`resize`
(zero-fill), fenêtre `kWindow`, et aucun compteur `stageulite:` émis (les
atomiques restent à zéro dans ce mode). Défaut ON : le lot est actif par
construction, sans variable à poser.

## Artefact déposé

`_candidates/gta/stageu-lite-0617.dll` (63 591 936 o, md5
`0ca4aab49a515acb8aa750b37dcfe8fb`, sha256
`c3b9e529c273cc5c03da44a9fc7275bbf94ba657b7ce2832a4b5e7ec164199cb`, relu en
flux NAS = bac) + `stageu-lite-0617.json` (4413 o, md5
`40aac24fd8e9f11c1c1663def4497581`, relu en flux NAS = bac, conforme).
Build-id `stageu-lite-0617`, `PS3BASE_BUILD_ID=stageu-lite-0617` explicite
(commit `adf7a413`).

Bac neuf `gta-stageu-lite-0615` (`sbx_p64usgjyuz`, xlarge r730, source clonée
GitHub `origin` public `perf/stageu-lite` @ `1a7e9b80` puis `git fetch` des
correctifs `4c1a7160`/`adf7a413` — code amené par `git push` direct, aucun
bundle/archive >50 Mo sur noext), recette corrigée POSIX
(`toolchain-posix.cmake` md5 `8374f61c…`, `poll_wait.h` build-local md5
`d213cbd5…` copié dans `runtime/include/runtime/`, `out-gta` + wgpu repris du
bac témoin `gta-frustumcull-sentinel-0555` via liens signés
`sandbox_repo_serve`/`sandbox_fetch` — wgpu `f4c6a94c…`,
`libwgpu_native.dll.a` `a456e069…` vérifiés —, `out-gta/ppu` +
`out-gta/spu` + `out-gta/gen/spu`), cible unique `ps3base_uwp`,
`RelWithDebInfo`, `EXPORT_GATE=OFF`, `-j8`, strip
(`x86_64-w64-mingw32-strip --strip-all`). Dépôt DLL bac→NAS en flux depuis
le lien signé, md5 relu en flux NAS = bac. Pré-contrôle binaire NAS :
`xbox-hist-verify.py smb:_candidates/gta/stageu-lite-0617.dll --counters 'stageulite:'`
→ `ARMABLE`.

Préflight `--profile gta` : `VERDICT: OK` (12 DLL importées == référence,
`KERNEL32=77`, `WINMM=1`, exports 6/6, `wgpu_native=51`, build-id exact à
l'ancre, delta PE = 0). Chaînes binaires : `stageulite:` (1 ASCII),
`PS3BASE_STAGEU_LITE` (1 ASCII), `sessionframes` (3 ASCII + 1 UTF-16LE),
`GOWA_FRAMES_HIST` (1 ASCII + 1 UTF-16LE), `sessionframes armed` (2 ASCII),
`zero_fill_saved` (1 ASCII), `undef=` (1 ASCII), `stageu-lite-0617` (1 ASCII).

## Ce que ce lot prouve — et ce qu'il ne prouve pas

C'est le seul lot mirror-lite à forte probabilité de transférer
(`MIRROR-TRANSFER-PROBABILITY`) : le zero-fill supprimé et le span exact
sont la signature mesurée sur le banc Harbor (`stageu` en baisse,
~1–2 ms/img attendus côté session). Gain attendu : **1–2 ms** (Δ µs/draw
de −1 à −2, IC95 excluant 0) — à confirmer sur Xbox, pas une promesse.

Il ne teste que `_STAGEU` : il ne dit rien de `_BGKEY`, `_BE`, `_PROBES` ni
du combiné mirror-lite. Un Δ nul ici n'exclut pas un gain `_BGKEY` ailleurs ;
un Δ vert ne valide pas le combiné. Isolation complète = séquence
H0→H4 (`MIRROR-ISOLATION`), hors de cette session.

## Preuve pixel — obligatoire, avant tout verdict

Le lot est à image identique par construction **si aucun trou n'existe** :
chaque binding uniforme couvre exactement les `size` octets copiés de son
bloc, et les vertex/index sont liés à taille exacte. Mais le zero-fill
supprimé a un mode de défaillance propre : un trou laisserait des **octets
périmés** (reliquat du tampon manuel) dans le span versé au ring, lus par
un binding qui les déclarerait. Aucun compteur ne le voit (`undef=0` ne
prouve que la taille déclarée).

Captures même seed/trajet par bras (t0/t30/t60), puis :

```sh
python3 scripts/xbox-capture-diff.py --a <cap-A> --b <cap-B> --check
```

Écart = rejet, même si le Δ µs/draw est vert. Pas de PSNR. Le kill-switch
`PS3BASE_STAGEU_LITE=0` permet le même build en bras historique pour
l'A/B pixel sans redéploiement, mais la preuve reste exigée avant tout
verdict ou activation par défaut ailleurs.

## Commande de session (dry-run d'abord, aucun run ici)

Session complète dans `docs/perf/STAGEU-LITE-SESSION.md` (A =
`frames-hist-2332`, détaché ABBA/BA 20 s `ly-@0.20:25`, `--probe
frames-hist`). À compléter au lancement avec le md5/taille ci-dessus et
`EXPECT_B_ID=stageu-lite-0617` ; la « commande » de la fiche de session
utilise encore le motif `stageu-lite-hist-<n>` — le build livré ici est
`stageu-lite-0617` (sans suffixe `-hist`, l'histogramme portable est inclus
au commit).

```sh
cd /root/Dev/ps3/xbox-proof && A_SRC='smb:_candidates/gta/frames-hist-2332.dll' A_MD5=fbb1c43f067fded4ce823aa051a0584a A_SIZE=63591936 EXPECT_A_ID=frames-hist-2332 B_MD5=0ca4aab49a515acb8aa750b37dcfe8fb B_SIZE=63591936 EXPECT_B_ID=stageu-lite-0617 WALK_SCHED='ly-@0.20:25' CHARGE_BAND=999 BUDGET=960 ./scripts/xbox-session-detached.sh --owner gta --tag stageu-lite ./scripts/xbox-fair-ab-session.sh --probe frames-hist --order ABBA 'smb:_candidates/gta/stageu-lite-0617.dll' stageu-lite-0617
```

Critères : `stageulite:` présent avec `writes`/`bytes` > 0 des deux bras et
`undef=0` ; Δ µs/draw (B−A) de −1 à −2 avec IC95 excluant 0 ; `stageu` en
baisse dans `timers`/`phases` si disponible (sinon `n/a`, jamais `0`) ;
`DEVICE_LOST=0` ; preuve pixel identique. Verdict : `levier actif` si
Δ ≤ −1 µs/draw, IC excluant 0 et pixel identique ; `neutre` (Δ > −1 ou IC
incluant 0) ⇒ abandon du lot ; pixel divergent ou `DEVICE_LOST>0` ⇒ rejet,
corriger le trou, retester une fois.

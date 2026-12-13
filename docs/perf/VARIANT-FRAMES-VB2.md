# VARIANT-FRAMES-VB2 — histogramme portable + GVBS1 exact (build only, aucun run)

Branche `perf/frames-hist-vb2` depuis `76ae9448` (`c36ba73b`) : `docs/perf/hist-portable.patch`
appliqué (`git am`, 7 commits : sonde par image `sessionframes`, summary 5 buckets
demi-ouverts per-flip + legacy dérivé, armement explicite `GOWA_FRAMES_HIST` canonique +
alias historique, timer sema gate), puis cherry-pick de `f7e126d4`
(`perf(vblanksync)` : décomposition de l'attente vblank par flip, `GVBS1` dans
`frames.bin`), puis commit de build `400a9b02` (`poll_wait.h` requis par
`rsx_renderer.cpp` de `76ae9448`, absent de l'arbre GitHub, reprise inchangée md5
`d213cbd5…` depuis `1013d032`). Diff vs `76ae9448` : `frametimeline.h/.cpp`,
`rsx_renderer.cpp` (hooks `draw_begin/draw_end/submit` + stash `GFRM1`),
`wgpu_backend.cpp` (hooks draw/submit), `lv2/rsx.cpp`, `uwp_entry.cpp`
(sentinelle `sessionframes` → pose `GOWA_FRAMES_HIST`), `session.cpp`,
`tools/vblanksync_report.py`. **Aucun levier de rendu** : hooks gardés par
`env_on()`, chemin désarmé inchangé (1 branche/hook, 0 `now_ns()`, 0 ligne/fichier).

## Artefact déposé

`_candidates/gta/frames-hist-vb2-0838.dll` (63 596 032 o, md5
`bcd3b1aec8c8050fd6978519c431e589`, relu en flux NAS = bac) +
`frames-hist-vb2-0838.json` (md5 flux `bd0a673ee96716b7738f2c528a91df47`, conforme).
Build-id `frames-hist-vb2-0838`, `PS3BASE_BUILD_ID=frames-hist-vb2-0838`.

Bac neuf `gta-frames-vb2-0836` (`sbx_tjsruazaxm`, xlarge, clone GitHub direct
`perf/frames-hist-vb2` @`400a9b02` — aucun bundle/archive >50 Mo sur noext),
recette corrigée POSIX (toolchain explicite md5 `8374f61c…`, `poll_wait.h` md5
`d213cbd5…`, `out-gta` + `wgpu-native` repris du bac témoin `witness-posix` via
liens signés Harbor, md5 archives `52a00fa9…`/`046a785a…` vérifiés), cible unique
`ps3base_uwp`, `RelWithDebInfo`, `EXPORT_GATE=OFF`, `PS3BASE_BUILD_UWP_DLL=ON`,
profil `gta`/`BLES02219`, `-j8`, strip `--strip-all`.

Preflight `--profile gta` (outil à jour, ancre exacte, md5 `ef0b268a…`, depuis
`origin/main`) : `VERDICT: OK` (12 DLL importées == référence, `KERNEL32=77`,
`wgpu_native=51`, exports 6/6, delta PE = 0, build-id
`frames-hist-vb2-0838` lu à l'ancre exacte — chaîne adjacente à
`unversioned`/`id %s`, `ABI threading : OK`, toolchain `14-posix` présent,
`13-win32` artefact toléré). Chaînes binaires (ASCII + UTF-16LE, relu dans le
bac = NAS) : `sessionframes` (3 ASCII + 1 UTF16LE), `GOWA_FRAMES_HIST`
(3 ASCII + 1 UTF16LE), `sessionframes armed` (2 ASCII), `GVBS1` (1 ASCII),
`counters:` (1 ASCII), `frames-hist-vb2-0838` (1 ASCII), `frametimeline.csv`
(5), `frames.bin` (5).

Gardes NAS (flux SMB, lecture seule) : `xbox-nas-verify.py frames-hist-vb2-0838`
→ **ARMABLE** (exit 0, `SF+ GOWA+ ARM+ cpt 3/3`, md5 lu = md5 bac ;
`env.txt` absent, informatif — l'armement réel est la sentinelle) ;
`xbox-hist-verify.py smb:_candidates/gta/frames-hist-vb2-0838.dll` → **ARMABLE**
(exit 0 ; compteurs déduits du JSON : `counters:`, `armed:`, `vblanksync:`).
Dépôt par `smbclient put` en flux (lien signé Harbor → `put /dev/stdin`), jamais
de copie locale prise pour un dépôt (`DEPOSIT-PROTOCOL.md`).

## Ce que la sonde ajoute : le vb exact, sans `round()`

Le bras A historique `frames-hist-2332` (md5 `fbb1c43f067fded4ce823aa051a0584a`,
63 591 936 o) ne porte pas `GVBS1` : ses seuils `≥3 vb`/`≥4 vb` sont estimés par
`round(gap/16 667)` sur le gap entre flips. Cette estimation classe mal les
flips frontières (~26 % des flips près du seuil 3 vb d'après les relevés) et
introduit un biais de l'ordre de −6 pts sur `≥3 vb` — précisément le critère de
verdict des leviers (`Δ≥3 vb<0` exigé).

`GVBS1` remplace l'estimation par un comptage : pour chaque flip, le compteur
de ticks `g_vb_seq` (incrémenté par `vblank_tick()`) est lu au `flip_done`, et
le record porte le delta exact depuis le `flip_done` précédent
(`nb_vb_depuis_flip_precedent`), avec `vb_seq_at_flip_done`, `t_flip_done`,
`t_submit_done`, `t_present_done`, `attendu_vblank_us`,
`attente_pre/post_submit_us`. Émission : `emit_pending()` (thread FIFO) est
l'émetteur unique de `frames.bin` quand la sonde est armée — il écrit la paire
adjacente `GFRM1[n]` puis `GVBS1[n]` (80 o chacun, `flip_seq` = `frame` du
CSV), flushée à chaque paire (l'app console est arrêtée depuis le portail,
jamais de sortie propre). Le lecteur (`xbox-vb-dist.py` et la famille
histogramme) **priorise `GVBS1`** (`source=gvbs exact`) sur le log `vb=` puis
sur le gap estimé, et refuse de mélanger exact et estimé entre les deux bras
d'une même session appariée.

L'histogramme existant reste fourni tel quel : `sessionframes`/
`GOWA_FRAMES_HIST` arme la sonde complète — `frames.bin` (`GFRM1`/`GVBS1`),
`frametimeline.csv` (1 ligne/image, flushée), `frametimeline-summary.txt`
(`hist_*` 5 buckets demi-ouverts per-flip + p50…p99.9), et les `counters:`
habituels `wgpu` (draws/textures/views/pipelines/frame, bind_for/pre-t0) sont
inchangés. `vblanksync-2316` (`f7e126d4` sur `08d3889e`) portait `GVBS1` mais
pas les patches 3–7 (pas de 5 buckets, pas de `GOWA_FRAMES_HIST` canonique, pas
de timer gate) ; ce combiné les réunit sur `76ae9448`.

## Usage comme bras A (sans changer le rendu)

Utiliser `frames-hist-vb2-0838` **à la place de** `frames-hist-2332` comme bras
A de référence dès qu'une session doit décider sur `≥3 vb`/`≥4 vb` (verdict
levier `Δ≥3 vb<0`, `Δ≥4 vb` non dégradé) : même protocole d'armement (sentinelle
`LocalState\sessionframes` ou `GOWA_FRAMES_HIST=1`, preuve `sessionframes armed`
au log + `vblanksync: frames.bin GFRM1+GVBS1 stream open`), même rendu
(`76ae9448` + mesure seule), mais le seuil vb est lu exact. Conserver
`frames-hist-2332` pour les comparaisons historiques déjà situées en estimé
(ne pas mélanger les sources dans un même Δ).

```sh
cd /root/Dev/ps3/moteur/ps3base2   # scripts/xbox-fair-ab-session.sh (arbre de travail)
A_SRC='smb:_candidates/gta/frames-hist-vb2-0838.dll' \
A_MD5=bcd3b1aec8c8050fd6978519c431e589 \
A_SIZE=63596032 \
EXPECT_A_ID=frames-hist-vb2-0838 \
B_MD5=<md5-B> B_SIZE=<size-B> EXPECT_B_ID=<build-id-B> BUDGET=480 \
  scripts/xbox-fair-ab-session.sh --probe frames-hist --order ABBA \
  'smb:_candidates/gta/<build-id-B>.dll'
```

Même commande avec `--dry-run` d'abord (pré-contrôles seuls), puis sans
`--dry-run`. Ne lancer le bras B que si la lecture `GVBS1` est aussi disponible
côté B (ou accepter explicitement le Δ estimé-vs-exact, hors cas nominal) ;
sinon le bras A exact ne décide pas seul.

Invalidateurs : `sessionframes armed` absent, `frames.bin` absent ou paires
`GFRM1`/`GVBS1` désalignées, `hist_source=log-averaged`, `hist_total` ≠ flips
fenêtre, fenêtre effective divergente > 10 %, build-id mismatch, `counters:`
absent, `DEVICE LOST`/crash (restaurer `c36ba73b` avant relance). Aucun run,
aucune console dans cette livraison.

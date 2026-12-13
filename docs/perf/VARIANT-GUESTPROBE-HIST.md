# VARIANT-GUESTPROBE-HIST — guestprobe + histogramme portable (build only, aucun run)

Branche `perf/guestprobe-hist` depuis `perf/guestprobe` (`c2fbebb4` sur
`76ae9448` = `c36ba73b`), commit `e04d184b`. Application de
`docs/perf/hist-portable.patch` (59 666 o, md5 `39858d1f…`, sentinelle
seule, inerte quand désarmé) à `c2fbebb4` : la ligne
`guestprobe: f=… pre_draw_ms/inter_draw_ms/post_draw_ms/total_ms` et ses
hooks `guestprobe_on_flip(ticks())` / `guestprobe_on_draw(t0,t1)` sont
inchangés (vérifié par `git diff` : seul le hunk `method()` gagne
`frametimeline::draw_begin()/draw_end()`, `sync_decodes()` timé comme dans
le patch ; aucun hunk guestprobe touché).

Motif (`GUEST-BOUND.md` `1d3d8021`) : l’invité produit toutes les 33–47 ms,
`draw` ≈ 24 ms médian, reste 16–46 ms invité non attribué — (a) travail PPU
hors draw, (b) backpressure (`put_wait` monté à 9,59 ms `finishgate`),
(c) blocages. Sans histogramme par image, ni `p99.9` ni distribution des
vblanks ne sont lisibles ; `guestprobe-0248` (build de l’autre agent, sans
hist) ne porte ni `sessionframes` ni `GOWA_FRAMES_HIST`. Ce combiné scelle
la session BA `--probe frames-hist` contre le bras A officiel
`frames-hist-2332`.

## Artefact déposé

`_candidates/gta/guestprobe-hist-0252.dll` (63 593 472 o, md5
`a3368cb4c3d23892ea0dbaa0a8b96571`, relu en flux NAS = bac) +
`guestprobe-hist-0252.json` (3 984 o, md5 `723a0bada1e954a329e3471125019981`,
relu en flux). Build-id `guestprobe-hist-0252`
(`PS3BASE_BUILD_ID` cache CMake — l’env seul ne suffit pas, relu
`unversioned` au 1er build, corrigé au relink).

Bac neuf `gta-guestprobe-hist-0251` (`sbx_t4siz562vl`, xlarge, source clonée
GitHub `origin` public `perf/guestprobe-hist` @`e04d184b`), recette
corrigée POSIX (toolchain explicite build-local md5 `8374f61c…`,
`poll_wait.h` versionné md5 `d213cbd5…`, `out-gta` + wgpu repris du bac
témoin `witness-posix`, md5 wgpu `f4c6a94c…` vérifié), cible unique
`ps3base_uwp`, `RelWithDebInfo`, `EXPORT_GATE=OFF`, `-j8`, strip
`--strip-all`.

Preflight `--profile gta` : `VERDICT: OK` (12 DLL importées == référence,
`KERNEL32=77`, `libwinpthread-1=11`, exports 6/6, `wgpu_native=51`,
build-id `guestprobe-hist-0252` exact à l’ancre, delta PE = 0). Chaînes
binaires (ASCII + UTF-16LE, relu en flux NAS par `xbox-hist-verify.py`) :
`guestprobe:` (1 ASCII), `pre_draw_ms` (1 ASCII), `sessionframes`
(3 ASCII + 1 UTF-16LE), `GOWA_FRAMES_HIST` (3 ASCII + 1 UTF-16LE),
`GOWA_FRAMETIMELINE` (2 ASCII + 1 UTF-16LE), `sessionframes armed`
(2 ASCII), build-id (1 ASCII). Verdict vérifieur : `ARMABLE (exit 0)`,
compteur `guestprobe:` présent. Le pré-contrôle binaire `--probe
frames-hist` accepte donc ce bras B, contrairement à `guestprobe-0248`
(0 hit `sessionframes`/`GOWA_FRAMES_HIST` attendu).

## Ce que la sonde attribue

Thread FIFO producteur, `ticks()` (`__rdtsc`, même horloge que les deux
bornes `t0/t1` déjà lues autour de `draw()` dans `method()`) :

- `t_flip` = arrivée du paquet flip `0x102` (`present()` avant rendu) ;
- `pre_draw_ms` = `t_flip` → entrée du 1er `draw()` de la fenêtre ;
- `inter_draw_ms` = somme des sorties de `draw()` → entrée du `draw()`
  suivant (`draw()` exclus) ;
- `post_draw_ms` = sortie du dernier `draw()` → `t_flip` suivant
  (`present()`/submit inclus) ;
- `total_ms` = flip-to-flip complet ; `guestprobe-win` (60 flips) =
  moyennes `pre/inter/post/total` + maxima de fenêtre `w_*_ms`.

Coût : 1 `ticks()` par flip + les 2 `ticks()` déjà lus autour de `draw()`
réutilisés, rien d’ajouté par draw. L’histogramme (sentinelle
`LocalState\sessionframes` seule) ajoute par image : `gap_ms`,
`put_wait_us`, `sema_wait_us`, `sync_wait_us`, `stageu_us`, `submit_us`
(`frametimeline.csv`), 5 buckets demi-ouverts + `p50/p90/p95/p99/max`
(`frametimeline-summary.txt`), `frames.bin` GFRM1. Désarmé : 1
branche/hook, 0 `now_ns()`, aucun fichier.

## Comment on conclut (GUEST-BOUND)

| Indice en session | Lecture |
|---|---|
| `pre+inter+post` élevé **et corrélé** `put_wait_us`/`sema_wait_us` hauts, `draw` (≈24 ms) stable | **(b) Backpressure** : l’invité attend que le GPU libère — levier = profondeur de file GPU (moins de travail en vol pour libérer plus tôt), pas le CPU. |
| `pre/inter/post` élevé **sans** corrélation waits, `draw` stable, GPU libre tôt (`submit_us` bas, pas de complétion tardive) | **(a) Travail PPU hors draw** : le CPU invité tourne entre deux soumissions — profiler le PPU hors `draw()`. |
| Queues longues mais waits GPU bas et `draw` stable | **(c) Blocage** : verrous/I/O/audio — chercher le blocage, pas le GPU. |
| `post_draw_ms` seul dominant | Traîne `present()`/submit post-draw (stageu/submit CPU), à croiser avec `stageu_us`/`submit_us` par image. |

Le juge reste la distribution par image : `max` et `p99.9` du gap
(`frames.bin`/`frametimeline.csv`) en baisse concordante exigés pour un
effet — `fps`/`spikes/min` seuls ne tranchent pas. `guestprobe:` borne
l’attribution (a)/(b)+(c) ; `put_wait`/sémaphores tranchent (b) ;
`draw` stable/gonflé tranche (a) côté postes ; la complétion GPU
(`gpustamp`, hors cette DLL) reste le témoin file occupée/libre.

Invalidateurs : `sessionframes armed` absent, `frames.bin` absent ou
`hist_source=log-averaged`, `hist_total` ≠ flips de la fenêtre,
`guestprobe:`/`guestprobe-win` absents du log de manche, fenêtre effective
divergente > 10 %, build-id mismatch, `DEVICE LOST`/crash (restaurer
`c36ba73b` avant relance).

## Commande de session (dry-run d’abord, aucun run ici)

```sh
cd /root/Dev/ps3/moteur/ps3base2   # scripts/xbox-fair-ab-session.sh (arbre de travail)
A_SRC='smb:_candidates/gta/frames-hist-2332.dll' \
A_MD5=fbb1c43f067fded4ce823aa051a0584a \
A_SIZE=63591936 \
EXPECT_A_ID=frames-hist-2332 \
B_MD5=a3368cb4c3d23892ea0dbaa0a8b96571 \
B_SIZE=63593472 \
EXPECT_B_ID=guestprobe-hist-0252 BUDGET=480 \
  scripts/xbox-fair-ab-session.sh --probe frames-hist --order BA \
  'smb:_candidates/gta/guestprobe-hist-0252.dll'
```

Même commande avec `--dry-run` d’abord, puis sans. Budget BA par défaut
480 s (2 manches, une session). Restauration `c36ba73b` après chaque manche
prouvée par md5 en flux (exit 3 = restauration non prouvée ⇒ arrêt).

**Rendu identique par construction** : mesure seule — compteurs guestprobe
+ histogramme inerte désarmé ; aucun changement de comportement, de file,
de flip ni de rendu. Aucun run dans cette livraison.

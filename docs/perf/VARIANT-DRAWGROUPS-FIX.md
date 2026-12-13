# VARIANT-DRAWGROUPS-FIX — sonde corrigée : temps par classe de taille, distance retirée (mesure seule, aucun run)

Correctif de `drawgroups-0152` (`perf/drawgroups`, `ffbb96b6` → `c6152d3c`),
demandé par `DRAWGROUPS-RESULT` (« refaire avec drawgroups-fix ») : sur la
session 0152, le temps CPU par classe était à zéro (`dus1..5=0`,
`dus_unk=1431712=total_us`) et la distance jamais renseignée
(`d_lt1..d_gt100=0`, `d_unk=56056`, 100 %). On savait que 54 % des draws ont
<64 sommets, pas leur coût — or c'est ça qui décide d'un culling image
identique.

## Diagnostic (code + logs, aucun run)

1. **Temps perdu sur les `skip()`** : seul `dg_finish()` de fin réussie
   comptait ; les 11 `return skip()` post-classification perdaient temps et
   draw, et `dg_vcount` n'était posé qu'à la ligne 4033 (après l'essentiel
   du travail, `vcount` ligne 3564). Tout le temps des draws non réussis
   partait donc en `unk`.
2. **`draws=` faux** : le champ imprimait `total_us` (µs), pas un nombre de
   draws.
3. **Distance incalculable sur ce proxy** : la classe exigeait cumulativement
   `vdata[0]` présent, `vstrides[0]==16`, `index_count>=1`, constantes VP
   264 non nulles, premier sommet indexé valide et `w` fini `>0`. Preuve
   log réel (`run-vblank1-final.log` : `c264 0 0 0 0`, `tri0 … w 0.00 0.00
   0.00`) + session 0152 (`d_unk` = 100 %) : les constantes VP 264 sont
   nulles et `w=0` sur ce proxy. Sans run (interdit : BUILD seul), aucune
   preuve runtime contraire n'est accessible → la dimension est **retirée**
   plutôt que laissée à zéro.

## Correctif (un seul fichier, mesure seule)

`runtime/src/gpu/rsx_renderer.cpp` (+52/−58) :

- `dg_vcount = vcount` dès que `vcount` est connu (avant le test scissor) ;
  `dg_finish(ok)` appelé sur les 11 sorties post-classification
  (scissor/ring_alloc×3/upload×3/constant/vertex/readable/index/pipe/miroir
  wgpu) et `dg_finish(true)` en fin réussie. Les sorties pré-classification
  (avant `vcount`) restent sans charge, volontairement (`dg_vcount=0`).
- Bloc distance VP 264 supprimé (commentaire laissé) ; anciennes tranches
  `d[5]`/`d_us[5]`/`total` supprimées.
- Nouveau format de ligne, sans distance :
  `drawgroups: v1..v5 draws=Σv vus1..vus5 done done_us skipped skipped_us total_us`
- Contrôles portés par la ligne : Σ`vus` = `total_us` ; `draws` = Σ`v` ;
  `done`+`skipped` = Σ`v` ; `done_us`+`skipped_us` = `total_us` de `draw()`.
- Tranches taille inchangées : v1 <16, v2 16–63, v3 64–255, v4 256–1024,
  v5 >1024 sommets (`vcount=vmax-vmin+1`) ; fenêtre 60 `present()`, reset
  après émission. Aucun changement de rendu : compteurs uniquement.

Outil mis à jour (branche `discovery-split-interior`, commit `231e193e`) :
`scripts/xbox-drawgroups.py` lit le nouveau format (parts par taille en
nombre **et** temps, répartition `done/skipped`, cohérences ci-dessus,
candidats v1+v2 en marge exacte) et garde la lecture des anciens logs 0152
(bornes de Fréchet, garde-fou `d_unk`, bug `draws=` signalé) pour
comparaison. Tests synthétiques (format fix ×3 profils + ancien ×3) :
56/56 verts, aucun run.

## Build livré (bac neuf POSIX, BUILD seul)

Bac Harbor **neuf** `gta-drawgroups-fix-0514` (`sbx_m73hyinnix`, xlarge,
POSIX), clone `git` direct de `perf/drawgroups` @`c6152d3c` depuis GitHub
(aucun bundle/archive sur noext) ; `out-gta` + `wgpu-native` repris du bac
témoin `witness-posix` par lien signé `gridanchor-inputs.tgz` (md5
`6e97f80530e6937401de45eafb77879d` vérifié des deux côtés, 15 214 854 o) ;
patch histogramme portable appliqué en bac avant build (`git apply
--check` rc=0 ; sentinelle `LocalState\sessionframes` /
`GOWA_FRAMES_HIST` présente — `drawgroups-0152` seul ne portait aucune
chaîne hist, d'où ce patch comme sur les `-hist-*` livrées). Recette témoin
0152 (`docs/perf/VARIANT-DRAWGROUPS.md` §Build livré) :
`cmake/toolchain-posix.cmake` (GCC 14-posix explicite), `RelWithDebInfo`,
`PS3BASE_BUILD_UWP_DLL=ON`, `PS3BASE_EXPORT_GATE=OFF`,
`PS3BASE_UWP_PROFILE=gta`, `PS3BASE_UWP_TITLE_ID=BLES02219`,
`GENERATED_DIR=out-gta/ppu`, `SPU_NATIVE_GEN_DIR=out-gta/gen/spu`,
`GOWA_SPU_GENERATED_DIR=out-gta/spu`, `WGPU_DIR=third_party/wgpu-native`,
cible `ps3base_uwp` seule, `-j8`, `x86_64-w64-mingw32-strip --strip-all`,
`PS3BASE_BUILD_ID=drawgroups-fix-0514`.

Artefact : `_candidates/gta/drawgroups-fix-0514.dll` (63 593 472 o, md5
`ec7ef90dc73bd67834dde3caf1802612` relu en flux NAS = JSON NAS = copie locale ;
l'ancien `b66a078e…` était faux — voir `DRAWGROUPS-FIX-SESSION.md`) + `.json`
(md5 `d75eae906e6251e0d44ff685fe8f30f3` relu en flux NAS, 3 858 o,
`fields_to_extract`). Dépôt bac→NAS en flux (`sandbox_repo_serve` →
`curl | smbclient put /dev/stdin`, auth noext ; aucun bundle/archive sur
noext, aucun fichier >50 Mo dans `/tmp`). Préflight
`dll-preflight.py --profile gta` (en bac) : **OK** (rc 0) : 12 DLL,
`KERNEL32=77`, `libwinpthread-1=11`, `wgpu_native=51`, exports 6/6,
delta PE = 0, build-id `drawgroups-fix-0514` lu à l'ancre exacte. Chaînes
binaires (relues en bac) : `drawgroups: v1=` ×1, `drawgroups-fix-0514`
×1, `sessionframes` ×2, `GOWA_FRAMES_HIST` ×3, `done_us=%llu` ×1,
`d_lt1=%llu` ×0 (distance retirée). Aucun run console dans cette
livraison ; rendu identique (mesure seule).

## Ce que la session devra montrer

Lignes `drawgroups:` par fenêtre de 60 `present()` dans `ps3base.log` :

1. **Temps par classe cohérent** : Σ`vus1..vus5` = `total_us` fenêtre par
   fenêtre (= `done_us`+`skipped_us`), `draws=` = Σ`v1..v5` =
   `done`+`skipped`. C'est le critère du correctif : plus de temps en
   `unk`.
2. **Part nombre vs temps des petits draws** : `v1+v2` (<64 sommets) en
   nombre et en temps CPU — si dominants en nombre mais pas en temps, le
   coût fixe/draw ne rend pas le temps ; s'ils dominent dans les deux, le
   coût/draw est plat et un culling image identique rendrait ~leur part du
   temps. Outil : `python3 scripts/xbox-drawgroups.py ps3base.log`.
3. **Distance non mesurée** (retirée) : aucune conclusion par distance sur
   ce proxy ; un levier distance exigerait une autre voie (empreinte
   écran), pas VP 264.
4. Contrôles : `draws` drawgroups ≈ `g_stats.draws` de la fenêtre ;
   `total_us` ≈ temps draw CPU (`renderer per frame`).

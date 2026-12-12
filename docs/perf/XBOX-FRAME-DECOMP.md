# Xbox — où partent les 44 ms d'une image de GTA

Source : journaux console `run2-ref/ps3base.log` (référence `c36ba73b`) et
`run-base76/ps3base.log` (combinaison), fenêtre de marche de 60 s
(112,8–169,8 s pour la référence, 86,5–148,5 s pour base76). Aucune
optimisation n'est proposée ici : uniquement la décomposition mesurée.

## Référence `c36ba73b` — 26,05 fps, 38,4 ms/image

| étage | mesure | part de l'image |
|---|---|---|
| Thread RSX/renderer, `draw()` complet | **23,5 ms** médian (26 échantillons, 20,9–25,7) | **61 %** |
| dont `before mirror` | 6 µs/draw × ~1 041 draws = **6,2 ms** | 16 % |
| dont **mirror wgpu** | **16 µs/draw × ~1 041 = 16,7 ms** | **44 %** |
| présentation / fence / submit | **0,00 ms** (`renderer per frame`, `present 0.0`, `fence 0.0`) | 0 % |
| FIFO RSX | busy **79,5 %**, idle 20,5 % | — |
| vblank | 2,2–2,5 vblanks/flip, intervalle 16,68 ms | le flip attend le renderer |
| reste = attente du prochain vblank | **~14,9 ms** (38,4 = 2,3 vblanks × 16,68) | 39 % |

Les `slowframe` de la fenêtre (33) ont un gap médian de 54,3 ms, un `draw` médian
de 23,6 ms et 938–989 draws : le renderer est déjà à ~24 ms sur ces images.

## `base76` — 22,3 fps, 44,8 ms/image

| étage | mesure |
|---|---|
| Thread RSX/renderer | **26,2 ms** médian (20,8–35,0) |
| `before mirror` | **9 µs/draw** (+3 µs vs référence) |
| mirror | **16 µs/draw** (inchangé) |
| draws/frame | 883–963 sur les slowframes, 1 204–1 413 selon l'outil (+16 à +37 %) |
| FIFO busy | 71 % |

Le mirror Xbox n'a pas bougé (16 µs/draw) ; le `before mirror` a régressé de
3 µs/draw (~3 ms/image) et la hausse des draws/frame ajoute le reste. Le gain
VM (present/submit 10–19 → 0,25 µs) ne se transpose pas : sur Xbox `present`
valait déjà 0,00 ms.

## Chemin critique et cible

1. **Chemin critique : thread RSX/renderer, étape mirror wgpu — 16,7 ms/image
   (44 %)**, puis `before mirror` 6,2 ms (16 %). Le FIFO est occupé 79,5 %.
2. Le reste (~14,9 ms) est du PPU/SPU/attentes, non attribué par ces journaux.
3. **Prochaine cible** : les 16 µs/draw du mirror Xbox (appels wgpu/D3D12 par
   draw), pas le submit/present ; et supprimer la régression de 3 µs/draw du
   `before mirror` de la combinaison.

## Lecture du budget

La trame fait **2,3 vblanks** (2,2–2,5 mesurés, 16,68 ms chacun) : le renderer
termine ses 23,5 ms au milieu d'une période vblank et le flip attend le suivant.
Le PPU et les SPU tournent en parallèle (CPU 295 %, FIFO idle 20 %, 763
`usleep 130` RenderQueue par 60 s) ; ils ne sont pas sur le chemin critique
tant que le renderer reste au-dessus de 16,7 ms. La cible est donc le renderer :
mirror 16,7 ms + before 6,2 ms. Une sonde PPU/SPU reste utile pour confirmer la
marge, mais elle n'est pas nécessaire pour nommer le chemin critique.

Pour la détailer, une **session console unique avec une DLL de sonde** (même
code `c36ba73b`, timers seuls) enregistrerait par image :

- PPU : temps de calcul guest vs temps passé dans `sys_timer_usleep`, l'attente
  de flip et les attentes LV2 (le runtime a déjà `PS3BASE_CRITPATH=1` pour les
  attentes PPU et les jobs SPU) ;
- SPU : temps occupé par job/thread SPU et temps d'attente du PPU sur les
  événements SPU ;
- renderer : `before mirror`, `mirror`, `submit` par draw et par image ;
- présentation : attente vblank réelle.

Sortie : une ligne CSV par image, 60 s de marche, même trajet `ly-@0.20:62`.
La DLL `c36ba73b` reste sur `gta-unif` (md5 `c36ba73bee…`, 69 076 418 o) en
attendant ; la DLL de sonde serait déployée puis la référence restaurée.

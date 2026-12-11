# GTA San Andreas, en jeu, depuis la console (`unifie`)

Paquet `local.privategrove.unif_6w2t429x7kbpe` (coquille 0.8.282.0), disque
`BLES02219`, lift `out-gta`, backend wgpu/D3D12, run `/tmp/unif/r6.log`
(94,99 s de journal), capture `preuve/gta-unifie-en-jeu.png`.

## Ce qui a été corrigé pour y arriver

- **`TROPDIR` dans l'arbre du disque.** Le paquet n'embarquait pas
  `PS3_GAME/TROPDIR/`, chemin que l'hôte connaît pourtant (`s_fix.txt:13744`).
  Sans lui, `sceNpTrophyRegisterContext` ne rend rien ; avec,
  `registered (33 trophies, status 3)` à 3,014 s (`r6.log:487`), et le thread
  `TrophyThread` démarre.
- **Coquille 0.8.282.0** (`grove-0.8.282.0-signed.msix`) : c'est elle qui
  présente en plein écran. Le runtime reste en `GOWA_FULLSCREEN=0`
  (`r6.log:2`) et la capture sort quand même en 1920x1080 — le plein écran
  vient de l'hôte, pas d'un drapeau.
- **Contournement audio retiré** : `GOWA_AUDIO=1` (`r6.log:2`), plus de
  `GOWA_AUDIO=0` posé par `uwp_entry.cpp`. Le device s'ouvre réellement :
  `WASAPI output opened, buffer 4800 frames` à 2,682 s (`r6.log:58`).
- **Appui de manette injecté** : `cross@1:0.6` (`vpad.txt`), un appui de 600 ms
  à t=1,0 s. Assez pour sortir du menu et laisser le film se dérouler.

## La capture

`/tmp/unif/preuve/gta-unifie-en-jeu.png` — 1920x1080, 1 569 405 o,
md5 `d35e7fea8c8f460b328e1682cfaa2996`, luminance moyenne **94,7**,
**93,3 %** de pixels allumés.

- **CJ**, débardeur blanc, jean bleu, de profil, devant la **palissade de bois**
  de Grove Street ; mur de pierre au premier plan, ciel bleu, ombres portées.
  Pas de bandes noires, pas de plan de cinématique : c'est la caméra de jeu.
- **HUD complet** : **07:05** et **$350** en haut à droite, barre de vie rouge
  sous l'argent, **icône de poing** à côté ; radar circulaire en bas à gauche
  avec le marqueur **CJ** et la rose des vents (**N**).

## Le runtime, dans le même journal

```
I   2.682222 [ 3440] cellAudio: WASAPI output opened, buffer 4800 frames
I  19.565759 [  784] ppu: thread 0x100000a 'Movie' exit 0x0 lr=0x30004ea4
I  92.468067 [ 1716] rsx: flip 3961 (buffer 0) worst 94.9 ms, >50ms 2, >100ms 0
I  94.699725 [ 1716] wgpu: game clear #4500 ... (draws 36783) tgt 0x14d0000 main 0 1280x720
```

Le film quitte à 19,57 s, les draws montent à 36 783 (`game clear #4500`,
37 200 au dernier profil `drawprof2`) et 3 961 flips sont présentés : la scène
de la capture est rendue par le jeu, pas composée à la main.

## Ce qui reste ouvert

- **Compteur d'images** : `GOWA_FPS_OSD=1` est bien lu, mais
  `osd::draw` n'est appelé que par `runtime/src/gpu/presenter.cpp:1258`
  (Vulkan). Le backend wgpu de la console ne l'appelle pas : aucun compteur
  dans la capture. Il faut un chemin d'OSD wgpu, ou un drapeau qui le dise.
- **À-coups** : `flip 3781 worst 2261.6 ms, >50ms 12, >100ms 8` puis
  `flip 3901 worst 2026.0 ms` (`r6.log:23012`, `:24190`) — deux gels de ~2 s
  entre 81 s et 90 s, sans erreur dans le journal. Non expliqué.

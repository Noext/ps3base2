# Overlay de diagnostic : quatre niveaux, communs à tous les titres

Le panneau est une fonctionnalité du runtime, pas d'un jeu : aucun chiffre n'est
propre à un titre, et rien dans `overlay.cpp` ne teste une identité de jeu.
L'échelle est définie une seule fois dans `runtime/src/gpu/overlay.h`.

Il est dessiné dans la trame BGRA qui part à l'écran :

- niveaux 2 et 3 : dans `capture_frame_for_host()`, juste avant que la trame soit
  publiée (`runtime/src/gpu/wgpu_backend.cpp`) — c'est la voie que la coquille
  console copie. Le bureau, lui, présente `g.color` directement et ne voit donc
  aujourd'hui que le niveau 1 ;
- niveau 1 : dans la copie rendue au shell (`uwp_entry.cpp`) sur console, et dans
  le quad du présentateur sur PC (`wgpu_backend.cpp`) — les deux sont bornés au
  niveau 1 exactement, pour qu'aucune image ne porte deux overlays superposés.

Niveau 0 par défaut.

## 1. Les quatre niveaux

| niveau | ce qu'il affiche | coût |
|---|---|---|
| **0** | rien, et rien n'est collecté | une charge atomique par appel de `read_frame` |
| **1** | `FPS 60 16MS` : flips RSX de l'invité, intervalle entre images | une rasterisation CPU de 11 caractères par image |
| **2** | + `MIN AVG MAX` sur une seconde, `CPU THR MEM`, et un graphe de 168 échantillons | rasterisation du panneau + un échantillon par image |
| **3** | + ce que le runtime a fait sur cette trame : `DRAW n TOT n`, `PIPE n/n SHAD n/n`, `TEX nN n/nMB BUF nN n/nMB`, `READ nF nMB TOT nF`, `SLOWSC n WORST #n nUS`, `SPUGRP n`, et la ligne `SPIKE` | drain d'atomics par image + dix lignes de texte |

Le graphe a une colonne par image, verte sous 20 ms, jaune sous 50 ms, rouge
au-delà, avec la ligne des 16,7 ms en gris. Un pic de 300 ms sature la colonne :
c'est voulu, ce qui compte est qu'il saute aux yeux.

`SPIKE` garde le dernier dépassement au-dessus de 50 ms, et seulement celui-là :

```
LVL 3 SPIKE 87MS PIPE 4 SHAD 4 TEX 12MB READ 9/40MB DRAW 812 SC 2 #27 41000US
```

Lecture : `PIPE`/`SHAD` non nuls = compilation au premier usage ; `TEX`/`BUF` =
uploads ; `READ` = streaming ; `SC` = syscalls de l'invité à 2 ms ou plus, `#27`
étant le numéro du pire appel et `41000US` sa durée. Tout à zéro sur une image
longue = la cause est côté invité (chargement, attente), pas dans le renderer.

## 2. Changer de niveau sans recompiler

Le fichier `LocalState\fps_overlay` **contient le niveau** :

| contenu | niveau |
|---|---|
| absent | 0 |
| présent, aucun chiffre lisible | 1 (compatibilité avec l'ancien interrupteur) |
| `0` | 0 |
| `1`, `2`, `3` | ce niveau |
| un chiffre au-delà de 3, ou `12` | le premier chiffre trouvé, ramené à 3 au plus |

Le fichier est lu **une fois au démarrage** (`uwp_entry.cpp`, bloc `fps_overlay`)
et recopié dans `PS3BASE_FPS_OVERLAY`, qui est aussi le réglage de PC et du web.
Deux lignes de journal le disent :

```
runtime: LocalState fps_overlay -> overlay level 3
runtime: LocalState\fps_overlay says 0, overlay off
```

Aucune des deux signifie que le fichier est absent, donc niveau 0. Le dépôt du
fichier par le portail, avec les commandes et la relecture, est dans
`docs/xbox/compteur-fps.md`.

## 3. La combinaison manette

`select` (View) + L1 + R1 tenus une seconde font défiler `0 → 1 → 2 → 3 → 0`,
sans relance. Une impulsion par maintien : il faut relâcher pour repasser.

- lue dans `fill()`, au dernier moment, quand le pad est final ;
- les trois bits sont **masqués** avant l'écriture en mémoire invitée
  (`b[2] & 1`, `b[3] & 0x0C`, pressions `b[16]` et `b[17]`), le titre ne voit
  jamais la combinaison ;
- le niveau est écrit dans `<GOWA_ROOT>\fps_overlay` (`persist()`), et le fichier
  est supprimé au niveau 0 ;
- journal, une ligne par maintien :

```
pad: hotkey: select+L1+R1 held 1s -> overlay level 2 (saved)
```

`NOT saved` à la place de `saved` : le niveau a changé pour la session mais
l'écriture a échoué (pas de `GOWA_ROOT`, disque en lecture seule).

## 4. Diagnostiquer une chute

1. déposer `3`, relancer, jouer jusqu'à la chute ;
2. lire la ligne `SPIKE` à l'écran : elle nomme les compteurs du dernier
   dépassement, donc la cause probable ;
3. prendre une capture avec `/ext/screenshot` pendant que la chute est visible,
   pour garder la preuve et relire les chiffres hors du jeu ;
4. comparer avec `gowa.log` : les lignes `SLOWCREATE pipeline`, `SLOWREAD`,
   `slowframe` et `flip N worst` donnent le détail horodaté que l'écran résume.

La règle de lecture est simple : ce qui monte dans `SPIKE` sur l'image lente est
la cause ; ce qui reste à zéro est innocent pour cette image.

## 5. Lisibilité

Glyphes 3x5 à l'échelle 4, soit 12x20 px par caractère et 24 px de ligne, sur un
panneau qui laisse passer 28 % de l'image d'origine : blanc sur fond sombre, donc
lisible en 1080p comme en 720p. La ligne `SPIKE` est la seule en rouge. Le panneau
est rasterisé dans la trame 1280x720 avant l'étirement de la coquille, donc il
grandit avec l'image.

## 6. Où c'est dans le code

| fichier | rôle |
|---|---|
| `runtime/src/gpu/overlay.h` | l'API : échelle, `cycle_level`, `persist`, compteurs |
| `runtime/src/gpu/overlay.cpp` | amorçage, compteurs, rasterisation, `SPIKE` |
| `runtime/src/platform/uwp_entry.cpp` | lecture du fichier, niveau 1 sur la copie |
| `runtime/src/gpu/wgpu_backend.cpp` | panneau des niveaux 2-3 à la publication ; compteurs du renderer |
| `runtime/src/hle/cellPad.cpp` | la combinaison, son masquage, la persistance |
| `runtime/src/ppu_runtime.cpp` | durée des syscalls (niveau 3) |
| `runtime/src/lv2/fs.cpp` | compteur de lectures et leur durée |
| `tests/overlay_levels.cpp` | la table d'amorçage et le cycle, sans GPU |

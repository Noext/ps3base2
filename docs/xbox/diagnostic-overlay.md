# Overlay de diagnostic : quatre niveaux, changeables sans recompiler

Le compteur FPS est devenu un overlay à quatre niveaux, commun à tous les titres :
aucun chiffre n'est propre à un jeu (`runtime/src/gpu/overlay.h:1-19`). Il est
dessiné dans la trame BGRA affichée (`uwp_entry.cpp:244`). Niveau 0 par défaut.

## 1. Les quatre niveaux

| niveau | ce qui s'affiche | coût quand il tourne |
|---|---|---|
| **0** | rien | une charge atomique et une branche par trame |
| **1** | `FPS 60 16MS` : flips RSX de l'invité, intervalle entre images | le même |
| **2** | + `MIN n AVG n MAX n MS` sur une seconde, `CPU n% THR n MEM nMB`, graphe de 168 échantillons et sa ligne des 16,7 ms | + une horloge, un échantillon par image |
| **3** | + ce que le runtime a fait sur cette trame : `DRAW`, `PIPE`/`SHAD` (cette trame et total), `TEX`/`BUF` en Mo, `READ` (fichiers et Mo), `SPUGRP`, `SLOW`, et `SPIKE`, la cause de la dernière image au-dessus de 50 ms | + un drain d'atomics par image |

Niveau 2 : `overlay.cpp:433-446`, niveau 3 : `:447-465` ; `SPIKE` garde le dernier dépassement (`:416-426`).

## 2. Changer de niveau sans recompiler

Un paquet UWP ne reçoit pas de variable d'environnement : le niveau est dans `LocalState\fps_overlay`, lu une fois au démarrage (`uwp_entry.cpp:403-437`).

- **absent** : rien n'est posé, le niveau reste 0 ;
- **`1`, `2`, `3`** : ce niveau, recopié dans `PS3BASE_FPS_OVERLAY` ; `0` explicite
  éteint, au-delà de 9 ramené à 3, seul le premier chiffre compte ;
- **présent sans contenu** ou sans chiffre lisible (CRLF, texte) : **1**, par
  compatibilité avec l'ancien interrupteur qui ne testait que l'existence.

Dépôt et relecture : `docs/xbox/compteur-fps.md` (§ afficher) ; preuve après relance
(`uwp_entry.cpp:431`, `:434`) : `runtime: LocalState fps_overlay -> overlay level 3`,
ou `runtime: LocalState\fps_overlay says 0, overlay off`. Sur PC et sur le web,
`PS3BASE_FPS_OVERLAY` (`overlay.cpp:57-67`) : absente = 0, non numérique = 1, bornée à 3.

## 3. La combinaison manette

View (le *select* PS3) + L1 + R1 tenus **une seconde** font défiler
`0 -> 1 -> 2 -> 3 -> 0` et écrivent le niveau (`cellPad.cpp:316-352`). Le combo
est lu quand la manette est finale — hôte, script et vpad appliqués — puis
masqué : `b[2] & 0x01` et `b[3] & 0x0C` sont retirés, pressions `b[16]`/`b[17]`
comprises. Un bouton seul passe intact, la bascule ne part qu'une fois par
maintien ; l'horloge est murale. Une ligne par maintien (`:341`) :

```
pad: hotkey: select+L1+R1 held 1s -> overlay level 2 (saved)
```

`NOT saved` au lieu de `saved` : le niveau a changé pour la session mais `persist()`
a échoué (`GOWA_ROOT` absent, écriture refusée). La persistance écrit `'0'+niveau`
dans `<GOWA_ROOT>/fps_overlay`, et supprime le fichier au niveau 0 (`overlay.cpp:122-138`)
— sur console c'est `LocalState` ; contrôle : `grep hotkey gowa.log`.

## 4. Diagnostiquer une chute

Mettre le niveau 3, jouer jusqu'à la chute sans y toucher, puis lire `SPIKE` :
elle donne les compteurs **de cette trame-là**. Prendre ensuite une capture :

```sh
curl -sS -k -o /tmp/shot.png "https://<ip>:11443/ext/screenshot"   # PNG 1920x1080
```

Lecture de `LVL 3 SPIKE 87MS: PIPE 4 SHAD 4 TEX 12MB READ 9/40MB DRAW 812 SC 2` :

- `PIPE`/`SHAD` non nuls : compilation de pipeline ou de shader **au premier
  usage** de cet effet. Cache froid, pas boucle lente ; cible = préchauffage.
- `TEX`/`BUF` en Mo : uploads ; pic isolé = ressource créée à la volée, pic répété = streaming.
- `READ` (fichiers, Mo) : lectures disque ; gros `READ` + `SLOW` élevé = streaming, pas
  GPU. `SC` compte les appels lents de l'invité (syscall, lecture ≥ 8 ms, `:182-198`).
- Tout à zéro sur une image de 90 ms : cause hors de ces compteurs, côté invité
  (code PPU recompilé, attente) ou côté hôte. Pas de conclusion au GPU.

## 5. Lisibilité

Glyphes 3x5 à l'échelle 4, soit 12x20 px par caractère et 24 px par ligne à 720p
(`overlay.cpp:206-208`, `:259-282`) ; la coquille étirant la trame en 1920x1080,
cela fait 18x30 px à l'écran. Panneau assombri à 72/255, soit **28 % de la
lumière d'origine** (`:246-257`). Graphe coloré par image — vert sous 20 ms,
jaune sous 50 ms, rouge au-delà (`:329-331`) — avec la ligne des 16,7 ms en gris
(`:339-345`) ; `SPIKE` est la seule ligne en rouge (`:478-479`).

## 6. Où c'est dans le code

| rôle | fichier:lignes |
|---|---|
| contrat des niveaux, API | `runtime/src/gpu/overlay.h:1-19`, `:28`, `:31`, `:38` |
| amorçage par `PS3BASE_FPS_OVERLAY`, bornage | `runtime/src/gpu/overlay.cpp:57-67` |
| `level()` / `set_level()` / `cycle_level()`, persistance | `overlay.cpp:110-118`, `:122-138` |
| compteurs alimentés par le runtime | `overlay.cpp:149-200` |
| texte, panneau, graphe, composition de la trame | `overlay.cpp:206-346`, `:375-483` |
| appel du dessin, sur console | `runtime/src/platform/uwp_entry.cpp:230-248` |
| lecture du fichier de niveau | `uwp_entry.cpp:403-437` |
| combo manette, masquage, journal | `runtime/src/hle/cellPad.cpp:316-352`, journal `:341` |

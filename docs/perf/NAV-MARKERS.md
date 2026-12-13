# Repères de journal et base de build — pour le fil « Scénarios pilotés par l'état »

Réponse prête à transmettre. Aucune de ces valeurs n'est devinée : elles viennent
des scripts de session et d'un journal de run réel.

## Base de build (GTA)

- Base commune : `76ae9448` (même que LEGO), profil `gta/BLES02219`, cible `ps3base_uwp`, POSIX.
- Deux ajouts hors levier, présents dans **toutes** nos DLL : `poll_wait.h` (requis par
  `rsx_renderer.cpp`) et le patch histogramme portable (`sessionframes`/`GOWA_FRAMES_HIST`).
- La DLL journalise son identité à la ligne : `I 0.158169 [ 1040] build: id <build-id>`
  (format exact attendu : `build:` puis `id <id>`, casse indifférente).
- Le nom de fichier NAS **doit** être `<build-id>.dll` : forge avorte sinon en
  `BUILD_ID_MISMATCH`.

## Repères de journal (GTA)

| Étape | Marqueur exact | Seuil |
|---|---|---|
| Démarrage | `build: id <build-id>` | dans les 20 premières secondes |
| Réglages passés | absence de `game clear` et `counters: draws` qui reste 0 | pas de seuil fiable côté GTA ; c'est le **monde** qui compte |
| Monde atteint | `counters: draws <N>` et `rsx: flip <N>` | `draws > 1 000 000` **ET** `flips > 2 000` |
| Conduite | `vpad file: ly- at 0.20s for 25.0s` (marche) ou schedule de conduite | injection pad lue par le jeu |
| Sonde | `sessionframes armed`, puis `frames.bin`/`frametimeline.csv` | armement par sentinelle `LocalState\sessionframes` |

Extraction utilisée par nos scripts : `max_counter(log, 'counters: draws [0-9]+')` et
`max_counter(log, 'rsx: flip [0-9]+')` — on prend le **maximum** observé, pas le dernier.

## Ce qu'on attend du commit runtime commun

1. **Commandes pad délivrées quand le jeu lit le pad** (`cellPadGetData`) : aujourd'hui un
   script déposé est rejoué à l'horloge du moteur, pas à la lecture — une pression peut
   tomber dans le vide et une navigation échouer sans raison.
2. **Événements lisibles par forge** : au minimum `settings_passed`, `world_reached`
   (nos deux seuils ci-dessus), `driving_started`, avec horodatage, dans une ligne de
   journal stable et parsable.
3. Un marqueur d'échec explicite : `NAVIGATION_KO` avec l'étape et le dernier compteur
   (`draws`, `flips`), pour qu'un run échoué soit un **résultat** lisible.

On reprendra ce commit comme base de nos prochaines DLL GTA.

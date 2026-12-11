# Données de jeu en lecture seule : sur le partage, pas dans `LocalState`

`disc`, `fw`, `TROPDIR` (~40 Go) n'ont rien à faire dans `LocalState` : copie complète à chaque réinstallation, perdue avec l'identité du paquet, et le portail ne crée même pas le conteneur (`POST folder` rend 200 sans rien créer). Le partage `\\192.168.100.100\xbox-dev\gta-unif`, déjà source du déploiement, devient donc aussi la source des données, lue en place.

## Règle

Racine = `InstalledLocation\Game` si ce dossier existe, sinon `LocalState` ; pas de configuration, la présence décide. Preuve, une ligne de log : `runtime: data root = <chemin> (InstalledLocation\Game|LocalState)`

## Mise en page du partage

```
gta-unif\
  Game\disc\   le disque du jeu extrait (PS3_GAME, .sdat)
  Game\fw\     le firmware 4.8x déchiffré, TROPDIR inclus
  TROPDIR\     les polices de cellFont, hors Game (chemin absolu du jeu)
  bin\         outils côté hôte, jamais lus par la console
  out-gta\     sorties rapatriées de la console, jamais lues par le runtime
```

## Copie

Portail → sandbox → `smbclient put`, jamais par le poste de travail : les octets ne traversent ni la session ni un `scp` ; le sandbox télécharge et pousse directement.

## Invariant

`LocalState` garde l'écrivable — `vfs\` (cache, shaders, réglages) et `savedata\` — et rien n'en est supprimé avant qu'un lancement ait prouvé la lecture NAS : exécution réussie et sauvegarde écrite, ensuite seulement l'ancien `disc` peut partir.

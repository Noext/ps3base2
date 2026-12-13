# Runs GTA : `gta_walk` uniquement

Décision de Maxime (13/12) : **plus jamais `gta_drive`**.
Rien ne détecte la prise d'une voiture dans les scénarios forge, et la marche en
ligne droite a demandé trois jours à stabiliser. Le scénario voiture est **hors
périmètre** jusqu'à nouvel ordre.

## Règle

- Tout run GTA part en `scenario_code: "gta_walk"`, `max_duration_s` 420 à 600.
- `probes: {"watchdog_identical": 0}` (sinon faux `frozen_screen`).
- Aucun agent ne travaille sur la détection de véhicule ni sur `gta_drive`.
- Si aucune DLL neuve n'est prête, on remet un **passage de base** `gta_walk`
  plutôt que de laisser la console libre.

## Annulé

`run-1797158428289922565-348403` (`gta_drive`, 600 s) — annulé par le superviseur
avant exécution. Les deux passages `gta_walk` de base restent en file.

# Live A/B — protocole ABA en un démarrage

Ne pas lancer sans feu vert explicite.

Pourquoi : les kill-switches sont lus une fois (static getenv) —
16 min/candidat en externe. Les patchs `texmemo2-live` et
`ringbatch-live` relisent une sentinelle `LocalState` toutes les
60 frames : un démarrage suffit.

## Caméra fixe

Nav `cross@` jusqu'au monde inchangée, puis `vpad.txt` vide
déposé et relu : position/orientation figées. Après cette
injection, aucune entrée, aucune réécriture de `vpad.txt`.

## Séquence (un démarrage)

Sentinelle déposée avant lancement → `off` 60 s → retirée → `on`
60 s → redéposée → `off` 60 s. Latence ≤60 frames (≈2 s à 30 fps) ;
chaque régime n'est validé que sur sa ligne `live: mode=on|off`.
Sentinelle créée dans `LocalState` par le portail (même mécanisme
que `vpad.txt`), relue après dépôt et retrait.

## Analyse

Fenêtres par image resserrées de 5 s ; `off1` ancré au dépôt
fixe. Dérive `off1/off2` >2 % : `off1` rejetée. Sinon deux `off`
contre `on`. Invalide : séquence ≠ `off,on,off`, `DEVICE LOST`,
régime <300 images.

```sh
xbox-live-ab-session.sh --dry-run <dll-*-live> <tag>
xbox-live-ab-session.sh <dll-*-live> <tag>
xbox-live-ab-session.sh --validate-only live-session-<tag>
```

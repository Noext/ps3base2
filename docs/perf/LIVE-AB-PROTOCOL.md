# Live A/B — protocole en phases (un démarrage)

Ne pas lancer sans feu vert explicite.

Pourquoi : les kill-switches sont lus une fois (static getenv) —
16 min/candidat en externe. Les patchs `*-live` relisent une
sentinelle `LocalState` toutes les 60 frames : un démarrage suffit.

## Variantes et sentinelles

| Variante | Sentinelle `LocalState\` |
|---|---|
| `texmemo2-live` | `texmemo_off` |
| `ringbatch-live` | `ringbatch_off` |
| `pollless-live` | `pollchunk_off` |
| `unifone-live` | `unifone_off` |
| `putspin-live` | `putspin_off` |

`--sentinel <nom>` force ; sinon déduit du build-id de la DLL.
Avant déploiement, les chaînes sentinelle **et** `live:` doivent
être présentes dans le binaire local (sinon exit 2).

## Caméra fixe

Nav `cross@` jusqu'au monde inchangée, puis `vpad.txt` vide
déposé et relu : position/orientation figées. Après cette
injection, aucune entrée, aucune réécriture de `vpad.txt`.

## Phases (un démarrage)

`--phases off:60,on:60,off:60[,on:60]` (défaut ABA). Alternance
stricte, ≥10 s/phase, au moins un `off` et un `on` ; `ABAB`
(`off,on,off,on`) moyenne mieux la dérive. Latence ≤60 frames
(≈2 s à 30 fps) ; chaque phase n'est validée que sur sa ligne
`live: mode=on|off` (camplitudes `frame/saved/emitted` journalisées).
Sentinelle créée dans `LocalState` par le portail (même mécanisme
que `vpad.txt`), relue après chaque dépôt et retrait.

## Analyse (automatique)

Fenêtres par phase bornées par les lignes `live:` (±5 s) ; phase 1
ancrée au dépôt fixe. Tableau par phase : flips, moy/p50/p95/p99 ms,
≥50/>100 ms par **somme de blocs** (`>50ms`/`>100ms` sont par bloc
de 60 flips, jamais cumulatifs), draws. Comparaison on vs off :
Δ moy ms et ≥50 ms agrégés. Dérive première `off` vs suivantes
>2 % : phase rejetée (chauffe). Invalide : séquence ≠ phases,
`DEVICE LOST`, phase <300 images.

```sh
xbox-live-ab-session.sh --dry-run <dll-*-live> <tag>
xbox-live-ab-session.sh --phases off:60,on:60,off:60,on:60 <dll-*-live> <tag>
xbox-live-ab-session.sh --validate-only live-session-<tag>
```

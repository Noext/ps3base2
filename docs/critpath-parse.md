# Lire une trace `GOWA_CRITPATH`

`tools/critpath_parse.py` lit le fichier binaire produit par
`runtime/src/critpath.cpp` (base `76ae9448`) et rend les attentes PPU par site,
leur part de la trame, et les jobs SPU. Il ne dépend que de la bibliothèque
standard Python 3.

## Format du fichier

Tout est en little endian. En-tête de 16 octets, puis des enregistrements
répétés jusqu'à la fin du fichier.

| offset | taille | champ |
|---|---|---|
| 0 | 8 | magie `CPATH3\0\0` (`CPATH1`/`CPATH2` acceptés) |
| 8 | 8 | `double tsc_hz` : cycles par seconde, calibré au démarrage |
| 16 | 8 | `uint32 tag`, `uint32 thread_id` |
| +8 | 40 | si `tag == 1` : nom du thread, terminé par NUL |
| +8 | 4 | si `tag == 2` : `uint32 count` |
| +12 | 48 × count | si `tag == 2` : les `count` événements `Ev` |

`Ev` fait 48 octets :

| offset | taille | champ | sens |
|---|---|---|---|
| 0 | 8 | `t0` | début, en cycles TSC |
| 8 | 8 | `t1` | fin, en cycles TSC |
| 16 | 4 | `a` | objet, adresse ou numéro selon le type |
| 20 | 4 | `b` | argument |
| 24 | 4 | `c` | argument |
| 28 | 4 | `d` | `LR` invité : le site d'appel |
| 32 | 4 | `e` | valeur observée |
| 36 | 1 | `type` | 1 frame, 2 wait, 3 syscall, 5 job, 6 store, 7 flip, 8 kick, 9 push |
| 37 | 1 | `kind` | 2 counter, 3 batch-finish, 4 batch-add, 6 wws-list, 7 edge-prev, 8 graph-spin, 10 rsx, 12 edge-guard |
| 38 | 1 | `depth` | imbrication ; 0 = attente de premier niveau |
| 39 | 1 | `pad` | nombre de `usleep` traversés |
| 40 | 8 | `f` | charge utile (listes, attentes SPU) |

Le writer ajoute un enregistrement toutes les 20 ms et fait `fflush` toutes
les 5 s. Un fichier copié pendant que le jeu tourne peut donc finir au milieu
d'un enregistrement : le parseur garde les événements complets et signale les
octets non lus.

## Activer la sonde sur la console

Dans l'entrée UWP, avant `critpath::init()` (le runtime a déjà fait
`SetCurrentDirectoryW(LocalState)`) :

```cpp
set_env(L"GOWA_CRITPATH", writable_dir, L"1");
set_env_crt("GOWA_CRITPATH", writable_dir, L"1");
set_env(L"GOWA_CRITPATH_FILE", writable_dir, L"critpath.bin");
set_env_crt("GOWA_CRITPATH_FILE", writable_dir, L"critpath.bin");
```

`SetEnvironmentVariableW` seul ne suffit pas : `getenv()` lit la copie du CRT,
d'où l'appel à `_putenv_s` (`set_env_crt` dans
`runtime/src/platform/uwp_entry.cpp`).

- `GOWA_CRITPATH` : vide ou commençant par `0` désactive tout. Toute autre
  valeur active l'enregistrement.
- `GOWA_CRITPATH_FILE` : chemin du fichier, ouvert en `"wb"` (écrasé) à
  l'initialisation. Non défini, `critpath.cpp` écrit `critpath.bin` dans le
  dossier courant. Si le recorder de session est actif, `session.cpp` le met
  par défaut à `sessions/<horodatage>/critpath.bin`.
- Écrire un chemin absolu sous `LocalState` évite toute ambiguïté.

## Récupérer le fichier par le portail

Portail Device Portal de la console : `https://192.168.100.6:11443`
(ajouter `-u utilisateur:motdepasse` si l'authentification est activée).
`PFN` est le nom **complet avec la version**, par exemple
`local.privategrove.unif_0.1.0.0_x64__6w2t429x7kbpe` ; il se lit dans
`/api/app/packagemanager/packages`.

```sh
BASE=https://192.168.100.6:11443
PFN=local.privategrove.unif_0.1.0.0_x64__6w2t429x7kbpe

# attendre >= 5 s apres le dernier flush, ou fermer l'application
curl -sk -G "$BASE/api/filesystem/apps/file" \
  --data-urlencode knownfolderid=LocalAppData \
  --data-urlencode packagefullname="$PFN" \
  --data-urlencode 'path=\LocalState' \
  --data-urlencode filename=critpath.bin \
  -o critpath.bin
```

`path` est le dossier (`\LocalState`, ou `\LocalState\sessions\...`) et
`filename` le nom du fichier. Un `200` ne prouve rien : vérifier que le corps
commence par `CPATH3` et que sa taille augmente.

## Analyser

```sh
python3 tools/critpath_parse.py critpath.bin
python3 tools/critpath_parse.py sessions/20261212-101500   # cherche critpath.bin
python3 tools/critpath_parse.py critpath.bin --top 20 --json
python3 tools/critpath_parse.py --selftest                 # trace synthétique
```

Sortie : nombre de trames et ms/trame, attentes PPU de premier niveau
(total, ms/trame, % de la trame) avec les 10 sites les plus coûteux
`kind@LR`, puis les jobs SPU (nombre, total, moyenne, médiane, min/max,
part de la trame en équivalents-SPU et par module). `--selftest` construit en
mémoire une trace de 60 trames (90 attentes = 150 ms, 120 jobs = 240 ms) et
vérifie les sommes.

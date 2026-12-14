# DEFAULTS — ce qui est réellement actif quand aucun env ne peut être passé

**Contrainte fondatrice : une variable d'environnement ne peut pas être transmise à un run Xbox.** `uwp_entry` **pose** l'environnement après le chargement de la DLL : il n'y a **aucun héritage** du lanceur. Aucun lecteur `env.txt` dans cet arbre, `settings.ini` ne transporte que les options **déclarées** (et il est en lecture seule côté installation), et le POST Forge n'a pas de champ `env` pour cette cible. Les quatre canaux sont fermés (détail et preuves : `RUNBOOK.md`, bloc A1).

**Conséquence : chaque DLL agit avec ses défauts cuits.** Les kill-switch `GOWA_*=0` / `PS3BASE_*=0` ne sont utilisables **qu'hors console** (atelier, tests locaux) ; en console ils ne servent à rien. Un run A/B « même DLL » est impossible ; deux bras = deux binaires **différents**. Tout réglage à mesurer doit donc être **cuit** dans le build, sans exception.

Cette contrainte a déjà produit des résultats nuls qui n'en étaient pas : le build étiqueté « cull 25 % » (`gta-86e8c6e38838`) avait `fraction=0.0` en dur — son run est **identique à la base**, il ne mesure rien. Le build **figé à 25 %** (`gta-2118a1502fdd`, `skipped=275 of 1100 (25,0%)`) le remplace. Deux builds déposés sont **inertes par défaut** pour la même raison (`frustumcull-0515`, `frustumcull-guards-0723`).

Deux sentinelles fichiers seulement restent : `LocalState\sessionframes` (sonde hist) et `LocalState\frustumcull_on` (cull, builds `guards`). Tout build de référence doit imprimer au démarrage la ligne `features:` (valeur **effective** de chaque option + `features_hash`, cf. `FEATURES-LINE.md`) : sans elle, on ne sait pas ce que le run a réellement exécuté.

## Valeurs par défaut dans le code

| variable | défaut code | présent dans `_candidates/gta` |
|---|---|---|
| `GOWA_MEMMOVE_HLE` | **ON** (`0` coupe) | aucun build |
| `GOWA_RINGFAST` | **ON** (`0` coupe) | aucun |
| `PS3BASE_WGPU_SUBMIT_BATCH` | **ON** (`0` coupe) | aucun |
| `GOWA_AUDIOFAST` | **ON** (`0` coupe) | aucun (staged audioopt/audiofast2/stackaudio) |
| `GOWA_AUDIO_PRIO` | **ON** (`0` coupe) | aucun |
| `GOWA_AUDIOPRIO` | inexistant (registre) | aucun |
| `PS3BASE_SSBO` | OFF (absent) | aucun |
| `PS3BASE_BINDLESS` | inexistant (registre) | aucun |
| `PS3BASE_CULL_MIN_VERTS` | 0 = OFF | aucun |
| `PS3BASE_CULL_MAX` | 0 = OFF | aucun |
| `PS3BASE_CULL_FRACTION` | 0.0 = OFF | aucun |
| `PS3BASE_HOSTPRIO` | **ON** (`0` coupe) | `plafond-2110` seul |
| `PS3BASE_NOTHROTTLE` | **ON** (`0` coupe) | aucun |
| `GOWA_WAITFAST` | **ON** (`0` coupe), `_US`=50 | aucun |
| `PS3BASE_FRAMEPROBE` / `FRAMEPROBE2` | inexistant | aucun |
| `GOWA_PPUPROF` | inexistant (réel : `GOWA_PROFILE_PPU`) | aucun |
| `GOWA_SLEEPPROBE` | inexistant (réels : `PS3BASE_USLEEP_PROBE`, `GOWA_USLEEP_STATS`) | aucun |
| `PS3BASE_FRAMES_HIST` | OFF sans sentinelle | tous (sonde seulement) |

`featline-wt/runtime/src/features.cpp` annonce `audiofast=0`, `waitfast=0`, `hostprio=0` : le code réel est ON-sauf-`0`.

## Builds déposés

| build | contenu réel | défaut au run | statut |
|---|---|---|---|
| `drawgroups-fix-0514.dll` | compteurs drawgroups (mesure seule) | actif ; hist OFF sans sentinelle | interprétable (sonde) |
| `frustumcull-0515.dll` | cull bbox clip (`PS3BASE_FRUSTUMCULL`) | **cull OFF** (pas de sentinelle) | **inerte par défaut** |
| `frustumcull-guards-0723.dll` | idem + gardes viewport/VP/topo | **cull OFF** ; armable par `frustumcull_on` | inerte sans sentinelle, sinon interprétable |
| `mirrormap-0714.dll` | pipecache + mirror-lite + ringmap | **3 leviers ON** | non interprétable |
| `mirrorwin-0816.dll` | mirror-lite + winlite | **2 leviers ON** | non interprétable |
| `plafond-2110.dll` | audio-off cuit + hostprio + `-O3` | audio **coupé**, prio ON, `-O3` | non interprétable, non livrable |
| `ringmap-fix-0638.dll` | ring mappedAtCreation | **1 levier ON** | interprétable |
| `spikestack3-0554.dll` | pipecache + mirror-lite + stageu-lite | **3 leviers ON** | non interprétable |
| `spikestack4-0714.dll` | pipecache + mirror-lite + cull | 2 ON, **cull OFF** | non interprétable |
| `stack-pdb-0721.dll` | pipecache + mirror-lite + drawbatch | **3 leviers ON** | non interprétable |
| `winline-0651.dll` | winlite (relevé unique, mips) | **1 levier ON** | interprétable |

Fiches sans DLL sur le NAS : `frames-hist-vb2-0838` (mesure GVBS1, hist OFF sans sentinelle), `mirror-vb2-0902` (mirror-lite + hist), `mirrorfrustum-0835` (mirror ON, cull OFF), `spikestack5-0750` (pipecache + mirror ON, cull OFF), `gta-07762f448688` (stackaudio : `-O3` + ppureg + audiofast + audiofast2).

## Pièges

| piège | preuve |
|---|---|
| `cullfrac-25` / `gta-86e8c6e38838` : nom « 25 % », code `fraction=0.0` → run identique à la base | `cull-exp-wt/wgpu_backend.cpp:4153` ; remplacé par le build figé `gta-2118a1502fdd` (`skipped=275 of 1100 (25,0%)`) |
| cull nommé mais OFF : `frustumcull-0515`, `frustumcull-guards-0723`, `mirrorfrustum-0835`, `spikestack4/5` | `PS3BASE_FRUSTUMCULL` exige `=1` ; sans sentinelle = base |
| sondes hist OFF : `drawgroups-fix-0514`, `frames-hist-vb2-0838`, `mirror-vb2-0902` | `frames.bin` écrit seulement si `LocalState\sessionframes` |
| piles multi-leviers : `mirrormap`, `mirrorwin`, `spikestack3`, `stack-pdb`, `plafond` | un Δ n'est attribuable à personne |
| `plafond` coupe le son par défaut | `GOWA_AUDIO=1` pour rallumer ; jamais livrable |
| nommage : `winline-0651.dll` = build_id `winlite-0651` | JSON déclare `winlite-0651.dll` |
| intégrité : `drawgroups-fix-0514.dll` local `61cbaf14…` ≠ JSON `ec7ef90d…` | même taille ; copie locale non fiable |
| variables fantômes : `GOWA_AUDIOPRIO`, `PS3BASE_BINDLESS`, `FRAMEPROBE2`, `GOWA_PPUPROF`, `GOWA_SLEEPPROBE` | absentes de tout code |

## Conclusion

**Inertes par défaut, à recompiler figés** : `frustumcull-0515`, `frustumcull-guards-0723` (`PS3BASE_FRUSTUMCULL=1`) et l'ancien `cullfrac-25` (`gta-86e8c6e38838`, déjà remplacé par `gta-2118a1502fdd`). Recompiler aussi les piles en **un seul levier cuit** : `mirrormap`, `mirrorwin`, `spikestack3/4/5`, `stack-pdb`, et `plafond` séparé en audio-off / `-O3` / hostprio.

**Lançables tels quels** : `gta-2118a1502fdd` (cull 25 % cuit), `ringmap-fix-0638` et `winline-0651` (un levier chacun) ; `frustumcull-guards-0723` avec `LocalState\frustumcull_on` ; `drawgroups-fix-0514`, `frames-hist-vb2-0838`, `mirror-vb2-0902` avec `LocalState\sessionframes`.

**Rappel d'interprétation** : aucun de ces builds n'est lisible sans la ligne `features:` en tête de journal. Un run sans elle est *indéterminé*, pas « neutre ».

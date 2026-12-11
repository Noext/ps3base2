# Audit de conformité — `cellAudio`

Fiche : `docs/conformite/scan/audio.json` (§ `modules.cellAudio`, `extra.cellAudio`,
`stubs`, `absent`).
Nous : `runtime/src/hle/cellAudio.cpp` (768 lignes), `runtime/src/hle/audio_hle.h`
(748 lignes, la machine à états que `tests/cellAudio.cpp` pilote),
`runtime/src/gpu/audio_ring.cpp` + `runtime/include/runtime/audio_ring.h` (ring
AudioWorklet, chemin wasm seulement — aucun contrat `cellAudio` dedans, rien à
auditer), `runtime/src/ppu_runtime.cpp` (le dispatcher d'imports, pour le §
`GetPortTime_SetPause`).
Rôle auditeur : aucun code modifié, aucun build, aucun test lancé. Toutes les
lignes ci-dessous viennent de `rg -n` / `sed -n` sur ces fichiers.

Classes, au sens de la consigne : **(a)** nous refusons ce que la console
accepte ; **(b)** nous acceptons en mentant (`CELL_OK` sans effet) ; **(c)** nous
écrivons ou calculons mal.

## Mesures de couverture (comptées, pas estimées)

- **23 handlers enregistrés** (`rg -o 'HLE_FUNC\(cellAudio, (\w+)\)'`), soit
  exactement les **23 lignes** de `docs/conformite/data/console-map.json:modules.cellAudio.rows`
  — ensemble identique, aucun manquant, aucun en trop. La note de la fiche
  (« 24 fonctions enregistrees », `audio.json:25`) est donc fausse d'une unité
  par rapport à sa propre liste de 23 ; c'est la fiche qui se contredit, pas nous.
- **`cellAudioGetPortTime` / `cellAudioSetPause` : aucune occurrence** de handler
  ni de `HLE_FUNC` chez nous (`rg` ne rend que des commentaires). Conforme à
  `audio.json:218-219` et `:245`. **Mais** voir l'écart 10 : le dispatcher rend
  quand même `CELL_OK` à un titre qui les importe.
- **Bloc de 256 f32 par canal** : `BLOCK_SAMPLES = 256` et
  `BLOCK_BYTES_PER_CHANNEL = 256*4` (`audio_hle.h:59,97`), et la période est
  ancrée à la compilation
  (`static_assert(BLOCK_SAMPLES * 1000000u / 48000u == AUDIO_BLOCK_PERIOD_US)`,
  `cellAudio.cpp:80-82`). Conforme à `audio.json:244` et `:234`.
- **15 codes `CELL_AUDIO_ERROR_*`** : déclarés aux bonnes valeurs
  (`audio_hle.h:42-56`). **Onze sont réellement rendus** ; `PORT_OPEN`
  (0x8031070a), `MUTEX` (0x8031070c) et `AUDIOSYSTEM_NOT_FOUND` (0x8031070e) ne
  sortent d'aucune branche, et `AUDIOSYSTEM` ne sort que d'un `default`
  inatteignable — voir l'écart 7.
- **Structures** : `CellAudioPortParam` (32 o) et `CellAudioPortConfig` (32 o,
  `readIndexAddr` en 0, `status` en 4) sont vérifiés par `static_assert` et
  `offsetof` (`audio_hle.h:122-148`) — conforme à `audio.json:229`.

## Écarts

| # | Fonction | Nous (ligne) | Fiche | Écart | Classe | Correctif |
|---|---|---|---|---|---|---|
| 1 | ring buffer / `Add*Data` / mixer | `audio_hle.h:725-726` (`step` écrit l'index), `:610-614` (`current_block` lit `cur_pos`), `cellAudio.cpp:388` | `audio.json:230` : « **le jeu écrit** `*readIndexAddr` = index de bloc qu'il remplit ; le **mixer relit ce même champ** et copie le bloc `*index & (nBlock-1)` vers le backend, puis incrémente **son propre** compteur » | Propriété inversée : notre mixer avance `cur_pos` et **publie** l'index (`write_index`), et personne ne relit jamais le champ invité. Un titre qui suit le protocole de la fiche est ignoré ; un titre qui lit l'index voit avancer une position qu'il n'a pas produite. Notre propre commentaire cite pourtant `get_vm_ptr` comme lisant `index` (`audio_hle.h:596-598`) : le code contredit la référence qu'il cite. `tests/cellAudio.cpp:316-328` verrouille le comportement inverse (« ten periods wrote the index ten times ») | (c) | Choisir le bloc de la période avec `vm::read64(p.index) & (nBlocks-1)` et **ne plus écrire** le champ depuis le mixer ; `current_block` doit dériver du même index. Corriger le test en même temps, sinon il refuse le correctif |
| 2 | mixer, port `nChannel == 0` | `cellAudio.cpp:233-240` (branche `else` de `mix_block`) | `audio.json:225` : `nChannel` 0 est **accepté** ; `:231` : un port à 0 canal ne reçoit rien | `num_channels == 0` tombe dans la branche « 8 canaux » avec un pas de 0 : elle lit `f+8 … f+28` et additionne ces valeurs dans L/R. Un port démarré à 0 canal **émet du bruit** fabriqué à partir de son propre bloc | (c) | Sortir avant `mix_block` si `!p.num_channels`, et traiter 0 canal comme silence dans `mix_block` |
| 3 | `PortOpen` / `GetPortConfig.portSize` | `audio_hle.h:271-272` (`port_size_for`, `std::max(1, channels)`) | `audio.json:225` (« bloc dédié de `nChannel*nBlock*256` f32 »), `:229` (`portSize` = la taille du port) | Pour `nChannel == 0` nous rapportons `nBlock*1024` alors que la formule de la fiche donne **0** : `portSize` est une valeur de sortie que le titre lit | (c) | `size = channels * blocks * BLOCK_BYTES_PER_CHANNEL` sans `max(1,…)` ; mapper `0x10000` quand la taille est 0 |
| 4 | `cellAudioGetPortTimestamp` | `audio_hle.h:495-496` | `audio.json:234` : `*stamp = port.timestamp - (global_counter-tag)*audio_block_period`, **exactement** | Nous saturons à 0 (`p.timestamp > delta ? p.timestamp - delta : 0`) là où la formule est une soustraction non signée. Un tag ancien rend 0 au lieu de la valeur enroulée : le titre calcule un délai faux au lieu d'un délai absurde | (c) | Écrire `p.timestamp - delta` brut |
| 5 | `cellAudioSetPortLevel` | `audio_hle.h:585-592` | `audio.json:236` : `level>=0` → **rampe linéaire sur 624 périodes** ; `level<0` → todo loggé mais `CELL_OK` | `p.level` est stocké puis **jamais lu** (`rg '\.level'` : 3 occurrences, toutes des écritures) ; `mix_block` n'applique aucun niveau. `CELL_OK` sans effet, et la rampe de 624 périodes n'existe pas. Le cas `level<0` n'est pas loggé | (b) | Appliquer le niveau dans `mix_block` et ramper sur 624 périodes ; logguer le cas négatif comme todo |
| 6 | `cellAudioSetPortLevel` / période | `audio_hle.h:495` (`5333ull` littéral) vs `cellAudio.cpp:79` (`AUDIO_BLOCK_PERIOD_US`) | `audio.json:234` : la période est `audio_block_period` | La même constante est écrite deux fois, dans deux unités de compilation ; l'en-tête ne peut pas voir celle du .cpp. Une seule des deux sera corrigée le jour où le taux change | (c) | Déplacer `AUDIO_BLOCK_PERIOD_US` dans `audio_hle.h` à côté de `BLOCK_SAMPLES` et n'utiliser que lui |
| 7 | les 15 codes | `audio_hle.h:51,53,55` ; `:423` (`default: return ERR_AUDIOSYSTEM`) | `audio.json:243` liste les 15 codes ; **aucune** fonction de la fiche ne se voit assigner `PORT_OPEN`, `MUTEX` ni `AUDIOSYSTEM_NOT_FOUND` | Trois codes sont déclarés et rendus par aucune branche ; `AUDIOSYSTEM` ne sort que d'un `default` qui ne peut pas être atteint (les trois états de `PortState` sont couverts). Un titre qui teste l'un de ces codes ne le verra jamais, et le `default` promet un comportement qui n'existe pas | (b) | Pour chacun : soit une branche réelle (échec d'alloc → `SHAREDMEMORY`, verrou → `MUTEX`), soit un commentaire qui dit pourquoi il est inatteignable — et supprimer le `default` trompeur |
| 8 | `cellAudioAddData` (ordre des refus) | `audio_hle.h:621-622` | `audio.json:231` : « port à 0 canal → `CELL_OK` sans écriture » — la fiche **ne dit pas** si le test « fermé » passe avant | Nous testons `state == closed` **avant** `num_channels == 0`. Pour un port jamais ouvert (0 canal **et** fermé) nous rendons `PORT_NOT_OPEN` ; si la console rend `CELL_OK`, c'est un refus de trop, du type (a) | (c) | Vérifier l'ordre chez la référence, puis tester `num_channels == 0` d'abord (même remarque pour `add_2ch_data`/`add_6ch_data`, `:652-653`, `:680-681`) |
| 9 | `cellAudioGetPortConfig`, port jamais ouvert | `audio_hle.h:300` + `:411-431` | `audio.json:229` : `readIndexAddr` = « l'indice partagé **du port** » | `init` laisse `server_index = 0` pour tous : les 8 ports non ouverts rapportent la **même** adresse (`index_area + 0`). Deux ports fermés partagent donc un slot ; une écriture invitée sur l'un est lue sur l'autre | (c) | Attribuer `server_index` (donc le slot) par port dès `init`, ou rapporter 0 pour un port fermé |
| 10 | dispatcher d'imports (concerne `GetPortTime`/`SetPause`) | `runtime/src/ppu_runtime.cpp:945` (`ctx.gpr[3] = 0;`) | `audio.json:245` : « un jeu qui les importe **ne doit pas recevoir `CELL_OK`** d'un handler inexistant » | Nous n'enregistrons pas les deux fonctions (bien), mais tout import non résolu — dont ceux-là — sort avec `r3 = 0`, c'est-à-dire `CELL_OK`, après un unique `LOG_WARN` (`:942`). Le titre croit la fonction exécutée | (b) | Rendre une valeur d'échec non nulle et documentée pour tout import non résolu, au lieu de 0 |
| 11 | `cellAudioInit` / `cellAudioQuit` (cycle) | `cellAudio.cpp:488` et `:506` (`g_thread_live`) | `audio.json:25` : mixer sur un thread dédié ; `:224` : `Quit` ferme les ports, libère la zone | `Quit` met le drapeau à `false` mais **ne joint pas** le thread ; un `Init` suivant remet le drapeau à `true` avant que l'ancien mixer l'ait observé. Le second thread ne s'arrête alors jamais : deux mixers avancent le même `counter`, l'index est publié deux fois par période et deux sorties audio sont ouvertes | (c) | Joindre le thread dans `Quit`, ou un compteur de génération comparé à chaque itération |
| 12 | mixer → backend | `cellAudio.cpp:410-411` | `audio.json:230` : « le mixer relit ce même champ et **copie le bloc** … vers le backend » | Nous appliquons un gain fixe `0.7` et un écrêtage `[-1,1]` avant le backend. Le mélange de tous les ports est additif puis atténué : le niveau relatif entre ports n'est pas celui du mix de la console | (c) | Copier à l'unité et laisser le périphérique écrêter (le gain, s'il existe, doit venir de `SetPortLevel`, écart 5) |

## Ce que la fiche laisse muet (à trancher contre RPCS3, pas ici)

1. **Ordre des refus dans `AddData`** — fermé d'abord (nous) ou 0 canal d'abord
   (écart 8).
2. **`readIndexAddr` d'un port fermé** — slot réel (nous) ou pointeur nul. La
   fiche ne le dit pas ; `tests/cellAudio.cpp:219-220` affirme le slot réel.
3. **Coefficients de downmix** 8ch → stéréo — `cellAudio.cpp:222` (commentaire)
   cite RPCS3, la fiche n'en donne aucun. Non audité.
4. **Le mapping des ports** — `vm::alloc` chez nous (`cellAudio.cpp:431-445`),
   `sys_mmapper` chez la fiche (`audio.json:225`). L'adresse est opaque pour le
   titre, donc invisible sauf si un titre mappe lui-même la zone.
5. **`Init` → `TRANS_EVENT`** (`audio.json:223`) : ce chemin suppose un handle
   `sys_mmapper` déjà pris par un autre client ; notre allocateur n'en a pas,
   donc le code ne peut pas le rendre. Structural, pas un mensonge — mais non
   couvert.
6. **Attributs de `PortOpen`** (`BGM`, `SECONDARY`, `PERSONAL_n`, `NO_ROUTE`) :
   la fiche dit « todo() loggé, pas d'échec ». Nous ne loggons rien
   (`audio_hle.h:375-389`) ; l'acceptation est conforme, le log manque.

## Divergences assumées, déjà écrites dans l'en-tête

`cellAudio.cpp:20-33` et `audio_hle.h:22-25` déclarent trois écarts : pas de
`lv2_sleep` dans `PortOpen`/`PortStart` (aucune valeur observable), refus des
pointeurs invités nuls/non mappés avec le code d'argument faux là où RPCS3
déréférence sans contrôle, et `_mxr000/_cellsurMixerMain` non reproduit. Les deux
premiers changent une réponse : sur `GetPortTimestamp`/`GetPortBlockTag` un
`stamp` nul rend `CELL_OK` **sans écrire** (`audio_hle.h:494`, `:510`) — c'est un
succès menteur pour un titre qui lit sa sortie. À classer en (b) le jour où un
titre passe un pointeur nul ; aujourd'hui aucun ne le fait.

Détail sans effet invité, noté pour la propreté : `add_data` calcule `dst` via
`current_block` (`audio_hle.h:624-625`) puis n'utilise jamais `dst` et refait
l'arithmétique en `uint32_t` dans la boucle (`:634-642`).

## À corriger d'abord

1. **L'index du ring buffer (écart 1)** — c'est le seul écart qui casse le
   protocole de la fiche au lieu d'un cas de bord : le jeu écrit, le mixer lit.
   Tant que le mixer publie l'index, tout titre qui remplit « le bloc que
   l'index nomme » remplit un bloc que le mixer a déjà consommé, et le test
   actuel empêche de le voir.
2. **`SetPortLevel` sans consommateur (écart 5)** — `CELL_OK` et un champ mort :
   le gain demandé par le titre n'arrive jamais au mix, y compris la rampe de
   624 périodes que la fiche nomme explicitement.
3. **Les imports non résolus rendent 0 (écart 10)** — la fiche interdit
   précisément ce cas pour `GetPortTime`/`SetPause`, et c'est une ligne de
   dispatcher qui vaut pour tous les modules.
4. **Port 0 canal : `portSize` faux et bruit dans le mix (écarts 2 et 3)** — deux
   lignes, une valeur de sortie fausse et de l'audio fabriqué à partir du bloc du
   titre.
5. **Cycle `Quit`/`Init` sans jointure (écart 11)** — deux mixers sur un même
   `counter` est le genre de défaut qui se lit comme « l'index avance trop vite »
   des semaines plus tard.

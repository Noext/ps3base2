# `sceNpTrophy` — les doublons d'enregistrement, clé par clé

> **Mis a jour le 2026-12-11** : le doublon n'existe plus. `np.cpp` ne contient
> **aucune** occurrence de `sceNpTrophy` (`grep -c` = 0) ; les 22 enregistrements
> sont ceux de `sceNpTrophy.cpp`. Les lignes qui decrivent « 8 cles enregistrees
> deux fois » et un gagnant decide par l'ordre de link sont donc perimees ; la
> table garde sa valeur comme releve de ce qui a ete supprime.
> Source : `runtime/src/hle/np.cpp`, `sceNpTrophy.cpp`, commits `f8eaf7be`,
> `845458ce`.

Complément de `docs/conformite/audit/trophy.md` (§A), limité à la question du registre :
**quelles clés `sceNpTrophy::*` sont enregistrées deux fois, laquelle est la bonne, et que fait
la mauvaise.**

Sources : `runtime/src/hle/np.cpp` (1090 l., bloc `sceNpTrophy` l.997-1067),
`runtime/src/hle/sceNpTrophy.cpp` (739 l., l.265-737), `runtime/include/runtime/hle.h` (36 l.),
`runtime/src/ppu_runtime.cpp:77-90`, `docs/conformite/scan/np.json` (l.49-53, 983-1000, 1148),
`tools/conformite_map.py:261-280`, `tests/nptrophy.cpp:42-75`.

Méthode : lecture seule, `rg`/`sed`, aucun build, aucun test lancé. Les logs de run déjà présents
(`gowa-run*.log`, `gowa-prior-readwrite.log`) servent de preuve d'exécution, pas de mesure neuve.
**`refs/` est un lien mort dans ce worktree** (`refs -> /root/Dev/ps3base/refs`, cible absente) :
comme dans l'audit, la fiche `np.json` est la seule référence disponible pour « ce que fait la
console ». Aucune ligne RPCS3 n'est citée ici et aucune ne doit l'être tant que le lien n'est pas
rétabli.

---

## 0. Mesure

Un balayage des deux formes d'enregistrement (`HLE_FUNC(m, n)` et `hle::Reg hreg("m","n",…)`) sur
tout `runtime/src/**/*.cpp` donne :

    clés distinctes : 368
    enregistrements  : 376
    clés en double   : 8   -- toutes (sceNpTrophy, *)

Les huit doublons sont donc **les seuls du tree**, et ils sont tous dans le module des trophées.
`hle::TapReg` (`ppu_runtime.cpp:104`) n'a aucun doublon (3 clés, 3 taps).

Le gagnant, aujourd'hui, est `sceNpTrophy.cpp` — et c'est vérifiable dans les logs, pas seulement
déductible du tri :

    gowa-runG.log:153  sceNpTrophy: sceNpTrophyCreateContext -> context 0x1 (trp 'NPWR00867_00', read_only 0)
    gowa-runG.log:154  sceNpTrophy: sceNpTrophyCreateHandle -> handle 0x1
    gowa-runG.log:2940 sceNpTrophy: sceNpTrophyRegisterContext: 'NPWR00867_00' registered (49 trophies, status 3)
    gowa-runG.log:4329 sceNpTrophy: sceNpTrophyGetGameInfo: 49 trophies, 0 unlocked

Ces quatre lignes sont les `LOG_INFO` de `sceNpTrophy.cpp` (`:367`, `:297`, `:474`, `:599`).
Les chaînes propres aux coquilles de `np.cpp` — `"GetGameInfo -> 0 trophies"`,
`"unlock trophy %d"` — n'apparaissent dans **aucun** des huit logs. Les 8 clés résolvent donc vers
`sceNpTrophy.cpp` sur le binaire actuel.

Mécanisme, et ce qu'il ne garantit pas :

- `file(GLOB GOWA_RUNTIME_SOURCES …)` (`CMakeLists.txt:48`) rend une liste **triée
  lexicographiquement** (garanti par CMake) ; `runtime/src/hle/np.cpp` précède
  `runtime/src/hle/sceNpTrophy.cpp`. Les constructeurs statiques d'un même TU s'exécutent dans
  l'ordre de déclaration, et les `.init_array` sont concaténés dans l'ordre des objets liés :
  `np.cpp` écrit d'abord, `sceNpTrophy.cpp` écrase. `hle::Reg` écrase sans contrôle
  (`ppu_runtime.cpp:84-86` : `registry()[module + "::" + name] = fn`), `hle::find` lit la valeur
  finale (`:88-90`).
- Conséquence importante, contrairement à ce que « le gagnant dépend du tri du GLOB » laisse
  croire : **le basculement est tout-ou-rien par module, jamais mixte**. Les 8 clés d'un TU sont
  posées dans la même passe d'initialisation. Soit les 8 sont des coquilles, soit les 8 sont
  réelles — mais jamais 4 et 4. Ce n'est pas rassurant : c'est un seul bit, décidé par un ordre de
  link que rien n'énonce (LTO, `--whole-archive`, un TU qui inclut `np.cpp`, un renommage de
  fichier le retournent).

---

## 1. Toutes les clés `sceNpTrophy`

14 noms distincts, 22 enregistrements. `F` = fiche `np.json`. Les lignes en gras sont les numéros
de ligne du handler dans le fichier.

| clé | `np.cpp` | `sceNpTrophy.cpp` | doublon | bonne implémentation (fiche) | action |
|---|---|---|---|---|---|
| `sceNpTrophyInit` | **997** `ret(ctx,0)` | **265** state machine (`init(options)`) | **OUI** | F:1000 — `NOT_SUPPORTED` si `options>0`, `ALREADY_INITIALIZED` au 2e appel | supprimer `np.cpp:997` |
| `sceNpTrophyTerm` | **998** `ret(ctx,0)` | **278** `term()` | **OUI** | `np.json` n'énonce pas Term ; Term réel libère l'état | supprimer `np.cpp:998` |
| `sceNpTrophyCreateContext` | **999** écrit `1` dans `*context`, `0` | **331** valide `commSign`/`commId`, `INVALID_NP_COMM_ID` | **OUI** | F:985 | supprimer `np.cpp:999` |
| `sceNpTrophyCreateHandle` | **1003** écrit `1` dans `*handle`, `0` | **287** `create_handle()`, `EXCEEDS_MAX` | **OUI** | F:984 | supprimer `np.cpp:1003` |
| `sceNpTrophyRegisterContext` | **1007** 2 callbacks synchrones, `0` | **395** installe le TRP, 1 statut synchrone, séquence 5/6/7/8 | **OUI** | F:986-989 | supprimer `np.cpp:1007` |
| `sceNpTrophyGetGameInfo` | **1038** 0 partout, `0` | **545** agrège `TROPCONF.SFM`, `CONF_DOES_NOT_EXIST` | **OUI** | F:994 | supprimer `np.cpp:1038` |
| `sceNpTrophyGetRequiredDiskSpace` | **1050** `0` dans `*space`, `0` | **496** lit l'en-tête TRP, `NOT_SUPPORTED`, `CONF_DOES_NOT_EXIST` | **OUI** | F:998 | supprimer `np.cpp:1050` |
| `sceNpTrophyUnlockTrophy` | **1054** journalise, `*platinumId=0xFFFFFFFF`, `0` | **606** écrit `TROPUSR.DAT`, 4 codes d'erreur | **OUI** | F:990 | supprimer `np.cpp:1054` |
| `sceNpTrophyGetTrophyUnlockState` | **1059** 16 octets à zéro + `*count=0`, `0` | — absent | non | F:992 — FlagArray 128 bits + compte | **réécrire**, cf. §3 |
| `sceNpTrophyGetGameProgress` | **1064** `*progress=0`, `0` | — absent | non | F:997 — pourcentage arrondi | **réécrire**, cf. §3 |
| `sceNpTrophyDestroyHandle` | — absent | **305** | non | `UNKNOWN_HANDLE` si absent | garder |
| `sceNpTrophyAbortHandle` | — absent | **318** | non | F:stubs l.602-645 — « marque `is_aborted` sans interrompre » | garder (déjà classé partielle) |
| `sceNpTrophyDestroyContext` | — absent | **375** | non | F:999 | garder |
| `sceNpTrophyGetTrophyInfo` | — absent | **668** | non | F:993 | garder |

Vérification mécanique du tableau (§0) : 8 clés `doublon=OUI`, 2 clés `np.cpp`-seul, 4 clés
`sceNpTrophy.cpp`-seul, 8 + 2 + 4 = 14.

Huit de ces 14 noms sont ceux que RDR importe réellement (`sceNpTrophy.cpp:21-39`) ; les quatre
autres imports du titre (`DestroyHandle`, `AbortHandle`, `DestroyContext`, `GetTrophyInfo`) ne
viennent **que** de `sceNpTrophy.cpp`. C'est ce déséquilibre qui rend le doublon dangereux : cf. §4.

**Correction d'audit à propager.** `trophy.md` §D décrit `np.cpp:1041` écrivant 1200 octets pour
une structure de 1176. Le code actuel (`np.cpp:1044`, commit `5a5ff697`) écrit `1176` : le
débordement de 24 octets **n'existe plus**, la ligne de conduite « à défaut, `sizeof(GameDetails)` »
est déjà appliquée. Le seul défaut restant sur cette coquille est qu'elle rend des zéros.

---

## 2. Les huit doublons : ce que fait le mauvais

« Faux succès » au sens d'`AGENTS.md` : `CELL_OK` sur une fonction que le module n'a pas exécutée.
Dans les huit cas, `np.cpp` rend `0` **et** ne touche ni `Manager` (`nptrophy_hle.h:958-1060`) ni
le disque, alors que le handler réel rendu par la fiche écrit l'état, `TROPCONF.SFM` ou
`TROPUSR.DAT`, et rend un code nommé quand il ne peut pas.

| clé | ce que `np.cpp` fabrique | écart à la fiche | ce que la console (et `sceNpTrophy.cpp`) fait |
|---|---|---|---|
| `Init` | rien, `0`. Ne pose pas `initialized_`, ne teste pas `options`, n'incrémente rien | F:1000 : `NOT_SUPPORTED` si `options>0` ; `ALREADY_INITIALIZED` (0x80022901) au 2e appel | `Manager::init` ; un 2e appel est refusé |
| `Term` | rien, `0` | fiche muette, mais Term doit vider l'état | `Manager::term` |
| `CreateHandle` | écrit `1` dans `*handle` — une valeur qui **est** dans la plage valide (`ID_BASE=1`, `ID_COUNT=4`, `nptrophy_hle.h:942-943`) mais ne correspond à aucun slot `used` | F:984 : id alloué par slots, `EXCEEDS_MAX` (0x80022907) quand ils sont pleins | alloue un id réel ; `DestroyHandle`/`AbortHandle` réels répondent ensuite `UNKNOWN_HANDLE` (0x80022911, `nptrophy_hle.h:997`) sur ce handle 1 |
| `CreateContext` | écrit `1` dans `*context`, `0` — sans `commId`, sans `commSign`, sans `TROPCONF.SFM` | F:985 : magic/padding/version 0x100, `commId->num<=99`, `READ_ONLY`, `INVALID_NP_COMM_ID` (0x80022918), nom `9 caractères + "_%02d"` | `DestroyContext(1)` réel répond `NOT_INITIALIZED` (0x80022902) ou `UNKNOWN_CONTEXT` (0x8002290a) ; `GetGameInfo` réel n'a pas de `trp_name` |
| `RegisterContext` | **deux** callbacks synchrones, `status=0` puis `status=1`, `completed=total=0`, retour du callback **jamais lu**, aucune installation, `0` | F:987-988 : **un** callback synchrone avec `INSTALLED(3)` ou `NOT_INSTALLED(1)`, retour négatif → `PROCESSING_ABORTED` (0x8002290f), puis SETUP(5)/PROGRESS(6)/FINALIZE(7)/COMPLETE(8) un par `cellSysutilCheckCallback` | `sceNpTrophy.cpp:428-492` ; le log réel montre `registered (49 trophies, status 3)` (`gowa-runG.log:2940`) |
| `GetGameInfo` | 1176 + 20 octets à zéro (tailles justes depuis `5a5ff697`), aucun compteur, `0` | F:994 : nombre par grade, titre, description, débloqués ; `CONF_DOES_NOT_EXIST` (0x8002291b) si `TROPCONF.SFM` manque | `sceNpTrophy.cpp:545-602` ; log réel `49 trophies, 0 unlocked` (`gowa-runG.log:4329`) |
| `GetRequiredDiskSpace` | écrit `0`, `0`. Ne lit pas l'en-tête TRP, ignore `options` | F:998 : `GetRequiredSpace` de l'en-tête, `0` si déjà installé, `NOT_SUPPORTED` (0x80022903) si `options>0`, `CONF_DOES_NOT_EXIST` si le TRP manque | `sceNpTrophy.cpp:496-541` |
| `UnlockTrophy` | journalise `unlock trophy <id>`, écrit `0xFFFFFFFF` dans `*platinumId`, `0`. **N'écrit rien** dans `TROPUSR.DAT` | F:990 : horodatage `cellRtcGetCurrentTick`, `Save`, platine lié ; `INVALID_TROPHY_ID`, `CANNOT_UNLOCK_PLATINUM`, `ALREADY_UNLOCKED`, `CONTEXT_NOT_REGISTERED` | `sceNpTrophy.cpp:606-665` ; `0xFFFFFFFF` **est** `INVALID_TROPHY_ID`, donc le seul champ écrit est plausible — c'est ce qui rend la coquille crédible : le titre croit avoir débloqué, `GetTrophyUnlockState` répondra `0` |

Un détail de commentaire faux, à supprimer avec le bloc : `np.cpp:1018` nomme le statut `0`
« `SCE_NP_TROPHY_STATUS_INSTALLED` » et `1` « `AVAILABLE` ». La fiche (`np.json:1001-1009`) dit
`UNKNOWN=0`, `NOT_INSTALLED=1`, `INSTALLED=3`. Le code envoie donc UNKNOWN puis NOT_INSTALLED, et
le commentaire le nomme à l'envers.

Défaut secondaire commun aux dix handlers : **aucun contrôle `vm::range_mapped`** (à comparer à
`sceNpTrophy.cpp:502` : `if (!reqspace_ea || !vm::range_mapped(reqspace_ea, 8)) return
ERR_INVALID_ARGUMENT`). `vm::write32` passe par `rsv::store_range` (`runtime/include/runtime/memory.h:109`)
et un pointeur non mappé devient un défaut invité au lieu d'un `INVALID_ARGUMENT` — exactement le
défaut que `np.cpp:1028-1031` raconte avoir déjà provoqué.

---

## 3. Les deux clés qui n'existent que dans `np.cpp` (donc actives)

Aucun masquage possible : `sceNpTrophy.cpp` ne les implémente pas, ces deux clés sont les seules du
module dont la coquille est **certaine**, pas seulement probable. RDR ne les importe pas
(`sceNpTrophy.cpp:21-39` liste ses douze imports), donc elles ne se voient pas dans
`gowa-run*.log` — elles restent actives pour tout titre qui les importe.

| clé | ligne | ce que la coquille fait | ce que la fiche demande (`np.json:992`, `:997`) | remplacement |
|---|---|---|---|---|
| `sceNpTrophyGetTrophyUnlockState` | `np.cpp:1059-1063` | remplit 16 octets de zéros, écrit `0` dans `*count`, `0`. Ne lit ni `TROPUSR.DAT` ni `c->registered` ; ne distingue pas un contexte non enregistré (`0x80022904`) d'un contexte sans trophée débloqué | FlagArray de 128 bits (4 × u32, `nptrophy_hle.h:153-156`) construit depuis `tropusr.unlock_state(i)`, et `*count` = nombre de bits | handler dans `sceNpTrophy.cpp` : `get_context_ex` + `if (!c->registered) return ERR_CONTEXT_NOT_REGISTERED`, puis `for i < tropusr.count()` : si `unlock_state(i)` poser le bit `i & 31` du mot `i >> 5` ; `*count = popcount` |
| `sceNpTrophyGetGameProgress` | `np.cpp:1064-1067` | écrit `0`, `0`, sans condition | pourcentage arrondi des débloqués sur le total | `round(100.0 * unlocked / total)` avec `unlocked = tropusr.unlocked_count()` (`nptrophy_hle.h:875`) et `total = conf.trophies.size()` (`:603`) ; `0` si `total == 0` |

Les deux fonctions sont cohérentes avec les helpers déjà présents : `TrophyUser::unlock_state`
(`nptrophy_hle.h:881`), `unlocked_count` (`:875`), `count` (`:874`), `TrophyConf::trophies`
(`:603`). Rien de neuf n'est à inventer — c'est du déplacement plus deux boucles, et cela rend
`UnlockTrophy` observable, ce qui est le seul moyen de tester le déblocage de bout en bout.

---

## 4. Ce qui se passe si `np.cpp` gagne — le scénario complet

Le basculement est tout-ou-rien (§0), donc :

- `Init` rend `0` et `Manager::initialized_` reste `false` ;
- `CreateHandle` rend un handle `1` qui n'a pas de slot ; `CreateContext` rend un contexte `1`
  qui n'a pas de `trp_name` ;
- les quatre handlers réels non doublés voient un `Manager` vide :
  `DestroyHandle(1)` → `0x80022911` (`UNKNOWN_HANDLE`, `nptrophy_hle.h:997`),
  `DestroyContext(1)` → `0x80022902` (`NOT_INITIALIZED`, `:1055`),
  `GetTrophyInfo` → `0x80022902` (`sceNpTrophy.cpp:681`) pour chaque identifiant,
  `RegisterContext` (coquille) → UNKNOWN puis NOT_INSTALLED, `CELL_OK`, sans installation ;
- `GetGameInfo` → 0 trophée, `CELL_OK` ;
- `UnlockTrophy` → `CELL_OK`, `*platinumId = 0xFFFFFFFF`, rien sur disque ;
- `GetTrophyUnlockState`/`GetGameProgress` (coquilles toujours vivantes) → `0`.

Ce n'est pas un module dégradé, c'est un module qui **ment sur son état** : un contexte « créé »,
un handle « valide », un déblocage « réussi », et aucune donnée derrière. Sur RDR, le point de
rupture est mesurable dans le log : la séquence `CreateContext`/`CreateHandle` à `0.416 s`
(`gowa-runG.log:153-155`) précède `RegisterContext` à `67.3 s` (`:2940`) — sous la coquille, ce
dernier rend `0` sans installer et les 49 `GetTrophyInfo` de `104.2 s` (`:4330-4341`) répondraient
tous `0x80022902`, y compris pour les trophées que le titre croit avoir débloqués.

`Init` est le pire des huit, comme le dit `trophy.md` §A : c'est le seul dont le mensonge
(`ret(ctx,0)` sans poser `initialized_`) fait échouer **toutes** les fonctions réelles qui suivent
avec `NOT_INITIALIZED` — un code d'erreur qui n'a rien à voir avec la cause.

---

## 5. `hle::Reg` peut-il signaler le doublon ? Oui, et une assertion ne suffit pas

### 5.1 Le code actuel

    // runtime/src/ppu_runtime.cpp:77-86
    std::map<std::string, Fn>& registry() { static std::map<std::string, Fn> r; return r; }

    Reg::Reg(const char* module, const char* name, Fn fn) {
        registry()[std::string(module) + "::" + name] = fn;
    }

`std::map::operator[]` construit puis **écrase**. Le conteneur sait parfaitement qu'il y avait déjà
une entrée ; le code lui demande de ne pas le dire. Le correctif tient en une `emplace` :

    Reg::Reg(const char* module, const char* name, Fn fn) {
        const std::string key = std::string(module) + "::" + name;
        auto [it, inserted] = registry().emplace(key, fn);
        if (!inserted) {
            /* Deux TU revendiquent la même importation : lequel gagne dépend de
             * l'ordre d'initialisation statique, qui n'est pas une décision. */
            std::fprintf(stderr, "hle: duplicate registration %s (existing %p, new %p)\n",
                         key.c_str(), reinterpret_cast<void*>(it->second),
                         reinterpret_cast<void*>(fn));
            std::abort();
        }
    }

`registry()` est un **static local de fonction** : il est construit au premier appel, quel que soit
l'ordre des constructeurs statiques des autres TU. C'est ce qui permet aujourd'hui à la carte de
survivre ; c'est aussi ce qui rend le contrôle sûr depuis n'importe quel constructeur.

### 5.2 Pourquoi une assertion seule ne suffirait pas

1. **Elle ne dit pas quelle clé.** `assert(!duplicate)` dans un constructeur statique s'exécute
   avant `main`, sans pile utile et sans le nom. `std::fprintf(stderr, …, key)` est la seule
   information qui rend le défaut réparable en une minute.
2. **Elle disparaît en release.** Un binaire `NDEBUG` garderait le silence et l'écrasement. Or un
   doublon n'est pas une condition d'exécution, c'est un défaut de link : il n'y a aucune raison de
   le laisser passer dans le binaire livré.
3. **`LOG_ERROR` n'est pas utilisable ici.** `runtime/src/log.cpp:19-23` a des globals à
   initialisation dynamique au niveau namespace : `std::mutex g_lock` et
   `const auto g_start = steady_clock::now()`. Un `Reg` d'un autre TU peut s'exécuter avant eux →
   verrou non construit (UB). Pire, `logging::write` ouvre `gowa.log` en `"w"` (`log.cpp:68`) :
   journaliser depuis un constructeur statique **tronquerait** le fichier de log du run. `fprintf`
   sur `stderr` n'a aucune de ces dépendances ; `ppu_runtime.cpp:4-5` inclut déjà `<cstdio>` et
   `<cstdlib>`.
4. **Aucun test ne le verrait.** `tests/nptrophy.cpp:46,75` définit son propre `test_registry()` et
   n'inclut que `sceNpTrophy.cpp` ; `tests/cellfiber_contract.cpp:45-51` reproduit `hle::Reg` à
   l'identique pour la même raison. Tous les tests qui incluent un `hle/*.cpp` fournissent leur
   propre registre. Un contrôle placé dans le vrai `Reg` ne s'exécute donc que dans le binaire
   `ps3base` — et il faut le vouloir ainsi : c'est le link de production qui est en cause, pas un
   TU de test.
5. **Il faut supprimer d'abord, contrôler ensuite.** Le contrôle, tel quel, **aborte le binaire
   aujourd'hui** : le balayage du §0 trouve exactement 8 doublons, tous `sceNpTrophy`. C'est le
   comportement souhaité, mais cela signifie que la suppression de `np.cpp:997-1067` et l'ajout du
   contrôle doivent atterrir dans le **même commit**, sinon le tree ne démarre plus.

### 5.3 Le contrôle statique, qui vaut mieux que l'exécution

`tools/conformite_map.py:261-280` construit `out[(module, name)] = {…}` : le scan de notre propre
tree écrase déjà silencieusement, dans l'ordre alphabétique des fichiers — `sceNpTrophy.cpp` après
`np.cpp`, donc la carte déclare le module « implemented » sans jamais mentionner que la moitié de
ses clés est aussi dans `np.cpp`. C'est pour cette raison que la fiche compte 22 fonctions sans
voir le problème. Le même parcours peut renvoyer la liste des collisions :

    # tools/conformite_map.py, scan_ours_hle
    if (module, name) in out:
        dupes.append((module, name, out[(module, name)]["file"], path))
    out[(module, name)] = {...}

et le rapport (« N clés enregistrées deux fois: … ») doit faire échouer le script, comme
`tools/check_no_dup_symbols.sh` fait échouer le build sur les six symboles qui ont déjà cassé le
link. Un contrôle statique tourne sans titre, sans GPU, sans lock machine — c'est celui qui aurait
attrapé les quatre régressions que `AGENTS.md` raconte.

---

## 6. Actions, dans l'ordre

1. **Supprimer `np.cpp:997-1024`, `:1038-1048`, `:1050-1058`** (les 8 doublons). Aucune perte :
   les 8 handlers réels existent, et le log `gowa-runG.log` prouve qu'ils sont déjà ceux qui
   répondent.
2. **Déplacer et réécrire `np.cpp:1059-1067`** dans `sceNpTrophy.cpp` (`GetTrophyUnlockState`,
   `GetGameProgress`), en lisant `c->tropusr` et `c->registered` (§3). Supprimer `np.cpp:1067` avec,
   pour que le bloc disparaisse entièrement et que `np.cpp` ne contienne plus une seule clé
   `sceNpTrophy`.
3. **`hle::Reg` : `emplace` + `fprintf(stderr, …)` + `abort`, dans le même commit que (1)** (§5.1-5.2).
   Le test qui compte les clés (`14` pour `sceNpTrophy`, `368` au total) doit être un contrôle
   statique ou un contrôle du binaire, pas un test qui inclut un seul TU.
4. **`tools/conformite_map.py` : compter les collisions au lieu de les écraser** (§5.3), et faire
   échouer le script.
5. **Corriger `trophy.md` §D** : le débordement de 24 octets est déjà fixé (`np.cpp:1044`, commit
   `5a5ff697`) ; ce qui reste sur cette coquille est le zéro, pas le dépassement.
6. **Corriger `np.json:49-53`** : 14 noms distincts, pas 22 ; 2 coquilles vivantes (`GetTrophyUnlockState`,
   `GetGameProgress`), 8 doublons à supprimer, 6 fonctions déclarées absentes du tree
   (`SetSoundLevel`, `GetGameDetails`, `GetTrophyDetails`, `GetLatestTrophies`, `GetUserInfo`,
   `NetworkSync`).

---

## Résumé

Huit clés `sceNpTrophy::*` sont enregistrées deux fois, sur les quatorze noms du module, et le tree
n'a pas d'autre doublon. Le gagnant actuel est `sceNpTrophy.cpp` — prouvé par quatre lignes de
`gowa-runG.log`, pas seulement déduit du tri du GLOB — et le basculement serait tout-ou-rien : huit
coquilles d'un coup, un module qui annonce des contextes, des handles et des déblocages qu'il n'a
jamais créés, avec quatre handlers réels qui répondent `NOT_INITIALIZED` ou `UNKNOWN_HANDLE` sur
des identifiants fabriqués. Deux clés n'existent que dans `np.cpp` et sont donc actives par
construction : elles répondent zéro là où `UnlockTrophy` écrit sur disque. `hle::Reg` peut signaler
le doublon en une `emplace`, mais il doit le faire sur `stderr` — `logging::write` n'est pas
utilisable avant `main` et tronquerait `gowa.log` — et la suppression du bloc `np.cpp` doit partir
dans le même commit, sans quoi le binaire refuse de démarrer, ce qui est précisément le but.

# Ordre de travail — les imports non résolus qui restent

> **Mis a jour le 2026-12-11** : l'ecart decrit en §0 n'existe plus. La carte a
> ete regeneree (19:35) et **0 import n'est absent** sur les 558 paires des
> quatre jeux ; les seuls imports encore refuses sont `cellAdec` (8),
> `cellCelpEnc` (8) et `cellBGDLUtility` (1). En §2, la ligne `cellAdec` dit
> « 13 refus » et « codec en LLE » : c'est 10 refus, et le codec n'est pas en LLE
> (`libcelpdec` n'est pas dechiffre, cf. `scan/adec-justification.md`). Les
> comptes « 463 entrees », « 52 lignes de retard », « 216 lignes encore
> absentes », « 165 ouvert » ne decrivent plus l'arbre ; l'ordre de travail
> qu'en tire ce document est sans objet.
> Source : `docs/conformite/data/console-map.json`, `runtime/src/hle/*.cpp`.

Rôle : analyste. Aucun code modifié, aucun build, aucun jeu lancé.
Commandes exécutées : `python3` en lecture sur `console-map.json`, `rg` sur
`runtime/src/hle`, `stat`, `git log -S`. Aucun `kill`, aucun run.

Entrées : `docs/conformite/data/console-map.json` (2,1 Mo, généré le
2026-12-11 15:55), `docs/conformite/audit/resolve-fallback.md` (§4.4),
`docs/conformite/scan/lle-path.md` (§4 et §6), `docs/conformite/00-inventaire.md`
(colonne `risque`), les journaux de run `docs/JOURNAL.md` des trois ports, et
`runtime/src/hle/*.cpp` lu à l'instant.

---

## 0. La carte est en retard de 52 lignes — corrigé ici

`console-map.json` date de **15:55**. Trois commits de cette session sont arrivés
après :

```
ed4d0924 16:11  cellSaveData: cellSaveDataListSave2 -- liste, choix par defaut
fcffa3d1 16:36  cellSaveData: UserListSave et UserListLoad existent
49fbb5b9 17:03  savedata: UserListSave/Load rendent NOUSER pour un compte absent
```

Le générateur lit `runtime/src/hle/*.cpp` du `--tree` qu'on lui passe
(`scan_ours_hle`, `tools/conformite_map.py:262-278`). La carte décrit donc un
arbre antérieur à ces commits ; tout ordre de travail tiré tel quel aurait
demandé de réécrire des handlers qui existent déjà.

Recomptage fait en relisant le disque, avec les trois formes d'enregistrement du
dépôt (`HLE_FUNC(module, name)`, `hle::Reg x("module", "name", …)` et les macros
de refus `X_REFUSAL(name);` dont le module est dans le gabarit
`hle::Reg *_reg_##export("module", #export, …)`) :

```
couvertures lues: 463 entrées enregistrées
map absent: 268 lignes -> encore absent maintenant: 216 lignes (163 distincts)
```

**52 lignes de la carte sont déjà servies** :

| module | lignes | ce qui les sert | commit / fichier |
|---|---|---|---|
| `sceNpCommerce2` | 18 (16 distincts) | les 16 refus nommés | `sceNpCommerce2.cpp:418+` |
| `cellUsbd` | 11 | Init/End `CELL_OK`, 9 transferts `ENOSYS` | `cellUsbd.cpp` |
| `cellAdec` | 8 | 13 refus `CELL_ENOSYS`, codec en LLE | `cellAdec.cpp:40` |
| `cellPamf` | 8 | en cours (fiche `pamf-impl.md`) | `cellPamf.cpp` |
| `cellSysutil` | 7 (5 distincts) | les `cellSaveData*` enregistrés sous `cellSysutil` | `cellSaveData.cpp:1279-1345` |

Point non évident pour `cellSysutil` : les `cellSaveDataListSave2`, `FixedSave2`,
`ListAutoSave`, `UserListSave`, `UserListLoad` sont enregistrés **sous le module
`cellSysutil`** (`cellSaveData.cpp:1279`, `:1288`, `:1298`, `:1308`, `:1330`),
pas sous `cellSaveData`. C'est le bon nom — c'est celui que les EBOOT importent —
et c'est pour ça que `hle::find(module, name)` les trouve. Le seul trou qui reste
dans `cellSysutil` est `cellVideoOutGetNumberOfDevice` (gta) et les trois
`cellWebBrowser*` (lego, `partial`).

Les **216 lignes encore non couvertes** se partagent ainsi :

| sous-ensemble | lignes | dont |
|---|---|---|
| décidé, pas encore écrit | **51** | `cellSail` 37 (« rien »), `cellSearchUtility` 10 (fiche en cours), `cellRtc` 4 (fiche en cours) |
| **ouvert, objet de ce document** | **165** | 112 imports distincts, 16 modules |

États RPCS3 sur les 165 ouvertes : **93 `implemented`, 31 `partial`, 41 `stub`**.
C'est la population que le §4.4 de `resolve-fallback.md` chiffrait à 137/44/87 :
la différence est exactement le travail déjà fait depuis.

---

## 1. Les 16 modules ouverts

`dist` = imports distincts `(module, nom)` ; `impl`/`part`/`stub` = état RPCS3 de
la ligne (`modules.<m>.rows[].rpcs3_state`, jointure par nom, guillemets retirés —
la table `modules` porte les noms avec leurs guillemets littéraux, `"accept"`).

| module | lig | dist | jeux | impl | part | stub | score | jeux concernés |
|---|---|---|---|---|---|---|---|---|
| `sys_net` | 56 | 23 | 3 | 53 | 2 | 1 | 0,261 | rc2, ssx, lego |
| `cellHttp` | 28 | 20 | 3 | 5 | 3 | 20 | 0,150 | rc2, ssx, lego |
| `sceNp` | 25 | 19 | 3 | 9 | 8 | 8 | 0,158 | rc2, ssx, lego |
| `cellSsl` | 9 | 3 | 3 | 3 | 6 | 0 | 1,000 | rc2, ssx, lego |
| `cellMic` | 9 | 9 | 1 | 5 | 3 | 1 | 0,222 | ssx |
| `cellCelpEnc` | 8 | 8 | 1 | 0 | 0 | 8 | 0,125 | ssx |
| `cellMusicDecodeUtility` | 7 | 7 | 1 | 3 | 4 | 0 | 0,143 | ssx |
| `sys_io` (moitié souris) | 5 | 5 | 1 | 3 | 2 | 0 | 0,400 | ssx |
| `cellSysutil` | 4 | 4 | 2 | 1 | 3 | 0 | 0,500 | gta, lego |
| `cellVoice` | 4 | 4 | 1 | 3 | 0 | 1 | 0,500 | rc2 |
| `sceNpTus` | 3 | 3 | 1 | 3 | 0 | 0 | 0,667 | rc2 |
| `cellGame` | 2 | 2 | 2 | 1 | 0 | 1 | 2,000 | gta, lego |
| `sceNpClans` | 2 | 2 | 1 | 2 | 0 | 0 | 1,000 | rc2 |
| `cellHttpUtil` | 1 | 1 | 1 | 1 | 0 | 0 | 2,000 | lego |
| `cellL10n` | 1 | 1 | 1 | 1 | 0 | 0 | 2,000 | rc2 |
| `cellBGDLUtility` | 1 | 1 | 1 | 0 | 0 | 1 | 1,000 | ssx |

### Le score, et pourquoi il ne s'utilise pas seul

Formule demandée : `jeux × w / dist`, avec `w = 2` si la moitié au moins des
lignes sont `implemented`, `1` sinon (jamais 0 : une ligne `stub` reste du
travail à nommer, pas du travail à ignorer).

L'artefact est visible : **`cellGame`, `cellHttpUtil`, `cellL10n` sortent à 2,0
avec 1 ou 2 imports**, en tête devant `sys_net` (56 lignes, 3 jeux) à 0,26. Le
score mesure la *valeur par unité d'effort*, pas la valeur. C'est le bon chiffre
pour choisir un lot de la semaine, le mauvais pour ordonner un plan. L'ordre du
§2 applique donc trois critères explicites par-dessus le score :

1. **appel mesuré** dans un journal de run — un import qu'on a vu tomber dans la
   branche `r3=0` passe avant un import seulement théorique ;
2. **nombre de jeux** — 3 jeux avant 1, à effort comparable ;
3. **danger du 0 actuel** — un handle ou un pointeur rendu à 0 casse loin de la
   cause (`resolve-fallback.md` §3a en donne trois précédents mesurés).

---

## 2. Les 10 prochains modules, dans l'ordre

| # | module | dist | jeux | décision probable | pourquoi |
|---|---|---|---|---|---|
| 1 | `sys_io` moitié souris | 5 | ssx | **HLE** | Les seuls imports dont l'appel est **mesuré** : le journal ssx les nomme quatre fois, `cellMouseInit/GetInfo/ClearBuf` à 3,15 s puis `cellMouseGetDataList` à 23,32 s (manche 31, répété runs 29-32). RPCS3 a un corps réel : non initialisé → `CELL_MOUSE_ERROR_UNINITIALIZED`, initialisé sans souris → `NO_DEVICE` **après** remplissage conditionnel. 5 handlers, une seule fonction de structure à écrire. |
| 2 | `sys_net` | 23 | 3 | **LLE `libnet`**, pas 23 handlers | 53 des 56 lignes sont des exports de `libnet` (`socket`, `recv`, `accept`…), pas des syscalls. `lle-path.md:319-323` place déjà libnet en premier de la chaîne réseau. Notre `sys_net` HLE ne couvre que 6 noms (`np.cpp:77-80`) : écrire les 20 autres est le travail du PRX, pas du runtime. Exception à écrire à la main : `_sys_net_errno_loc` doit rendre une **adresse de `errno`**, jamais 0 (le premier `*errno = …` du titre fauterait à l'adresse 0) ; `sys_net_abort_resolver` (`stub`) → refus nommé. |
| 3 | `sceNp` | 19 | 3 | **HLE** sur les 17 `impl`/`part`, **refus nommé** sur les 8 `stub` | Appelé et conforme : le journal ssx montre `sceNpInit` puis `sceNpManagerGetStatus` à ~190 poll/s (manche 38), et notre `np.cpp:569` rend déjà OFFLINE comme RPCS3. Les 8 `stub` (`GetEntitlement*`, `SubSignin`, `ProfileCallGui`) n'ont aucune donnée RPCS3 : c'est la définition du refus nommé, avec le code de `scan/np.json`. |
| 4 | `cellMusicDecodeUtility` | 7 | ssx | **HLE — récupérer le correctif de ssx-rt** | Déjà écrit et **mesuré vert** hors de cet arbre : manche 45, `Initialize2 func=0x01a7ed20 -> OK, INITIALIZE_RESULT queued` à 28,10 s (run32). Le travail existe ; il s'agit de le porter ici, pas de le réinventer. 3 `implemented` + 4 `partial` à comparer à RPCS3 au passage. |
| 5 | `cellSsl` | 3 | 3 | **HLE minimal** (offline), LLE `libssl` plus tard | 3 noms seulement (`Init`, `End`, `CertificateLoader`) pour 3 jeux : le meilleur rapport jeux/effort du lot après la souris. RPCS3 est lui-même `partial` (6 lignes) ; la cible est l'état « hors ligne » décrit par `AGENTS.md` (« the same offline state for the network »), pas un TLS inventé. `lle-path.md:319` veut libssl **après** libnet et en couple avec libhttp. |
| 6 | `cellHttp` | 20 | 3 | **refus nommé** maintenant, **LLE `libhttp`** après libssl | 20 des 28 lignes sont `stub` chez RPCS3 (120/123 du module) : il n'y a pas de comportement de référence à imiter, donc pas de HLE honnête. Un refus nommé par famille (`Client`/`Transaction`/`Request`) est le seul 0 qui cesse d'être muet. `cellHttpInit`/`cellHttpEnd` sont `implemented` → `CELL_OK` documenté, à ne surtout pas refuser. |
| 7 | `cellGame` | 2 | 2 | **HLE** (1) + **refus nommé** (1) | `cellGameDeleteGameData` est `implemented` chez RPCS3 et `cellGame.cpp` porte déjà 10 handlers : le corps est court. `cellGameGetDiscContentInfoUpdatePath` est `stub` → `CELL_ENOSYS` nommé. 2 lignes, 2 jeux, aucun risque de régression. |
| 8 | `cellL10n` | 1 | rc2 | **LLE `libl10n`** | 1 seul import, `L10nConvertStr`. `lle-path.md:313-316` en fait **le meilleur premier basculement LLE** du dépôt : 165 exports, **0 import** mesuré, risque faible, et les 4 handlers HLE existants (`cellL10n.cpp`) ne couvrent que les conversions UTF. Ce module est donc l'occasion de valider la voie LLE sur un cas où elle ne peut pas casser grand-chose. |
| 9 | `cellMic` | 9 | ssx | **HLE** | 8 `impl`/`part` pour 1 `stub` (`cellMicSetSignalAttr` → refus). La note de `cellAdec.cpp:1-20` établit que le chemin messagerie vocale de ssx est atteint (journal : `ADEC_CELP -> libadec -> libcelpdec`, puis `CELPENC` et `libmic`). `00-inventaire.md` le classe `bloquant probable`. 9 handlers, un jeu — à faire après la souris, même jeu, même run de validation. |
| 10 | `cellVoice` | 4 | rc2 | **HLE** (3) + **refus nommé** (1) | Le refusal est déjà tranché par le précédent du fichier : `cellVoiceResetPort` → `0x80310809` (`CELL_VOICE_ERROR_NOT_IMPLEMENTED`, `cellVoice.cpp:245-253`). Les 3 autres sont `implemented` et `cellVoice.cpp` porte 21 handlers : c'est le même geste que `cellGame`, sur le seul jeu qui va en jeu. |

**Hors top 10 mais à ne pas oublier**, parce que le score les met en tête :
`cellHttpUtil` (1 import, `cellHttpUtilParseUri`, `implemented` — analyse d'URI,
aucune dépendance, c'est un quart d'heure), `sceNpTus` (3, rc2) et `sceNpClans`
(2, rc2) qui se traitent ensemble comme « NP secondaires hors ligne »,
`cellSysutil` (4 : `cellVideoOutGetNumberOfDevice` + 3 `cellWebBrowser*`),
`cellCelpEnc` (8, tous `stub` → refus nommé, même raisonnement que `cellHttp` :
RPCS3 n'a que des `UNIMPLEMENTED_FUNC`), `cellBGDLUtility` (1 `stub`).

---

## 3. Décisions par module, en une ligne

| décision | modules |
|---|---|
| **HLE à écrire** (RPCS3 a un corps réel) | `sys_io`/souris, `sceNp` (17), `cellMusicDecodeUtility`, `cellSsl`, `cellMic`, `cellVoice`, `cellGame` (1), `cellSysutil`, `cellHttpUtil`, `sceNpTus`, `sceNpClans` |
| **refus nommé** (RPCS3 lui-même n'a pas de corps) | `cellHttp` (20), `cellCelpEnc` (8), `cellGameGetDiscContentInfoUpdatePath`, `cellMicSetSignalAttr`, `cellVoiceResetPort`, `cellBGDLUtility`, `sys_net_abort_resolver` |
| **LLE** (le travail est dans le PRX firmware) | `sys_net` → `libnet` ; `cellL10n` → `libl10n` ; puis `cellSsl` et `cellHttp` → `libssl`/`libhttp` |

Aucun module de cette liste ne justifie un `CELL_OK` muet : la règle 2 de
`AGENTS.md` interdit de refuser ce que la console accepte, la règle 1 interdit de
rendre `CELL_OK` pour ce qui n'a pas tourné, et chaque ligne ci-dessus tombe dans
l'une des trois colonnes.

---

## 4. Modules dont l'absence est probablement invisible

Trois niveaux de preuve, à ne pas confondre.

### Niveau A — mesuré : aucun appel

`cellSail` et `cellPamf`, sur le port lego, run de 240 s :
« **Aucun appel `cellSail`/`cellPamf` dans ce run** »
(`ports/ps3-port-lego-avengers/docs/JOURNAL.md:9`). C'est la mesure qui a fondé
la décision « rien » (`scan/sail-decision.md`). Elle est déjà appliquée : ne pas
y revenir, et ne pas compter les 37 lignes de `cellSail` comme du travail.

### Niveau B — probable : la fonctionnalité n'est jamais atteinte

| module | imports | pourquoi c'est probable |
|---|---|---|
| `cellBGDLUtility` | 1 (ssx) | téléchargement en arrière-plan ; aucun run ssx n'atteint un magasin, aucune trace du nom dans le journal |
| `cellHttpUtil` | 1 (lego) | analyse d'URI ; lego ne fait aucune requête HTTP dans les runs mesurés |
| `sceNpClans` | 2 (rc2) | interface de clans ; aucun run ne l'ouvre |
| `sceNpTus` | 3 (rc2) | stockage utilisateur/titre ; le journal rc2 ne cite que sauvegarde et trophées |
| `cellVoice` | 4 (rc2) | chat vocal ; jamais mentionné, et aucun périphérique audio d'entrée n'est ouvert |
| `cellL10n` | 1 (rc2) | une seule conversion ; si rc2 est en anglais, la table de locale n'est peut-être jamais consultée |
| `cellHttp`, `cellSsl` | 20 + 3 | ne se déclenchent que si le titre sort en ligne ; ssx fait `sceNpInit` et du polling de statut, mais aucune transaction HTTP n'apparaît dans les journaux |

### Niveau C — ce que cette liste ne prouve pas, et la mesure qui la trancherait

Les journaux sont de la **prose**, pas un recensement d'imports. Deux limites :

- ssx s'arrête à l'intro (~156 s) et lego au menu (~390 s) : **une absence de
  trace dans ces deux portes ne dit rien des fonctionnalités de fin de jeu**.
  Seul rc2 va en jeu (593 s de cinématique, 750 s mesurées), et son journal est
  un journal de performance — il ne liste aucun import.
- Le journal ssx énumère les imports non implémentés d'un run (« identiques
  runs 29-32 », manche 45) : c'est le seul endroit où un run donne une liste.
  Il contient `cellMouse*`, `cellSearch*`, `cellMusicDecode*` et **rien des 16
  modules ci-dessus** — cohérent avec le niveau B, mais sur 156 s seulement.

La mesure qui convertit « probable » en « prouvé » coûte un run et une commande,
et elle existe déjà dans le runtime (`PS3BASE_RESOLVE_LOG`, `ppu_runtime.cpp:202`) :

```
PS3BASE_RESOLVE_LOG=1 <run vers le menu> 2>&1 | rg -o 'unresolved [a-zA-Z0-9_]+::[a-zA-Z0-9_]+' | sort | uniq -c | sort -rn
```

Sur un run qui atteint le menu, la liste donne exactement les imports réellement
appelés, dans l'ordre de fréquence. Tant qu'elle n'est pas prise, le §4 reste une
hypothèse et le §2 un ordre par valeur attendue, pas par douleur mesurée.

Une réserve de la même nature pèse sur `sys_net` : `libnet` **n'est dans la liste
`files.firmware` d'aucun des trois ports** (8 modules chacun, vérifié :
`liblv2, libsysmodule, libsre, libgcm_sys, libfs, libvdec, libsmvd2,
libspurs_jq`). Les 23 imports `sys_net` ne sont donc aujourd'hui servis que par
les 6 handlers de `np.cpp` ; la décision « LLE » du §2 commence par une ligne
dans `port.json`, pas par un handler.

---

## 5. Ce que ce document n'établit pas

- Il ne dit pas **quels** des 165 imports sont appelés : la carte est statique et
  le §4 donne la mesure qui manque, pas son résultat.
- Il ne tranche pas les 31 lignes `partial` : elles demandent la fiche du module,
  comme le §5 de `resolve-fallback.md` le disait déjà.
- Il ne vérifie pas que les 6 handlers `sys_net` de `np.cpp` rendent bien ce que
  rend `libnet` : c'est un audit de plus, non fait ici.
- Le recomptage du §0 lit trois formes d'enregistrement. Un handler enregistré par
  un quatrième mécanisme serait compté à tort comme absent ; `hle::find` reste la
  référence, pas ce script.

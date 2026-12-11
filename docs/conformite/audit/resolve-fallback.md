# Audit — la branche « import non implémenté » de `resolve()`

> **Mis a jour le 2026-12-11** : la branche ne pose plus `r3 = 0` et ne rend pas
> `0x8001003F`. Depuis `d4a62e5d`, un import non resolu rend **`CELL_ENOSYS`
> 0x80010003**, nomme une fois par slot, avec le compteur par module dans
> `runtime/src/hle_unresolved.cpp` (`ppu_runtime.cpp:1017-1030`). Le litteral
> `0x8001003F` recommande en §6 n'est pas dans l'enumeration de la console
> (`CELL_ENOLICENT` = 0x8001003E) et n'a pas ete retenu.
> Source : `runtime/src/ppu_runtime.cpp:1017-1030`, `hle_unresolved.cpp`.

Rôle : auditeur. Aucun code modifié, aucun build, aucun test, aucun jeu lancé.
Les seules commandes exécutées sont `rg`, `sed`, `awk` et un `python3` de lecture
sur `console-map.json` (pas de build de la carte, lecture du fichier existant).

| rôle | chemin | lignes lues |
|---|---|---|
| résolution | `runtime/src/ppu_runtime.cpp` | `166`, `181-205`, `656-659`, `701-706`, `789-792`, `920-946` |
| précédent syscall | `runtime/src/ppu_runtime.cpp` | `1012-1026` |
| constantes | `runtime/include/runtime/kernel.h` | `1-50` |
| macro HLE | `runtime/include/runtime/hle.h` | `1-40` |
| refus existants | `runtime/src/hle/cellFiber.cpp` | `694-758` |
| refus existants | `runtime/src/hle/cellVoice.cpp` | `245-266` |
| refus existants | `runtime/src/hle/sceNpCommerce2.cpp` | `1-40` |
| carte | `docs/conformite/data/console-map.json` | `modules`, `games`, 2,1 Mo |
| générateur de la carte | `tools/conformite_map.py` | `355-378`, `430-466` |
| coût du scan | `/root/Dev/ps3/ports/ps3-port-rc2/lift/ppu/table.cpp` | `56949` |

---

## 1. Ce que la branche fait, exactement

### 1.1 L'ordre de résolution

`resolve()` (`ppu_runtime.cpp:181-205`) essaie, dans cet ordre :

1. `image::exports[]` : même `nid`, même `module`, **et `loader::image_loaded(image)`**
   (`:188-193`) → renvoie l'index de l'export (≥ 0, donc `st >= 0`, branche LLE) ;
2. `hle::find(module, name)` (`:194-199`) → `kHle` ;
3. sinon `kNone` (`:205`).

La condition `image_loaded` est la seule différence entre « la carte dit LLE » et
« le runtime passe en LLE » : un export n'est retenu que si son image est chargée
au moment de l'appel.

### 1.2 Le bloc, littéralement

```c
// ppu_runtime.cpp:941-945
if (!slot.warned.exchange(true)) {
    LOG_WARN("import", "unimplemented %s::%s (0x%08x) r3=0x%llx r4=0x%llx", imp.module, *imp.name ? imp.name : "?", imp.nid,
             static_cast<unsigned long long>(ctx.gpr[3]), static_cast<unsigned long long>(ctx.gpr[4]));
}
ctx.gpr[3] = 0;
```

- **Log** : niveau `WARN`, tag `import`, texte
  `unimplemented <module>::<nom> (0x<nid>) r3=0x… r4=0x…`.
  Les deux valeurs imprimées sont **les arguments entrants**, pas le retour :
  `r3` est lu avant l'affectation de `:945`, donc `r3=0x…` dans la ligne est
  l'argument 0 de l'appelant. Le retour est toujours `0`, et il n'est jamais
  écrit dans le log.
- **Fréquence du log** : `slot.warned.exchange(true)` → **une seule fois par
  `ImportSlot`**, c'est-à-dire par entrée de table d'imports. Une même fonction
  importée par deux PRX a deux slots, donc deux lignes. Après la première, plus
  rien — sauf `PS3BASE_RESOLVE_LOG` (voir 1.3).
- **Valeur de r3** : `0`, donc `CELL_OK` (`kernel.h:11`). Pour une fonction qui
  rend un handle, un pointeur ou un identifiant, `0` est aussi la valeur nulle :
  `cellAdecOpen` rend un handle 0, `_sys_net_errno_loc` rend un `int*` NULL.
- **Le reste des registres** : `r4`–`r10` gardent les arguments de l'appelant,
  `r3` est la seule écriture. Aucun registre flottant ni vectoriel n'est touché,
  aucune mémoire invitée n'est écrite par ce bloc.
- **Ce qui a été fait avant, pour tous les chemins** : le TOC de l'appelant est
  sauvé à `sp+0x28` (`:791-792`), et le `tap` éventuel est appelé après coup avec
  `ctx.gpr[3]` (`:701-706`) — donc **un tap voit `0`** pour un import de cette
  branche, comme s'il avait réussi.

### 1.3 L'import est-il marqué pour ne pas re-tenter ? **Non.**

```c
// ppu_runtime.cpp:654-659
int32_t st = slot.state.load(std::memory_order_acquire);
if (st == kUnresolved || st == kNone) {
    st = resolve(index, slot);
    slot.state.store(st, std::memory_order_release);
}
```

`kNone` est stocké tel quel et **re-déclenche `resolve()` à chaque appel** : le
slot ne mémorise pas l'échec, seule la ligne de log est mémorisée (`warned`).
Conséquence mesurable : chaque appel d'un import absent refait le balayage
linéaire de `image::exports[]` — **781 entrées** pour rc2
(`lift/ppu/table.cpp:56949`, `export_count = 781`) — plus un `hle::find`
(`std::map`). Le choix est défendable (un PRX chargé plus tard peut fournir
l'export), mais il n'est pas documenté comme tel, et il a deux effets de bord :

1. `PS3BASE_RESOLVE_LOG=1` (`:202-204`) logue un `unresolved` **à chaque appel**
   et non une fois : un import absent appelé à 60 Hz produit 60 `WARN`/s.
2. rien ne distingue « 0 parce que la console rend 0 » de « 0 parce qu'on n'a pas
   regardé » : c'est un défaut, pas une décision, et c'est exactement ce que
   `cellSpurs.cpp:5-12` décrit comme la cause d'un plantage de boot
   (l'event flag « attaché » à 0, puis déréférencé).

---

## 2. Recensement des imports concernés

Source : `console-map.json`, champ `games.<jeu>.rows[].ours == "absent"`.
`ours_state()` (`tools/conformite_map.py:355-378`) applique **le même ordre que
`resolve()`** (export d'image → handler HLE → rien), donc `absent` est la
population de cette branche.

### 2.1 Totaux

| mesure | valeur |
|---|---|
| lignes `absent` sur les 4 jeux | **268** |
| imports distincts `(module, nom)` | **211** (les 57 de différence sont des imports partagés entre jeux) |
| modules concernés | **23** |
| par jeu | rc2 **47**, ssx **114**, lego **104**, gta **3** |

Les 4 jeux du dossier de conformité sont `rc2`, `ssx`, `lego`, `gta`
(`console-map.json`, clé `games`).

### 2.2 Les 10 modules les plus touchés

| # | module | lignes absentes | dont distincts | jeux touchés |
|---|---|---|---|---|
| 1 | `sys_net` | 56 | 23 | 3 — rc2, ssx, lego |
| 2 | `cellSail` | 37 | 37 | 1 — lego |
| 3 | `cellHttp` | 28 | 20 | 3 — rc2, ssx, lego |
| 4 | `sceNp` | 25 | 19 | 3 — rc2, ssx, lego |
| 5 | `sceNpCommerce2` | 18 | 16 | 2 — ssx, lego |
| 6 | `cellSysutil` | 11 | 9 | **4 — rc2, ssx, lego, gta** |
| 7 | `cellUsbd` | 11 | 11 | 1 — lego |
| 8 | `cellSearchUtility` | 10 | 10 | 1 — ssx |
| 9 | `cellMic` | 9 | 9 | 1 — ssx |
| 10 | `cellSsl` | 9 | 3 | 3 — rc2, ssx, lego |

Ces 10 modules portent **214 des 268 lignes (80 %)**, 157 des 211 imports
distincts, et ils couvrent **les 4 jeux** — gta n'apparaît que par
`cellSysutil` (2 lignes). Quatre modules sur dix touchent 3 jeux
(`sys_net`, `cellHttp`, `sceNp`, `cellSsl`), un seul les touche tous les quatre.

Les 13 modules restants (54 lignes, 54 imports distincts, aucun doublon entre
jeux) sont listés dans le tableau du § 4.3.

### 2.3 Le fait décisif : ce que RPCS3 sait faire de ces 268 lignes

Jointure par `(module, nom)` sur `modules.<module>.rows[].rpcs3_state`
(la jointure par NID échoue pour `sys_net` : la carte porte `"socketpoll"` avec
`4FEC9C84` côté module et `socketpoll` avec `051EE3EE` côté jeu — deux versions
du PRX ; d'où la jointure par nom) :

| état RPCS3 | lignes | part |
|---|---|---|
| `implemented` | **137** | 51 % |
| `partial` | 44 | 16 % |
| `stub` (RPCS3 lui-même ne sait pas) | **87** | 32 % |

Autrement dit : **plus de la moitié de ce qui tombe dans la branche est du
travail que la console fait réellement** et que RPCS3 a déjà décrit — ce n'est
pas « inconnu », c'est « pas encore fait chez nous ». Et un tiers est
effectivement inconnu, y compris de RPCS3.

### 2.4 Réserves de lecture

- La carte est **statique** : `ours = absent` veut dire « tomberait dans cette
  branche si le titre appelait l'import », pas « y tombe sur un run mesuré ».
- La branche n'est atteinte que si l'image exportant l'import **n'est pas
  chargée** au moment de l'appel. Pour `cellSpurs`, ce n'est pas le cas : libsre
  est chargée, donc les 47 imports `cellSpurs` répondent en LLE et ne tombent
  pas ici (cf. `audit/spurs.md` § 1).
- `ours = absent` ne dit rien des handlers **enregistrés mais vides**, qui
  répondent dans la branche `kHle` avec leur propre valeur inventée. C'est un
  autre audit ; il n'est pas compté ici.

---

## 3. Trois options

Les deux règles citées sont celles de l'`AGENTS.md` de ce worktree, mot pour mot :
« **Never a fake success** — An unimplemented syscall, NID or firmware import
returns an explicit error and logs its name » (règle 1) et « **An implemented
syscall answers what the console answers** — […] It is not a licence to refuse
work the console performs » (règle 2). Son point 3 donne le critère de partage :
« Reserve explicit refusals for what genuinely is not implemented, and name it in
the log. »

### (a) Laisser `r3 = 0`

C'est ce que fait le code aujourd'hui, et c'est ce qu'AGENTS.md appelle un faux
succès quand la fonction « n'a pas tourné » : `CELL_OK` « tells the caller its
state was created when it was not, and the failure then surfaces far from the
cause ».

Le dépôt a déjà payé trois fois pour cette valeur :

- `cellSpurs.cpp:5-12` : les imports `cellSpurs*` tombaient ici, rendaient 0, le
  titre a stocké l'event flag 0 et déréférencé → `unknown indirect target
  0x00000000` au boot ;
- `lv2/memory.cpp:24-29` : `sys_vm_memory_map` rendait 0, « the caller stored
  that 0 into its pool pointer. The next write through that pointer faulted at
  guest address 0 » ;
- `_sys_net_errno_loc`, une des 56 lignes `sys_net` : la console rend une
  adresse de `errno`. Ici elle rendrait 0, donc un `int*` NULL, et le premier
  `*errno = …` du titre fauterait à l'adresse 0.

**Verdict** : (a) ne respecte pas la règle 1 (« never a fake success »). Ce n'est
pas la règle 2 qui le condamne — la 2 dit seulement l'inverse, qu'on ne doit pas
refuser ce que la console accepte.

### (b) Rendre `CELL_ENOSYS` partout

Ça respecte la règle 1 et viole la règle 2 sur **137 lignes sur 268**, dont des
chemins de démarrage. Le dépôt a mesuré ce coût, quatre fois :

- `lv2/stubs_rdr.cpp:33-44` : `sys_net_infoctl` / `sys_net_bnet_sysctl`
  rendaient `CELL_ENOTSUP` « on the theory that naming the missing stack was
  more honest — and that is the mistake AGENTS.md now records: […] it also cost
  7081 frame flips on this very title » ;
- `lv2/fs.cpp:410-420` : un `ENOSYS` sur `sys_fs_chmod` « stopped the
  installation with no error and no progress » ;
- `hle/cellUserInfo.cpp:4-6` : « Returning ENOSYS gave the caller a null list,
  and the trophy thread then dereferenced a field of a structure nobody had
  filled » ;
- `hle/cellL10n.cpp:5-8` : « Returning ENOSYS left the caller with an empty
  string, so the UI came up with no labels at all » ;
- `lv2/mmapper.cpp:365-370` le dit dans les termes de la règle : « returning
  ENOSYS […] refuses work the console performs, which AGENTS.md forbids ».

Et le cas le plus net est dans la carte : `cellHttpInit` et `cellHttpEnd` sont
`rpcs3_state = implemented` ; `cellSaveDataListAutoSave`,
`cellSaveDataFixedSave2`, `cellSaveDataUserListSave` (3 des 11 lignes
`cellSysutil`) aussi. Un `ENOSYS` global les casserait.

**Verdict** : (b) ne respecte pas la règle 2, avec quatre précédents mesurés
dans ce dépôt.

### (c) Enregistrer des refus nommés par module

Un import classé, avec son code et sa citation, au lieu d'un défaut unique.
Trois classes, et c'est la classe qui décide de `r3` :

| classe | condition | `r3` | log |
|---|---|---|---|
| `ok` | la fiche, ou RPCS3, montre que la console rend `CELL_OK` (no-op local, hint, requête dont 0 est vrai) | 0 | `LOG_DEBUG` avec la citation — modèle `cellLibprof` (`cellVoice.cpp:257-264`) |
| `refuse(code)` | la fiche, ou RPCS3, documente une erreur, **ou** RPCS3 lui-même est `stub` et aucune fiche ne dit que la console réussit | `code`, nommé | `LOG_WARN` une fois, `module::nom` + code + raison |
| `refuse(CELL_ENOSYS)`, sous-classe `unknown` | aucune donnée : ni fiche, ni corps RPCS3. C'est encore « pas implémenté », donc la règle 3 de l'`AGENTS.md` du worktree s'applique — « Reserve explicit refusals for what genuinely is not implemented, and name it in the log » | `CELL_ENOSYS` (`0x80010003`), nommé | `LOG_WARN` une fois, `module::nom` + `UNKNOWN` + compteur ; la ligne reste dans la carte comme fiche à écrire |

Le 0 n'est donc plus un défaut : il n'existe que dans la ligne `ok`, et seulement
avec une citation. Un import dont on ne sait rien renvoie un refus nommé et
compté, pas un succès étiqueté — c'est la seule lecture qui satisfasse à la fois
« jamais de faux succès » et « ne pas refuser ce que la console accepte », puisque
refuser un import dont on ignore tout ne refuse rien que la console soit connue
pour accepter.

**Pourquoi (c) est la seule qui respecte les deux règles :**

- règle 1 : plus aucune ligne n'est un 0 muet ; `refuse` rend un code nommé et
  `unknown` est refusé aussi, nommé et compté, au lieu de passer pour un succès ;
- règle 2 : les 137 lignes `implemented` ne sont **jamais** refusées — elles
  sont la liste de travail « à implémenter » — et les `ok` gardent le 0 que la
  console rend, avec la citation qui le justifie ;
- elle est déjà la pratique du dépôt : `cellFiber.cpp:694-701` (refus nommé),
  `cellVoice.cpp:257-264` (no-op cité), `sceNpCommerce2.cpp:20-25` (non
  enregistrement volontaire, « they log as unimplemented imports with their
  name, which is what AGENTS.md asks for »).

Et elle répare une incohérence de ce même module : `sceNpCommerce2.cpp:20-25`
annonce que les fonctions non enregistrées « log as unimplemented imports with
their name », ce qui est vrai, **mais elles rendent aussi 0**, ce que le
commentaire ne dit pas — et 18 lignes de ssx/lego en dépendent.

**Verdict : (c)**, à condition que la classe vienne de la carte et de la fiche,
jamais d'une intuition par module.

---

## 4. La forme exacte d'un refus nommé dans ce runtime

### 4.1 Ce qui existe déjà (à réutiliser, pas à réinventer)

Il n'y a **aucune macro de refus** dans `runtime/include/runtime/hle.h` : la
seule macro est `HLE_FUNC(module, name)` (`hle.h:33-36`). La forme existante est
un handler écrit à la main, en trois variantes :

**a. Refus nommé d'une fonction** — `cellFiber.cpp:694-701` :

```c
/* These four used to be a bare `ret(ctx, 0)`, which is the fake success
 * AGENTS.md forbids: ... */
HLE_FUNC(cellFiber, cellFiberPpuCheckStackLimit) {
    LOG_WARN("cellFiber", "CheckStackLimit is not implemented");
    ret(ctx, CELL_FIBER_ERROR_INVAL);
}
```

**b. No-op documenté** — `cellVoice.cpp:257-264` :

```c
HLE_FUNC(cellLibprof, cellUserTraceRegister) {
    LOG_DEBUG("cellLibprof", "cellUserTraceRegister -> CELL_OK (no trace backend; cellLibprof.cpp:12-16)");
    hle::ret(ctx, 0);
}
```

**c. Refus nommé au niveau dispatcher** — `ppu_runtime.cpp:1012-1025`, pour les
syscalls : `LOG_WARN` une fois par numéro, nom de spécification, puis
`r3 = 0x8001003F`.

Deux réserves sur (c), à ne pas recopier telles quelles :

- `0x8001003F` **n'est pas `CELL_ENOSYS`**. `kernel.h:14` définit
  `CELL_ENOSYS = 0x80010003`, et la valeur `0x8001003F` n'existe nulle part dans
  `refs/rpcs3/rpcs3/Emu/Cell/ErrorCodes.h` (l'énumération s'arrête à
  `CELL_ENOLICENT = 0x8001003E`) ni ailleurs dans ce dépôt. Un refus d'import
  doit citer un code de la table du module, ou `CELL_ENOSYS` (`0x80010003`),
  jamais ce littéral.
- la branche d'import est dans `call_import_inner`, pas dans `syscall()` : la
  forme (c) ne s'y transpose pas directement, il faut la forme (a) ou un état
  `kRefuse` (ci-dessous).

### 4.2 Ce qui manque, et la proposition minimale

Le refus est aujourd'hui **nommé dans le log** mais pas **dans le code** : le
choix de `r3` est un littéral unique. La proposition minimale, dans le style du
dépôt :

1. une table statique, à côté de `lv2::table()` et du registre HLE :

```c
/* Proposition -- n'existe pas encore. */
struct ImportPolicy {
    const char* module;
    const char* name;
    int32_t     code;    /* 0 == la console rend CELL_OK, avec citation en 'why' */
    bool        unknown; /* true == aucune donnée : code = CELL_ENOSYS, log UNKNOWN */
    const char* why;     /* fichier:ligne de la fiche ou de RPCS3 */
};
const ImportPolicy& import_policy(const char* module, const char* name);
```

2. deux états de plus dans `resolve()` : `kRefuse = -4`, `kUnknown = -5`,
   rangés dans `slot.state` — ce qui au passage **règle la re-tentative** :
   `kRefuse`/`kUnknown` ne re-déclenchent plus le balayage des 781 exports,
   seuls `kUnresolved`/`kNone` le font ;
3. dans le bloc `:941-945`, trois sorties explicites au lieu de `ctx.gpr[3] = 0` :
   `ret(0)` avec `LOG_DEBUG(why)` pour `ok`, `ret(code)` avec `LOG_WARN` pour
   `refuse`, `ret(CELL_ENOSYS)` avec `LOG_WARN("… UNKNOWN")` pour la sous-classe
   `unknown`.

L'alternative, plus longue mais sans nouveau mécanisme, est d'enregistrer des
`HLE_FUNC` de forme (a) pour chaque import à refuser : `hle::find` passe avant la
branche, donc c'est déjà supporté, et le refus vit dans le fichier du module avec
sa citation. Pour 87 lignes `stub` réparties sur 10 modules, la table est plus
tenable ; pour un module qui a déjà un fichier (`sceNpCommerce2`), le handler est
plus juste.

### 4.3 Priorités

Deux listes, parce que les deux règles ne s'appliquent pas aux mêmes lignes.

**Refus à écrire en premier** — lignes `stub` (RPCS3 ne sait pas, donc rien ne
justifie un `CELL_OK`), classées par « module entièrement absent » puis par
nombre de jeux :

| ordre | module | lignes `stub` | dont tout le module est absent | jeux |
|---|---|---|---|---|
| 1 | `cellUsbd` | 11 / 11 | oui (`ours = 0`) | lego |
| 2 | `cellCelpEnc` | 8 / 8 | oui | ssx |
| 3 | `sceNpCommerce2` | 18 / 18 | non (26 servis à RDR) | ssx, lego |
| 4 | `cellHttp` | 20 / 28 | oui | rc2, ssx, lego |
| 5 | `cellSail` | 17 / 37 | oui | lego |
| 6 | `sceNp` | 8 / 25 | non (30 servis) | rc2, ssx, lego |
| 7 | `cellBGDLUtility` | 1 / 1 | oui | ssx |
| 8 | `cellGame` | 1 / 2 | non | gta, lego |
| 9 | `cellVoice` | 1 / 4 | non | rc2 |
| 10 | `cellMic` | 1 / 9 | non | ssx |
| 11 | `sys_net` | 1 / 56 | non | rc2, ssx, lego |

Pour `sceNpCommerce2`, le code est déjà écrit dans `commerce2_hle.h` et cité :
`SCE_NP_COMMERCE2_ERROR_SERVER_MAINTENANCE` (données du magasin) et
`SCE_NP_COMMERCE2_ERROR_INVALID_RESULT_DATA` (tout payload). Il suffit de le
rendre au lieu de 0.

**À implémenter, jamais à refuser** — lignes `implemented`/`partial` : la
console fait quelque chose, la règle 2 interdit de refuser. Par ordre de
danger du 0 actuel :

| ordre | module | lignes non-`stub` | ce que le 0 casse |
|---|---|---|---|
| 1 | `cellAdec` | 8 (`cellAdecOpen`, `DecodeAu`, `GetPcm`…) | un handle 0 puis `DecodeAu(0, …)` — ssx |
| 2 | `cellPamf` | 8 (`ReaderInitialize`, `GetStreamInfo`…) | lecteur de conteneur vide — lego |
| 3 | `cellSysutil` | 11 (`cellSaveData*` ×5, `cellVideoOutGetNumberOfDevice`…) | la sauvegarde et le choix de mode — 4 jeux |
| 4 | `cellRtc` | 4 (`GetTick`, `GetTime_t`, `ConvertUtcToLocalTime`) | horodatage 0 |
| 5 | `cellSearchUtility` | 10 | recherche de contenu, ssx |
| 6 | `cellMic` | 8 | micro, ssx |
| 7 | `cellMusicDecodeUtility` | 7 | musique, ssx |
| 8 | `cellSsl` | 9 | TLS, 3 jeux |
| 9 | `sys_io` | 5 | E/S, ssx |
| 10 | `cellVoice` | 3 | rc2 |
| 11 | `sceNpTus` / `sceNpClans` / `cellHttpUtil` / `cellL10n` | 3 / 2 / 1 / 1 | petits, tous `implemented` |

`sys_net` est un cas à part : 53 de ses 56 lignes sont `implemented` par RPCS3,
ce sont des exports du PRX `libnet` (`socketpoll`, `recvfrom`, `accept`…) et non
des syscalls `sys_net_bnet_*`. La bonne réponse n'est ni un refus ni un handler :
c'est **la voie LLE** (charger `libnet`) ou l'implémentation des exports du PRX.
Le 0 actuel y est le comportement que `AGENTS.md` et `stubs_rdr.cpp:33-44`
décrivent comme *correct* pour `sys_net_infoctl`, et dangereux pour
`_sys_net_errno_loc` — d'où la classe par import, pas par module.

### 4.4 Tableau demandé — module | imports absents | jeux | refus proposé

`impl`/`part`/`stub` = état RPCS3 de la ligne (`console-map.json`,
`modules.<m>.rows[].rpcs3_state`).

| module | imports absents | jeux | refus proposé |
|---|---|---|---|
| `sys_net` | 56 | rc2, ssx, lego | **aucun refus** : 53 `impl` — exports de `libnet`, à servir en LLE ; `sys_net_abort_resolver` (`stub`) → `CELL_ENOSYS` nommé |
| `cellSail` | 37 | lego | 17 `stub` → `CELL_ENOSYS` nommé ; 13 `impl` + 7 `part` → implémenter |
| `cellHttp` | 28 | rc2, ssx, lego | 20 `stub` → `CELL_ENOSYS` nommé (famille `Client`/`Transaction`/`Request`) ; `cellHttpInit`/`cellHttpEnd` sont `impl` → implémenter |
| `sceNp` | 25 | rc2, ssx, lego | 8 `stub` (`GetEntitlement*`, `SubSignin`, `ProfileCallGui`…) → code d'erreur `sceNp` de la fiche `np.json` ; 17 `impl`/`part` → implémenter |
| `sceNpCommerce2` | 18 | ssx, lego | 18 `stub` → `SCE_NP_COMMERCE2_ERROR_SERVER_MAINTENANCE` / `…_INVALID_RESULT_DATA` (déjà cités dans `commerce2_hle.h`) |
| `cellSysutil` | 11 | rc2, ssx, lego, gta | **aucun refus** : 11 `impl`/`part` (dont 5 `cellSaveData*`) → implémenter |
| `cellUsbd` | 11 | lego | 11 `stub` → `CELL_ENOSYS` nommé (pas de pile USB ; `cellUsbdInit` ne doit pas rendre `CELL_OK`) |
| `cellSearchUtility` | 10 | ssx | **aucun refus** : 10 `impl`/`part` → implémenter |
| `cellMic` | 9 | ssx | 1 `stub` (`cellMicSetSignalAttr`) → `CELL_ENOSYS` ; 8 `impl`/`part` → implémenter |
| `cellSsl` | 9 | rc2, ssx, lego | **aucun refus** : 9 `impl`/`part` → implémenter (sinon TLS « up » à 0) |
| `cellAdec` | 8 | ssx | **aucun refus** : 8 `impl` → implémenter (handle 0 interdit) |
| `cellCelpEnc` | 8 | ssx | 8 `stub` → `CELL_ENOSYS` nommé |
| `cellPamf` | 8 | lego | **aucun refus** : 8 `impl` → implémenter |
| `cellMusicDecodeUtility` | 7 | ssx | **aucun refus** : 7 `impl`/`part` → implémenter |
| `sys_io` | 5 | ssx | **aucun refus** : 5 `impl`/`part` → implémenter |
| `cellRtc` | 4 | ssx | **aucun refus** : 4 `impl` → implémenter |
| `cellVoice` | 4 | rc2 | 1 `stub` (`cellVoiceResetPort`) → `0x80310809` (`CELL_VOICE_ERROR_NOT_IMPLEMENTED`, précédent `cellVoice.cpp:245-253`) ; 3 `impl` → implémenter |
| `sceNpTus` | 3 | rc2 | **aucun refus** : 3 `impl` → implémenter |
| `cellGame` | 2 | gta, lego | 1 `stub` (`cellGameGetDiscContentInfoUpdatePath`) → `CELL_ENOSYS` nommé ; 1 `impl` → implémenter |
| `sceNpClans` | 2 | rc2 | **aucun refus** : 2 `impl` → implémenter |
| `cellBGDLUtility` | 1 | ssx | 1 `stub` → `CELL_ENOSYS` nommé |
| `cellHttpUtil` | 1 | lego | **aucun refus** : 1 `impl` → implémenter |
| `cellL10n` | 1 | rc2 | **aucun refus** : 1 `impl` → implémenter (le précédent `cellL10n.cpp:5-8` interdit `ENOSYS`) |

Bilan : **87 lignes** relèvent d'un refus nommé, **137** d'une implémentation,
**44** `partial` (RPCS3 en fait une partie : implémenter, jamais refuser par
défaut, et trancher les cas limites par fiche). Aucune ligne ne relève d'un 0 par
défaut : le seul 0 qui reste est celui des lignes `ok`, et il porte sa citation.

---

## 5. Ce que cet audit ne prouve pas

- Il ne dit pas combien de ces imports sont réellement appelés à l'exécution :
  la carte est statique, et une ligne `absent` jamais appelée ne coûte rien.
  La mesure existe (`PS3BASE_RESOLVE_LOG`, `slot.warned`) mais n'a pas été prise
  ici (aucun run autorisé).
- Il ne tranche pas les 44 lignes `partial` : il leur faut la fiche du module.
- Il ne propose pas de code : la table `ImportPolicy` du § 4.2 est une forme, pas
  un patch.
- Il n'a pas vérifié que `hle::find` couvre bien tous les `implemented` de la
  carte : une ligne `absent` avec `rpcs3_state = implemented` peut aussi être un
  handler enregistré sous un autre nom de module. La carte applique déjà ce
  repli (`conformite_map.py:374-377`), donc le compte est cohérent avec elle,
  pas avec le registre lu à la main.

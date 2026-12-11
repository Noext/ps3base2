# Les quatre `{ ret(ctx, 0); }` de `np.cpp` — tranchés contre la référence

Worktree : `.agents/worktrees/hle-conformite` (branche `hle-conformite`, `58b928a8`).
Référence : `refs/rpcs3/rpcs3` (le lien `refs -> /root/Dev/ps3base/refs` est cassé dans ce
worktree ; le dépôt réel est `/root/Dev/ps3/refs/rpcs3`).
Patch : `/tmp/opencode/fiches/ret0-trancher.patch` (193 lignes, `git apply --check` = 0).

---

## 1. Verdict en une table

| handler | `np.cpp` | la référence écrit-elle ? | classement | conséquence |
|---|---|---|---|---|
| `sys_net_finalize_network` | :72 (→ :76 après patch) | **non** — aucun argument, aucun état guest (`sys_net_.cpp:361-366`) | **(a) vrai no-op** | rien à corriger ; documenté en JUSTIFIED |
| `sceNpMatching2SignalingGetLocalNetInfo` | :397 | **oui** — 3 champs BE sur 4 (`sceNp2.cpp:1826-1849`) | **(b) doit écrire** | faux succès réel : le patch écrit la structure |
| `sceNpMatching2GetEventData` | :398 | **non, si la file est vide** ; 0 est la réponse (octets copiés) (`sceNp2.cpp:864-881`) | **(a) no-op sur la sortie + 2 contrôles manquants** | faux succès *de forme* : 0 sans les contrôles d'argument |
| `sceNpMatching2ClearEventData` | :399 | **non** — contrôle d'init puis CELL_OK (`sceNp2.cpp:1419-1431`) | **(a) vrai no-op + 1 contrôle manquant** | faux succès *de forme* : 0 avant `Matching2Init2` |

Aucun des quatre ne relève de **(c) doit refuser** : la référence les implémente tous les
quatre, trois avec `CELL_OK` sans écriture, un avec une écriture. Un `CELL_ENOSYS` inventé
ici serait exactement le défaut inverse de celui qu'on corrige — refuser ce que la console
accepte (`AGENTS.md`, §« An implemented syscall answers what the console answers »).

Un seul des quatre est donc un **faux succès au sens plein** (rendre 0 en laissant la
sortie du appelant intacte alors qu'elle doit être remplie) : `SignalingGetLocalNetInfo`.
Les trois autres sont des **no-ops légitimes auxquels il manque des contrôles** — le
détecteur `tests/check_stub_success.py` les compte ensemble parce qu'il ne lit que la
forme du corps, pas la référence.

### Sur le préalable « aucun n'est importé par les 4 jeux »

Exact pour les trois `sceNp2` : absents de `/games/{rc2,ssx,lego,gta}/rows`
(`docs/conformite/data/console-map.json`). **Inexact pour `sys_net_finalize_network`** :
rc2 et ssx l'importent (`B68D5625`), mais le résolveur le sert en **LLE** (`"ours": "LLE",
"where": "image liftée"`), donc notre handler HLE n'est jamais atteint par ces deux titres.
Aucun des quatre n'est donc sur un chemin chaud aujourd'hui — ce qui ne change rien au
classement, seulement à l'urgence. Le risque est pour le prochain titre, pas pour ceux-ci.

---

## 2. `sys_net_finalize_network` — (a), vrai no-op

`refs/rpcs3/.../Modules/sys_net_.cpp:361-366`, en entier :

```cpp
s32 sys_net_finalize_network()
{
	libnet.todo("sys_net_finalize_network()");

	return CELL_OK;
}
```

- **Hors ligne** : `CELL_OK`, toujours. Aucun test d'état, aucune condition.
- **Écrit quoi ?** Rien. La fonction ne prend **aucun argument** — il n'y a pas de pointeur
  de sortie à remplir, donc pas de faux succès possible : il n'existe rien que l'appelant
  puisse lire et trouver non écrit.
- La console démonte la couche socket ; RPCS3 ne modélise pas cet état, et notre runtime
  non plus (`sys_net_initialize_network_ex` ne crée rien, `socket` rend un fd constant).
  Il n'y a donc pas d'état à détruire, et 0 est la réponse complète.

Correction : aucune dans le corps. Seule ajoutée une référence en commentaire, et l'entrée
`JUSTIFIED` du détecteur — c'est le mécanisme prévu pour « zéro est la bonne réponse ».

---

## 3. `sceNpMatching2SignalingGetLocalNetInfo` — (b), doit écrire

`sceNp2.cpp:1826-1849`, dans l'ordre exact de la référence :

```cpp
if (!nph.is_NP2_Match2_init)                              // :1832
    return SCE_NP_MATCHING2_ERROR_NOT_INITIALIZED;        // :1834  0x80022303
if (!netinfo || netinfo->size != sizeof(SceNpMatching2SignalingNetInfo))
    return SCE_NP_MATCHING2_ERROR_INVALID_ARGUMENT;        // :1839  0x8002230a
netinfo->localAddr  = nph.get_local_ip_addr();            // :1842
netinfo->mappedAddr = nph.get_public_ip_addr();           // :1843
netinfo->natStatus  = SCE_NP_SIGNALING_NETINFO_NAT_STATUS_TYPE2;  // :1846
return CELL_OK;
```

- **Écrit quoi ?** Trois des quatre `be_t<u32>` de `SceNpMatching2SignalingNetInfo`
  (`sceNp2.h:1558-1564`) : `size` est **lu** (il vient de l'appelant) et jamais réécrit ;
  `localAddr`, `mappedAddr`, `natStatus` sont écrits aux offsets 4, 8, 12. La structure
  fait 16 octets.
- **Hors ligne** : `local_ip_addr` et `public_ip_addr` valent **0**. Ce ne sont pas des
  valeurs inventées pour l'occasion : `np_handler.h:439-440` les initialise à zéro
  (`be_t<u32> local_ip_addr{}`), et les seules affectations sont `np_handler.cpp:480` et
  `:976`, toutes deux **dans la branche `is_connected`**. `natStatus` vaut 2
  (`sceNp.h:1008`), que RPCS3 qualifie lui-même de « pure speculation » (`:1845`) et écrit
  quand même.
- **Notre 0 sans écriture** : l'appelant fait `if (rc == 0) use(ni.localAddr)`. Il lit trois
  champs que personne n'a écrits — la pile de l'appelant, ou un tampon réutilisé. C'est
  exactement le « the failure surfaces far from its cause » de D-002 : le titre croit
  connaître son adresse publique et son type de NAT et prend une décision de signaling
  dessus.
- **Cohérence interne à vérifier** : ces valeurs doivent s'accorder avec ce que
  `cellNetCtl` répond déjà dans cet arbre, sinon un titre qui compare les deux voit une
  contradiction. Elles s'accordent : `netctl_hle.h:162` `Env.local_ip = 0`,
  `:107` `NATINFO_NAT_TYPE_2 = 2`, `:341`/:344 (`get_nat_info` écrit `nat_type = 2` et
  `mapped_addr = 0`) — soit les mêmes 0 / 0 / 2.

Écart assumé avec la référence : un `netinfo` non mappé rend **INVALID_ARGUMENT** chez nous
là où RPCS3 déréférence et faute (VM). C'est la convention du dépôt — `cellNetCtl` rend
`ERROR_INVALID_ADDR` 0x80130107 (`netctl_hle.h:38`, `:287`) pour un pointeur de sortie non
mappé — et elle est imposée par
`tools/check-hle-guards.py`, qui refuse un `vm::write32` sans garde `range_mapped` en
amont. C'est un plantage remplacé par un code, pas un succès inventé.

---

## 4. `sceNpMatching2GetEventData` — (a) sur la sortie, deux contrôles manquants

`sceNp2.cpp:864-881` :

```cpp
if (!nph.is_NP2_Match2_init) return SCE_NP_MATCHING2_ERROR_NOT_INITIALIZED;   // :870
if (!buf) return SCE_NP_MATCHING2_ERROR_INVALID_ARGUMENT;                     // :875
return not_an_error(nph.get_match2_event(eventKey, buf.addr(), bufLen));      // :881
```

et `np_handler.cpp:1022-1044` :

```cpp
if (!match2_req_results.contains(event_key)) return 0;   // :1026-1027
...
const u32 size_copied = std::min(size, data.size());     // :1032
if (dest_addr && size_copied) { memcpy(...); }           // :1034-1038
return size_copied;                                      // :1043
```

- **Écrit quoi ?** Le **contenu** de l'événement, et seulement s'il existe ; la réponse est
  le nombre d'octets copiés, en `not_an_error`. File vide → `0` octet copié, **aucune
  écriture**, et c'est la réponse correcte.
- **Notre runtime ne met jamais d'événement en file** (rien n'appelle une pendaison
  `match2` ici), donc on est toujours dans la branche `:1026-1027` : 0 et rien d'écrit.
  Le `ret(ctx, 0)` tombe donc juste **par accident de valeur**, pas par construction.
- Ce qui manque est ailleurs : `0` est rendu **avant** d'avoir vérifié `match2_init` et la
  nullité de `buf`. Un appel avant `sceNpMatching2Init2` doit être `NOT_INITIALIZED`, un
  `buf` nul doit être `INVALID_ARGUMENT`. C'est peu, mais c'est la différence entre « j'ai
  copié 0 octet » et « je n'ai pas regardé ».

---

## 5. `sceNpMatching2ClearEventData` — (a), un contrôle manquant

`sceNp2.cpp:1419-1431` : contrôle d'init (`:1425`, sinon `NOT_INITIALIZED`), puis
`return CELL_OK;` sans rien écrire — deux arguments, aucun pointeur de sortie. Il n'y a
même rien à effacer puisque la file est toujours vide ; la référence non plus ne libère
rien ici (c'est `get_match2_event` qui `free` et `erase`, `:1040-1041`).

Seul manque : le contrôle d'init avant le 0.

---

## 6. Le patch

S'applique sur `58b928a8` (`git apply --check` = 0). Quatre fichiers, aucune autre
modification ; le worktree a été laissé propre après vérification.

- `runtime/src/hle/np_hle.h` — les règles, comme le reste du module (le fichier s'annonce
  comme « la logique de décision, les handlers ne font que lier »). Ajoute
  `E_MATCH2_NOT_INITIALIZED` (0x80022303), `E_MATCH2_INVALID_ARGUMENT` (0x8002230a),
  `MATCH2_SIGNALING_NETINFO_SIZE` (16), `MATCH2_NAT_STATUS_TYPE2` (2), `struct NetInfo`
  et les trois fonctions `signaling_local_net_info`, `match2_get_event_data`,
  `match2_clear_event_data`.
- `runtime/src/hle/np.cpp` — les quatre handlers. Le corps de `sys_net_finalize_network`
  est inchangé (il est correct), commentaire de référence ajouté ; les trois `sceNp2`
  lisent/écrivent réellement.
- `tests/np.cpp` — section 9, 10 `CHECK` sur les règles (ordre des contrôles inclus).
- `tests/check_stub_success.py` — `BUDGET` 17 → 13 et `sys_net_finalize_network` en
  `JUSTIFIED`.

Extrait du cœur du patch (le reste est dans `ret0-trancher.patch`) :

```cpp
/* np_hle.h */
inline NetInfo signaling_local_net_info(bool match2_init, bool have_netinfo, uint32_t size) {
    if (!match2_init) return NetInfo{E_MATCH2_NOT_INITIALIZED, false, 0, 0, 0};
    if (!have_netinfo || size != MATCH2_SIGNALING_NETINFO_SIZE)
        return NetInfo{E_MATCH2_INVALID_ARGUMENT, false, 0, 0, 0};
    return NetInfo{0, true, 0, 0, MATCH2_NAT_STATUS_TYPE2};
}
```

```cpp
/* np.cpp -- le binding, seul endroit qui connaît les offsets */
HLE_FUNC(sceNp2, sceNpMatching2SignalingGetLocalNetInfo) {
    const uint32_t netinfo = a32(ctx, 0);
    const bool have = netinfo && vm::range_mapped(netinfo, np::MATCH2_SIGNALING_NETINFO_SIZE);
    const np::NetInfo r =
        np::signaling_local_net_info(g_np.match2_init, have, have ? vm::read32(netinfo) : 0);
    if (r.code) return ret(ctx, r.code);
    vm::write32(netinfo + 4, r.local_addr);
    vm::write32(netinfo + 8, r.mapped_addr);
    vm::write32(netinfo + 12, r.nat_status);
    ret(ctx, 0);
}
```

---

## 7. Ce qui a été mesuré, et ce qui ne l'a pas été

Exécuté, sur une copie de travail sous `/tmp/opencode/ret0-check` (worktree non modifié) :

```
$ g++ -std=c++20 -O1 -march=x86-64-v3 -I mirror/runtime/include -I mirror/runtime/src \
      -o np_test np_test.cpp && ./np_test
np: 155 checks, 0 failures            # avant patch : 145 checks, 0 failures

$ g++ -std=c++20 -fsyntax-only -march=x86-64-v3 -I. -I runtime/include -I runtime/src \
      -I runtime/src/hle np.cpp
np.cpp syntax OK                       # rc=0

$ python3 tests/check_stub_success.py
stub success handlers: 13 (budget 13), 2 justified

$ python3 tools/check-hle-guards.py        # sur le np.cpp patché seul
0 unguarded write(s)
$ python3 tools/check-hle-read-guards.py   # idem
0 unguarded read(s)
```

**Non fait, et pourquoi** : aucune compilation de l'arbre complet ni aucun lancement de
jeu. `/var/lock/ps3-machine.lock` est tenu par un autre agent (`mut2-audit: build 17
tests`) et `AGENTS.md` interdit une compilation lourde concurrente. `np.cpp` n'est couvert
que par `-fsyntax-only` ; le lien réel reste à faire par celui qui fusionne.

**Point ouvert, hors périmètre** : si `netctl` gagne un jour une vraie `Env.local_ip`
(`netctl_hle.h:162`), `SignalingGetLocalNetInfo` devra la lire pour ne pas annoncer 0
pendant que `cellNetCtlGetInfo(ETHER_ADDR)` annonce une adresse. Aujourd'hui les deux
disent 0, donc ils sont d'accord.

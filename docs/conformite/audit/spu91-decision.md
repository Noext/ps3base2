# spu91 — decision sur l'ecart 9.1 (canal et commande MFC inconnus)

Date : 2026-12-11. Branche de travail : `spu91-decision` (depuis `hle-conformite`
`1edc9176`), worktree `/tmp/opencode/work/spu91c/tree`. Le worktree
`hle-conformite` n'a pas ete modifie (lectures et `git apply --check` seulement).

Question : `dc9c7195` a remplace le silence par un etat observable et un mode
strict **opt-in** (`PS3BASE_SPU_STRICT_CHANNELS=1`), la ou RPCS3 leve
inconditionnellement. Faut-il garder l'opt-in, rendre le strict par defaut, ou
autre chose ?

**Decision : (a) garder l'opt-in**, et fermer l'ecart par une decision ecrite.
Le raisonnement est en §3 ; la mesure qui le rend non couteux est en §2 ; ses
limites sont en §4.

---

## 1. Ce que fait la reference, ligne par ligne

Tout est lu dans `refs/rpcs3` :

| motif | reference | ce que fait `dc9c7195` |
| --- | --- | --- |
| `WRCH` canal 9 (`MFC_WrMSSyncReq`, `SPUThread.h:64`, evenement `SPU_EVENT_MS`) | aucun `case` dans `set_ch_value` -> `throw_exception("Unknown/illegal channel in WRCH")`, `SPUThread.cpp:6630` | `ChannelFaults::WRCH_MSSYNC`, pas de MSS event, pas de valeur inventee |
| `MFC_Cmd` sans `case` (`process_mfc_cmd`) | `throw_exception("Unknown command ...")`, `SPUThread.cpp:5135` | `CHANNEL_FAULT_MFC_UNKNOWN`, rien n'est mis en file (donc aucun tag arme) |
| `PUTS/PUTBS/PUTFS` 0x28/29/2a, `GETS/GETBS/GETFS` 0x48/49/4a, `SDCRS/SDCRF` 0x8d/0x8f | declares `MFC.h:8,11,34-35` ; pas de `case` -> meme throw `:5135` | idem, motif MFC inconnue |
| `MFC_WrTagUpdate > MFC_TAG_UPDATE_ALL` | `SPUThread.cpp:6446` sort vers le throw `:6630` **avant** d'ecrire `ch_tag_upd`/`ch_tag_stat` | `TagState::write_update` rend `false`, ne touche ni `update` ni `stat` |
| `SPU_WrOutIntrMbox` code hors 0..192 | `throw_exception("SPU_WrOutIntrMbox: unknown data")`, `SPUThread.cpp:6397` | motif `OUTINTR_UNKNOWN` |
| `RCHCNT` canal sans compteur | **ne leve pas** : `spu_log.error(...)` puis `return 0`, `SPUThread.cpp:5555-5556` | motif `RCHCNT_UNKNOWN`, jamais fatal |

Deux faits de plus, qui pesent dans la decision :

- **les variantes S ne sont pas rejetees partout** : le propre chemin RawSPU de
  RPCS3 les execute comme le meme transfert que `PUT`/`GET`
  (`RawSPUThread.cpp:149-172`, `do_dma_transfer`), alors que le chemin SPU
  ordinaire les refuse ;
- **`MFC_WrMSSyncReq`, `SDCRS`, `SDCRF` n'ont de corps nulle part** dans la
  reference : ni `SPUThread.cpp`, ni `RawSPUThread.cpp`.

Le mode strict de `dc9c7195` reproduit exactement les cinq `throw` (RCHCNT
exclu), en halting le fil SPU au meme point.

## 2. Mesure : un des quatre titres emprunte-t-il ces chemins ?

### 2.1 Journaux

Commande, sur tous les journaux de la machine qui touchent le projet :

```
$ cd /root/Dev/ps3 && grep -rn \
    "to unknown channel\|unknown MFC command\|unknown WrOutIntrMbox\|REFUSED channel\|channel refusals" \
    --include="*.log" .
$ echo $?
1
$ find . -name "*.log" | wc -l
233
```

`rc=1` : **aucune** ligne, dans 233 journaux. Les deux familles de messages sont
couvertes : celles de l'ancien code (`unknown WrOutIntrMbox`, `write ... to
unknown channel`, `unknown MFC command`, presentes depuis le fork `68e8812f` du
2026-11-05) et celles du code actuel (`REFUSED ...`, `channel refusals`).

Couverture par titre :

| titre | journaux conserves | resultat |
| --- | --- | --- |
| GoW (`bin/01.12/GOWA.elf`) | **8** : `gowa-runA..G.log`, `gowa-prior-readwrite.log` (34 s a 113 s de run, 0 a 1 561 flips, fils SPURS initialises et executes -- 15 lignes `spu:` par journal, dont un refus DMA a `pc 0x06428`) | aucune des trois lignes, aucun `REFUSED channel`. Les seules lignes `REFUSED` sont `DMA GET REFUSED ... (unmapped)`, motif `note_dma_refusal`, sans rapport |
| RDR | **aucun** journal conserve (les runs passaient par `tools/regress.sh`, qui ecrit `/tmp/regress-*.log` ; aucun n'a survecu) | pas de trace |
| GTA SA | **aucun** journal conserve | pas de trace |
| Minecraft | **aucun** journal conserve | pas de trace |

### 2.2 Les lifts SPU, mesure exacte du canal 9

Les seuls SPU liftes de l'arbre sont GoW (`out/spu`, 170 fichiers) et RDR
(`out-rdr/spu`, 130 fichiers) ; GTA et MC ont un manifeste SPU vide
(`out-gta/spu/spu_registry.cpp` rend 0 bloc) et passent par l'interpreteur.

Le champ canal de `wrch`/`rdch`/`rchcnt` est `RA = (word>>7)&0x7f`
(`runtime/src/spu/ops_impl.h:25,170-171`), et le code lifte passe le mot
d'instruction en litteral -- c'est donc exact, pas une heuristique :

```
$ python3 -   # extrait de /tmp/opencode/work/spu91c/scan_channels.py
out/spu:     4723 operations de canal, sites avec canal == 9 : 0,
             canaux = [0,1,2,8,11,12,13,16..24,27,28,30]
out-rdr/spu: 3318 operations de canal, sites avec canal == 9 : 0,
             canaux = [0,1,2,11,12,16..24,27,28,30]
```

GoW et RDR, dans les blocs que le lift couvre, n'ecrivent jamais le canal 9 et
ne lisent jamais son compteur. `MFC_WrMSSyncReq` n'existe dans aucune image
liftee.

### 2.3 Ce que la mesure ne dit pas (et que je n'ai pas maquille)

- **Les commandes MFC inconnues (0x28... etc.) ne sont pas mesurables
  statiquement** ici : la valeur est dans un registre, et un suivi lineaire du
  registre n'est pas sain des qu'un branchement peut entrer au milieu d'un bloc.
  J'ai ecrit ce suivi (`scan_symbolic.py`, `scan_backward.py`), il rend des
  valeurs < 0x20 qui ne sont pas des commandes MFC : **il est faux, je ne
  l'utilise pas**. Il n'y a donc aucune preuve statique sur ce point ; la
  preuve est le journal GoW (§2.1), qui est empirique et suffisant pour GoW.
- **Aucun run n'a ete lance pour cette fiche.** `loadavg` valait **22,01** au
  moment de la mesure (machine partagee, un autre chantier compilait), et
  `/root/Dev/rdr-port` -- le VFS par defaut de `tools/rdr_run_once.sh` --
  n'existe pas. Lancer un jeu dans ces conditions aurait produit une mesure
  nulle et pris le lock pour rien.
- RDR, GTA et MC restent donc **non mesures a l'execution**. Pour RDR la
  mesure statique du canal 9 est complete sur les blocs liftes ; pour les
  commandes MFC de RDR et pour GTA/MC, il n'y a rien.
- Le scan statique ne couvre **que les blocs du manifeste** (19 703 lignes,
  GoW) : une image SPU chargee dynamiquement hors manifeste passe par
  l'interpreteur et echappe au scan -- elle serait vue a l'execution par le
  journal et le compteur, pas ici. C'est une raison de plus de garder le defaut
  observable.

## 3. Decision, et ce que coute chaque choix

### (a) Garder l'opt-in -- retenu

Ce qui est gagne : une commande que la reference refuse laisse un etat
**nomme** (motif, canal, valeur/commande, tag, pc) et **compte** (le compteur
monte apres le budget de 8 lignes, donc une boucle de retry ne rend pas l'etat
muet), et `PS3BASE_SPU_REFUSAL_DUMP` imprime le tableau a la demande. L'arret de
la reference est a un `export` pres.

Ce que ca coute : si un titre s'appuie sur l'operation, il continue avec un
transfert qui n'a pas eu lieu. C'est reel, c'est nomme dans le journal avec le
pc, et c'est mesurablement **nul** sur les titres dont on a la trace (§2.1).

Pourquoi ce n'est pas « ignorer » : l'ecart reprochait au runtime de logguer et
d'avaler. Ce qui a change n'est pas la valeur de retour, c'est que le refus est
un etat qu'on peut compter, dumper et arreter sur demande. Un `LOG_ERROR` seul
disparait au bout de huit lignes ; un compteur 64 bits ne disparait pas.

Deux raisons de fond, pas seulement « ca marche aujourd'hui » :

1. **Meme regle que `event_unimplemented`**, deja posee dans ce fichier
   (`channel_state.h:97-100`) : `SPUThread.cpp:5406` leve sur un masque
   d'evenement non implemente, nous nommons et continuons. Tuer le fil SPU sur
   une demande qu'on ne sait pas servir eloigne la panne de sa cause -- c'est
   exactement le mode d'echec que la regle « never a fake success » existe pour
   eviter, pas pour provoquer.
2. **La semantique n'est pas dans la reference.** Pour les variantes S, RPCS3
   execute le transfert sur son chemin RawSPU et le refuse sur le chemin SPU
   ordinaire. Rien ne dit lequel des deux est le comportement console pour un
   SPU ordinaire. `MFC_WrMSSyncReq`, `SDCRS`, `SDCRF` n'ont aucun corps. Rendre
   le strict par defaut affirmerait « illegal » la ou la reference execute
   ailleurs, sans preuve -- le genre de layout devine qui a deja coute trois
   sessions a ce projet (AGENTS.md, « Never transcribe a structure ... »).

### (b) Strict par defaut -- refuse

Gagne : la conformite a RPCS3 sans variable d'environnement. Cout : un titre
que la console fait tourner meurt a la premiere instruction, avec un log nomme
mais sans chance de continuer ; et la decision contredirait le seul endroit de
la reference qui implemente ces commandes (`RawSPUThread.cpp:149`). Benefice
mesure sur nos titres : **zero** (aucune trace, §2). Ajouter un risque non
mesure pour un gain nul, contre un precedent documente, n'est pas un arbitrage.

Si un jour un titre bute dessus, le mode strict est la pour le prouver en une
passe, et un vrai correctif (implementer le transfert, ou la semantique
materielle) aura un cas a mesurer au lieu d'une supposition.

### (c) Implementer -- pas maintenant

Pour les variantes S, `RawSPUThread.cpp:149-172` donne la semantique probable
(le meme transfert que `PUT`/`GET`) : c'est un correctif court, mais il n'est
prouve que pour le chemin RawSPU. Pour le canal 9 et `SDCRS/SDCRF`, il n'y a
rien a lire : ce serait inventer. A reprendre le jour ou un titre les emet
(le compteur de `dc9c7195` le dira, avec le pc).

## 4. Ce que cette decision ne pretend pas

- Elle ne dit pas que les quatre titres n'empruntent jamais ces chemins : elle
  dit qu'**aucune trace** ne l'indique, et que GoW (8 runs) et les deux lifts
  SPU (canal 9) sont les seules mesures solides.
- Elle ne ferme pas la capacite manquante : `MFC_WrMSSyncReq`, `SDCRS`,
  `SDCRF` ne sont pas implementes, et le resteront tant qu'on n'a pas leur
  semantique. L'ecart 9.1 est ferme comme **ecart de comportement du defaut**
  (le refus n'est plus muet, l'arret de la reference est disponible), pas comme
  « tout est implemente ».
- Le mode strict n'est pas teste sur un vrai `SpuThread` (il lit `getenv` une
  fois au chargement) : ce qui est teste est la partie qui decide
  (`channel_fault_fatal`, `ChannelFaults`, `TagState::write_update`) et le
  texte du journal.

## 5. Patch livre

Worktree `/tmp/opencode/work/spu91c/tree`, branche `spu91-decision`, commit
`349a4382` (rebase sur `hle-conformite` `e216a20e`) :

```
docs/conformite/01-ecarts.md   | 37 ++++++++++++++++++++++++++++++++++++-
docs/conformite/README-etat.md |  9 ++++++---
```

- `01-ecarts.md` : une entree datee dans l'en-tete, la ligne 9.1 passee a
  « verifie, ferme par decision le 2026-12-11 », et le paragraphe de decision
  sous le tableau du §9 (mesure, ce que fait le defaut, pourquoi le strict reste
  opt-in).
- `README-etat.md` : le compte passe de 62/59/3 a 62/60/2 ouvertes, et 9.1 sort
  de la liste des ouverts.

Fichiers : `/tmp/opencode/work/spu91c/spu91-decision.patch` (124 lignes).
Applique sans conflit sur `hle-conformite` `e216a20e` :

```
$ cd .agents/worktrees/hle-conformite
$ git apply --check --verbose /tmp/opencode/work/spu91c/spu91-decision.patch
Checking patch docs/conformite/01-ecarts.md...
Checking patch docs/conformite/README-etat.md...
```

Verification du test que la decision invoque (aucun changement de code, donc le
test de `dc9c7195` reste la reference) :

```
$ g++ -std=c++20 -O1 -Iruntime/include -Iruntime/src -Iruntime/src/hle \
      tests/spu91_test.cpp -o /tmp/opencode/work/spu91c/spu91_test
$ /tmp/opencode/work/spu91c/spu91_test
76 checks, 0 failures
```

Outils de mesure, tous dans `/tmp/opencode/work/spu91c/` :
`scan_channels.py` (exact, canal 9), `scan_mfc.py` et `scan_symbolic*.py`
(tentatives non concluantes sur les commandes MFC, conservees pour que le
prochain ne les refasse pas).

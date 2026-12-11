# R&C 2 : un chemin rapide pour `rsv::store_range` ne mènerait pas à 30 img/s (analyse, 2026-12-11)

État mesuré : AOT SPU à 4 819 blocs, **19,24 / 19,63 img/s** en mouvement (fenêtres
700–730 / 730–760 s du scénario `ly-@700:320`, sans dumps). Le thread principal PPU
est à 97–100 % d'un cœur ; le profil (chargement) y voit `rsv::store_range` ~10 % et
`libc` ~25 %. Deux leviers compilateur/mode ont été mesurés et rejetés :
`-O3` sur les sources SPU (9,4 img/s contre 17,1 au même endroit) et
`GOWA_SPU_PARK=1` (15,72/18,38 contre 19,24/19,63).

## L'idée examinée

Éviter dans `store_range` (runtime/src/reservation.cpp:275) le verrou de groupe, le
`mark_line` par ligne, le `memcmp` et les stores de version quand aucune réservation
SPU/PPU ne peut observer les lignes écrites, au moyen d'un compteur global de
réservations armées (incrémenté avant le snapshot GETLLAR/lwarx, décrémenté après
consommation/perte). Le protocole proposé est sain : un store rapide qui voit la
séquence changer pendant son `memcpy` versionne rétroactivement ; `commit_if` compare
de toute façon le contenu, donc jamais de faux succès, au pire des PUTLLC en échec
parasites en course d'armement.

## Pourquoi ce n'est pas le bon levier

1. **Le cas rapide serait rare en jeu.** Les noyaux SPURS gardent leur réservation
   armée sur la ligne de taskset pendant l'attente `EV_LR`
   (runtime/src/spu/thread.cpp:557-604), donc `cnt>0` serait quasi permanent dès que
   les SPU travaillent — pas sur le thread principal saturé.
2. **Le gain est borné.** Même en supprimant 100 % de `store_range` du thread
   principal (~10 % de son temps), on gagne au mieux ~5–10 % de fps, pas les ~1,5×
   qui manquent pour 30 img/s.

## Décision

Ne pas implémenter le compteur global pour l'instant. Si la piste est reprise :
instrumenter d'abord, derrière un env, le taux d'appels `cnt==0` en jeu (10 s de
fenêtre) ; n'implémenter que si ce taux dépasse ~50 %, et valider par
`reservation_line`, `host_write_invalidation`, `GOWA_RSV_STRICT=1` et l'égalité des
compteurs `getllar`/`putllc fail` sous `GOWA_SPU_JOBS=1`.

Le mur restant est le code généré lui-même (PPU ~49 ms/frame et 4 SPU ~51 ms/frame,
soit ~1,5× la console sur les deux étages), pas la comptabilité de réservation.

## Mesure de la sonde `GOWA_RSV_PROF` (2026-12-11, thread principal en jeu)

Sonde du commit `4f23499f` (corrigée `673f94c8` : `__rdtsc` direct pour que les
tests lient), run sur le niveau, fenêtre 240–330 s, thread `main_thread`
(tid 19413) : store moyen **6,13 octets**, 1,00 ligne, 1 groupe.

Chaque étage est encadré par une paire de `__rdtsc` ; la sonde coûte ~18 paires
par appel (~25 cycles chacune), donc un plancher d'environ 25 cy s'ajoute à
chaque étage et ~450 cy au total. Brut → corrigé (soustraction de 25) :

| étage | brut cy/appel | corrigé | lecture |
|---|---|---|---|
| lock | 60,0 | ~35 | verrou de groupe, le plus gros poste |
| memcmp | 43,3 | ~18 | comparaison par ligne |
| mark | 26,9 | ~2 | bump de version |
| ver | 31,0 | ~6 | store de version |
| memcpy | 26,9 | ~2 | copie réelle (6 o) |
| unlock | 26,2 | ~1 | |
| notify | 26,3 | ~1 | `sleepers()` faux |
| cw | 24,4 | ~0 | correctif inline déjà en place |
| **total** | **547,9** | **~97** | dont ~35 lock + ~18 memcmp |

Le chemin rapide (aucune réservation armée sur la page) supprimerait lock, mark,
ver et memcmp : **~60 % du coût réel de `store_range`**. Avec `store_range` à
~15,5 % des échantillons du thread principal, le plafond est ~+10 % de fps ;
si l'on compte aussi la libc appelée depuis lui (~11 %, dont memcpy incompressible),
le plafond reste ~+10–15 %. Ce n'est pas 30 img/s, mais c'est le plus gros poste
isolé mesuré jusqu'ici.

Réserve : la sonde ne dit pas quelle fraction des stores trouve sa page sans
réservation. Les noyaux SPURS gardent des réservations armées sur leurs lignes de
travail ; si ces lignes partagent une page 64 Kio avec les données écrites par le
PPU, le chemin rapide ne s'appliquera presque jamais. Il faut donc mesurer ce
taux avant d'implémenter, et fermer la course « commit pendant le memcpy »
identifiée par l'étude RPCS3 (marqueur de store en vol vérifié dans `commit_if`).

## Handshake proposé (2026-12-11, revue RPCS3 + conception)

Protocole Dekker par page 4 Kio hashée (2^15 buckets, collision = faux-lent) :
`armed[page]` (réservations) et `inflight[page]` (memcpy rapide en vol), tout en
seq_cst. Un store rapide publie `inflight++` avant de relire `armed` ; un snapshot
(GETLLAR/lwarx) arme `armed++` avant de lire la version ; `commit_if` tient le
verrou de groupe, marque la version (`&64`), puis attend `inflight==0`. Toute
combinaison seq_cst donne soit un store qui avorte (bump), soit un commit qui
attend puis échoue sur le contenu : aucun commit réussi ne peut être écrasé.

Sites à instrumenter : `rsv::snapshot` (donc PPU `reserve()`, SPU GETLLAR lent,
jobsys `mfc.h`/`edge_exec.cpp`/`core.cpp update_line`), `commit_if` pour le
désarmement, et les clears de `raddr` (stwcx en échec, lost SPU, reset_regs).
Les lectures simples (LineReader RSX, polls edge) passent par un
`snapshot_plain` non armant.

Coût : 2 RMW + 2 fences par page touchée, contre un CAS de verrou, un memcmp et
des stores de version ; à mesurer, surtout sur des rafales de petits stores.

**Prérequis non négociables** : (1) audit exhaustif des appelants de `snapshot` ;
(2) test de stress concurrent store/commit, car `reservation_line` et
`host_write_invalidation` sont séquentiels. Sans ces deux points, le patch reste
trop risqué.

Plafond mesuré : ~+10 à +17 % de fps **si le PPU est le chemin critique** ; si
l'étage SPU l'est (4 × ~51 ms/frame), ce chemin ne déplace pas la mesure.

## État au 2026-12-11 : conception prête, merge suspendu

Le patch fusionné (`/tmp/opencode/store_fastpath_merged.patch`, trylock par page,
`s napshot_plain`, désarmements) n'est **pas mergé**. La revue croisée a établi :

1. **Trou du protocole** : dans `snapshot`, le recheck `inflight` *après* le memcpy
   peut manquer un store qui a passé son recheck `armed` avant l'armement. Correction
   minimale : après `armed++`, fence seq_cst, puis attendre `inflight==0` **avant**
   de lire la version et de copier.
2. **Ordre de `commit_if`** : revérifier version **et** memcmp *après* le drain
   `inflight==0`, pas avant.
3. **Pas de deadlock** : un store rapide avorté doit décrémenter `inflight` *avant*
   de prendre le verrou de groupe.
4. **Test de stress insuffisant** : `reservation_race` passe sur le chemin lent
   (11 contrôles, 1,1 s) mais a des faux négatifs (I2 tolère `seq<=floor`,
   fenêtres de course non prouvées, oracle relit hors verrou). Il faut : compteurs
   d'overlap assertés, stores multi-pages, plusieurs réservataires, réécriture à
   l'identique, et les vrais sites PPU `reserve()`/`stwcx` partiel.

Tant que ces quatre points ne sont pas faits, le chemin rapide reste hors du
build par défaut. Plafond rappelé : ~+10 à +17 % de fps (≈21–22), pas 30.

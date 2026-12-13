# ARMES-NUIT — 3 armes, 3 runs par bras, ABAB

**But.** Passer d'un soir de mesures à trois questions décisives, avec de quoi
trancher malgré le bruit. Un run seul ne prouve rien : p50 varie de 39,0 à
46,2 ms et ≥50/min de 34 à 226 sur un **même build** (`NOISE-BAND`). 3
runs/bras donnent un **signe** (≥3 ms) ; 9–16/bras pour trancher 3 ms.

**Règle de lecture.** Base et variante dans le **même créneau**, 180 dernières
secondes, `scripts/xbox-verdict.py`, OSD de fin de run. Jamais de comparaison
de niveaux entre créneaux : la base a déjà dérivé de ≥60 11 → 29,3/min dans la
journée.

## Builds disponibles (ids exacts)

| id | composition | md5 | état |
|---|---|---|---|
| `gta-76ae94483762-e3b0c4` | vanilla `76ae9448` | `340b677f…` | mesuré : 41,4 / 78,0 / 29,3 |
| `gta-f8838a4ea608-e3b0c4` | `76ae9448` + `audiofast` + `audiofast2` (avance 21,3 ms, son on) | `1bfd6f679da28f9003df19f06beb10b4` | staged 22:39, préflight OK, **aucun run** |
| `gta-ef06a5dd16b0-e3b0c4` | audio-off + `hostprio` + `-O3` (plafond) | `348436d15d394081aba055c716f8306d` | staged, **aucun run**, jamais livrable |
| `gta-16b490c33a55-e3b0c4` | `audiofast` + `-O3` (`audioopt`) | `f25dc42c3eb6db79ae004f7fc4e923fd` | staged, **aucun run** |
| `stackop-2600` | `-O3` + GPR en locaux | — | prête non soumise ; build-id à relire |
| `ppuprof-1903` | mesure top 30 (1 ms, inerte si `PS3BASE_PPUPROF=0`) | — | prête |
| `fphost` | sonde thread hôte (30–82 ms hors draw/present/fence/sommeil) | — | prête |

`audiofast` seul (`047ee618`) n'est **pas** une arme : son avance de 64 ms est
le défaut que `audiofast2` corrige. On n'arme que `audiofast2`.

## Les trois armes

| arme | A (contrôle) | B | ce que B doit prouver | critère |
|---|---|---|---|---|
| **1. Livraison** | vanilla `76ae94483762` | `audiofast2` `f8838a4ea608` | le seul candidat **livrable** (son on, 21,3 ms d'avance au lieu de 64, 47 écritures/s) ; effet réel du groupage audio | p50 non dégradé (≤41,4 dans le bruit) **et** ≥60 ≤7/min ; journal `lat_ms 10–25`, `drops=0` ; md5 du dump identique `GOWA_AUDIOFAST=1/0` |
| **2. Borne** | vanilla `76ae94483762` | plafond `ef06a5dd16b0` | la **borne basse pessimiste** de la plateforme : audio off + `-O3` + priorité | p50 ≤39, <5 ≥50/min, 0 ≥60 sur les 3 B. Réussi ⇒ cible atteignable, l'écart est audio/instruction. Échec ⇒ **ne prouve pas** l'impossibilité (`hostprio` coûte +5,7 ms) : construire audio-off + `-O3` **sans** priorité avant de conclure |
| **3. Instruction** | `audioopt` `16b490c33a55` | `stackop-2600` | l'**additivité** GPR au-dessus de `-O3` (`ppureg2` seul atteint déjà `opt3b`) | Δp50 ≤ −1,5 ms sans dégrader les pics ⇒ garder ; sinon **axe instruction clos** |

**Piège de l'arme 3.** A contient `audiofast`, B non : le Δ est `GPR −
audiofast`, pas GPR seul. Ne conclure que sur un Δ ≥3 ms, ou — mieux —
reconstruire `stackop` sur l'arbre `audiofast2` + `-O3` pour que les deux bras
partagent le même audio. `audioopt` n'a jamais été mesuré : son A sert aussi de
première mesure `audiofast + -O3`.

## Ordre, et ce qui peut annuler la suite

0. **`ppuprof-1903`, 1 run, hors armes** — nomme le top 30 et confirme que
   l'enregistrement des draws pèse bien 24–30 µs × ~1 100 ≈ 26–33 ms. Aucune
   conclusion de cadence (échantillonneur 1 ms) ; inerte si désarmé.
1. **Arme 1 — livraison.** `audiofast2` est staged : c'est le seul résultat qui
   change une décision produit. Si p50 se dégrade ou ≥60 >7, l'audio groupé est
   rejeté et il ne reste que le plafond / les draws.
2. **Arme 2 — borne.** Go/no-go sur l'objectif. Si le plafond ne descend pas,
   aucune pile fidèle ne le fera ; on arrête de promettre le jalon.
3. **Arme 3 — instruction.** Seulement si l'arme 1 ou 2 laisse ≤4 ms à gagner.
   Sinon elle ne peut pas combler 9–15 ms : l'axe est clos sans run.
4. **`fphost` (arme 4 conditionnelle, 3 paires)** — après l'arme 2, si la voie
   « draws / architecture » est choisie : localiser les 30–82 ms hors
   draw/present/fence/sommeil. Critère : la sonde **n'ajoute pas** de pics
   (p50 dans le bruit, ≥60 ≤ base).

**Coût.** 18 runs (3 armes × 6) + 1 mesure, ≈2 nuits à ~1 h/run, jamais plus de
3 en file. L'ordre ci-dessus permet de s'arrêter après 6 runs sans dette.

## Réplication par commit vide (`docs/perf/REPLICATION.md`)

Un build-id = un run ; la clé est `<game>:<build_id>`, définitivement prise
après déploiement. Pour 3 runs par bras, il faut **3 build-ids distincts par
bras**, produits par des commits vides — même arbre, sha neuf :

```sh
git switch --detach <sha-source>
git commit --allow-empty -m "replica L1-A1: same tree"   # arbre identique
git bundle create - HEAD ^<base> | curl -T - '<inbox>/l1a1.bundle'
# atelier : /w/build-variant.sh <sha> --label repl-l1-a1
```

Preuve : build-id compilé (`runtime/src/build_id.cpp`, en `.rdata`) ; `.text`
même md5 (`objcopy --dump-section .text=/dev/stdout | md5sum`) ; `cmp -l` du
fichier entier ≈18 octets (timestamps/checksum PE, 12 d'id). Labels interdits
dans l'id ; renommer une DLL donne `BUILD_ID_MISMATCH`.

Ordre par arme : **A1 B1 B2 A2 A3 B3**. Bornes basses : 0/3 ⇒ ≤0,33/min,
0/6 ⇒ 0,17, 0/10 ⇒ 0,10. Un build-id consommé ne se resoumet pas.

**Limite honnête.** 3 runs ne **certifient** pas <5 ≥50/min avec une dispersion
de 34 à 226/min : ils donnent le sens et une borne. La certification du critère
demande 6–10 runs propres par bras, dans un seul créneau.

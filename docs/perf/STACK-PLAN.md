# STACK-PLAN — empiler les leviers validés, un par étape

Prérequis non négociable : un levier n’entre dans la pile que s’il a été
**individuellement validé** en A/B apparié contre `A = c36ba73b`
(= `76ae9448`), équité comparable (draws/flip ≤ 10 %, A1/A2 ≤ 2 %) et
Δfps B−A > seuil A/A de la session 0 (`EXEC-PLAN.md`). La pile se construit
par commits cumulés, un levier par commit, chacun avec son kill-switch ;
le pré-vol posix (`PREFLIGHT-ABI.md`) reste bloquant à chaque étape.

## 1. État actuel : aucun levier prouvé

| Levier | Statut |
|---|---|
| `pollless` | **indécis** — le +6,64 % historique était non comparable (1291 vs 1088 draws/flip) ; confirmation S2 en fair A/B requise |
| `chunk800` (et `chunk1600`/`chunk0` prédits ≤) | **rejeté** (−4 %) |
| `interleave`/`vtxoffload` | **rejeté provisoire** (rejet seulement si la session 0 invalide les BA) |
| `vtxcache2` | **neutre** |
| `flipdecouple` | **rejeté** (−15,6 %) |

Tant que S1–S6 de `EXEC-PLAN.md` n’ont pas produit un vainqueur, ce plan
ne décrit que la procédure — aucun empilement n’est autorisé.

## 2. Ordre d’empilement proposé (si validation individuelle)

Chaque étape est prouvée **contre la pile précédente** (A = pile_{n−1},
B = pile_{n−1} + levier_n seul). L’additivité se juge en ms/img
(`record`, médianes), pas en fps (non linéaire) : Δrecord_stack doit
retrouver ≈ Δrecord_solo (tolérance : bande A/A) ; < 50 % du solo =
recouvrement (double compte suspect), > 150 % = synergie à expliquer.

| # | Étape | Ajout | Preuve d’additivité attendue | Risque d’interaction |
|---|---|---|---|---|
| 1 | `pollless` (`9487ca86`) | supprime les polls wgpu par draw ; gardes chunk/trame/readback | record ↓, draw médian ↓ ≈ Δ solo, 0 deadlock/fence | **vs `submitbatch2`** : les frontières de poll deviennent les frontières de batch (~~`statememo`~~ écarté inopérant, cf. `STATEMEMO-DEAD.md`) |
| 2 | ~~`statememo`~~ **écarté (inopérant)** | mémo bind group + VB/IB — offsets du ring strictement croissants par draw ⇒ `saved=0` par construction ; « poste 16,5 ms/img » = total du `record` base76 mal attribué (cf. `STATEMEMO-DEAD.md`) | — (pas de preuve d'additivité possible) | ne pas construire ; étape sautée dans la pile |
| 3 | `clearless` | clear différé/sauté (gain borné ≤ 0,5 ms/img) | `cl_deferred`/`cl_skipped` > 0, record ↓ du même ordre | faible ; risque correctness (clear sauté à tort) sur captures t0/t30/t60 |
| 4 | `submitbatch2` | 1 `QueueSubmit(N)`/trame, `stageu_flush`/`ring_note_submit` différés | submits/trame ↓, `submit_span` ↓ ≈ Δ solo, submit médian **non** dégradé | **submits vs chunks** : regrouper retarde les flushs intermédiaires — profil à surveiller = celui du rejet `chunk800` (submit médian ↑, histo ≥ 50 ms ↑) |

`pollless` d’abord : c’est le levier de synchronisation, il redéfinit les
frontières que les étapes suivantes consomment ; l’installer après le
batch masquerait ses effets. `submitbatch2` en dernier : il dépend de la
structure de chunks stabilisée par les étapes 1–3 et concentre le risque
d’interaction en une seule mesure.

## 3. Protocole (par étape)

- **A** = pile précédente validée (étape 0 : `c36ba73b`, source
  `smb:_candidates/gta/…`, md5 relu avant chaque manche) ; **B** = A + un
  levier seul. Fenêtre `ly-` +5,20 s → +62,20 s, `FAIR_VPAD_FILE` figé,
  purges avant chaque manche.
- `--order ABBA` (A1 B1 B2 A2 : 2 sessions par bras), `--require-aa`
  (seuil `aa-noise.json` frais), `--match-draws`, `--dry-run` d’abord.
- `frames.bin`/`frametimeline.csv` seulement si B est une build sonde
  (ex. `pollless-probe-2009`, sentinelle `sessionframes` pré-déposée) ;
  sinon compteurs des logs (`ps3base.log`).
- Dossier `fair-session-<tag>` archivé (`mv`) avant l’étape suivante ;
  restauration `c36ba73b` prouvée par md5 après chaque manche (trap
  EXIT ; exit 3 = alarme, restaurer à la main, ne pas relancer).
- **Critère d’arrêt** : Δfps ≤ seuil A/A, ou record/histo ≥ 50 ms dégradé
  au-delà du bruit A/A, ou compteur inopérant (`saved = 0`,
  `cl_skipped = 0`…), ou DEVICE LOST/crash/diff visuel ⇒ l’étape est
  rejetée, la pile **reste à l’étape précédente** (rollback du commit),
  et le levier suivant est testé sur cette base. Jamais de « on verra à
  l’empilement » : un levier non prouvé isolément ne monte pas.

## 4. Incompatibles et doublons (ne jamais empiler)

- **`chunk0` + `submitbatch2`** : `chunk0` supprime les frontières de
  chunk que le batch collecte — batch vide ou double chemin de submit.
- **`sublock` + `pollonce`** : `sublock` fige la présentation à 2 vb,
  `pollonce` retire le poll de fin de chunk — même frontière de
  synchronisation manipulée deux fois (stall/deadlock probables) ;
  `sublock` reste de toute façon reportée (latence ajoutée ≤ 16,7 ms,
  aucun travail en moins).
- **`pollless` + `pollonce`** : `pollonce` = pollless + delta ; tester le
  delta seul (S6), ne pas empiler les deux.
- **`chunk800`/`chunk1600`/`chunkbudget`** : un seul levier de taille de
  chunk à la fois ; `chunk800` est rejeté.
- **`statememo` vs `texmemo2`** : **écarté (inopérant)** — `statememo` ne peut
  rien partager entre draws consécutifs (offsets du ring croissants,
  cf. `STATEMEMO-DEAD.md`) ; seul `texmemo2` reste candidat sur le bind.
- **Doublons** : `vtxoffload-1916` = `interleave-1720` ; `pollless-2120`
  remplace `pollless-1927` (même `9487ca86`) ; `asyncpipe-1931` =
  `asyncpipe-posix-2043`.
- **Hors architecture `76ae9448`** (non livrables, ne pas empiler) :
  `submitbatch` v1, `guard`/`guardless`, `passes`, `crossflush`,
  `encoderreuse`, `flushless` (cf. `EXEC-PLAN.md`).

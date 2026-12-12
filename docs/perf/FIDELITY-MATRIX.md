# FIDELITY-MATRIX — risque pixel et preuve exigée par candidate

Règle : aucun Δfps ne vaut adoption si les pixels divergent. Classe **a** :
aucun impact attendu, verdict fps direct, captures archivées par la session
suffisant ; toute diff nouvelle reclasserait en b+ et bloquerait l'adoption.
Classe **b** : preuve concomitante à la session, adoption seulement si elle
passe. Classes **c/d** : preuve pixel **avant** le verdict fps — en cas
d'échec le Δfps est ignoré et la session ne vaut pas adoption, quelle que
soit sa valeur.

Sessions (`EXEC-PLAN.md`) : S0 A/A calibre le bruit fps **et** celui des
captures témoins. S1 `statememo` et S3 `clearless` (b) se jugent en session
avec P1. S2 `pollless`, S4 `chunkbudget`, S6 `pollonce` (a) : verdict fps,
P0. S5 `texbatch` (c) : P2 évalué avant de lire le fps. `texmemo2`,
`submitbatch2`, `sublock` non disponibles : aucune session tant que la
preuve n'est pas produite. Empilement (`STACK-PLAN.md`) : chaque étape
rejoue la preuve de sa classe contre la pile précédente.

Preuves : **P0** captures t0/t30/t60 routine. **P1** captures A/B via
`xbox-capture-diff.py`, 0 px différent hors bruit témoin S0 (kill-switch
off si disponible). **P2** P1 + readback scène figée bit-identique + PPM
(hash et histogramme) identiques. **P3** P2 répété sur ≥3 instants,
tolérance zéro.

| Candidate | Classe | Session | Risque pixel | Preuve | Rejet si |
|---|---|---|---|---|---|
| `pollless-2120` | a | S2 | polls supprimés, ordre inchangé | P0 | deadlock/fence, DEVICE LOST, Δfps ≤ seuil |
| `pollonce-2110` | a | S6 si S2 ok | idem, frontière fin de chunk | P0 | stall rings/fences |
| `chunkbudget-2056` | a | S4 | frontières de flush déplacées, ordre préservé en théorie | P0 + draws/flip comparables | submit médian ↑ ou histo ≥50 ms ≥ A (rejet perf) |
| `fifoaffinity-1918` | a | hors file | affinité CPU seule | P0, smoke pré-vol | crash/`unversioned` |
| `ppuprio-posix-2041` | a | hors file | priorité PPU seule | P0, smoke pré-vol | crash/`unversioned` |
| `procprio-2117` | a | hors file | priorité process seule | P0 + pré-vol amendé | crash/pré-vol refusé |
| `putspin-2015` | a | hors file | attente active seule | P0 | starvation/deadlock |
| `pollless-probe-2009` | a | confirmation S2 | sonde seule | P0 + `frames.bin` | `unversioned` = invalide |
| `statememo-2023` | b | S1 | bind/VB/IB réutilisé : mauvaise ressource si invalidation manquante | P1 en session, avant adoption (`PS3BASE_STATE_MEMO=0` en contre-épreuve) | diff ≠ 0, ou `saved = 0` |
| `clearless-2011` | b | S3 | clear sauté à tort : résidu de l'image précédente | P1 en session (`PS3BASE_CLEARLESS=0`) | diff ≠ 0, ou `cl_skipped = 0` |
| `texbatch-2050` | c | S5 | upload différé : texture stale/noire, mipmap partielle | **P2 avant verdict fps** (captures début de marche) | P2 échoue, ou texture stale |
| `texmemo2` | c | conditionnelle, nd | mauvaise texture liée (bind mémoïsé) | P2 avant toute session | tout écart |
| `texthreads-1919` | c | hors file | uploads parallèles : ordre/complétude | P2 avant A/B | tout écart |
| `asyncpipe-posix-2043` | c | hors file | texture pas prête au draw (pipe async) | P2 avant A/B | tout écart, `unversioned` |
| `unifone` | c | non planifiée | valeur d'un draw appliquée au suivant (uniformes unifiés) | P2 avant A/B | tout écart |
| `vslots2` | c | non planifiée | réemploi de slots vertex : mauvais VB/offset | P2 avant A/B | tout écart |
| `ringbatch` | c | non planifiée | submits regroupés : ordre/flush décalés dans le ring | P2 avant A/B | tout écart, DEVICE LOST |
| `submitbatch2` | c* | conditionnelle, nd | 1 submit/trame : ordre de rendu faux possible | P2 avant toute session | tout écart (*classé c par prudence) |
| `interleave-1720` = `vtxoffload-1916` | d | rejeté provisoire (doublon, une seule mesure) | entrelacement vertex : attributs ou ordre mélangés | P3 avant tout retest | tout écart ; retest seulement si S0 invalide les BA |
| `sublock` | d | reportée, nd | présentation verrouillée 2 vb : trame ≠ rendu avant flip | P3 avant requalification | tout écart ou latence ; incompatible `pollonce` |
| `earlypresent` | d | non planifiée | présentée avant fin de rendu : image partielle | P3 (readback complet avant présent) | tout écart |

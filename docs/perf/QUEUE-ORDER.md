# Ordre de la file Xbox — analyse chiffrée (12/12, aucun run)

Référence `c36ba73b` (XBOX-FRAME-BUDGET) : médiane **39,8 ms** (2,38 vb),
draw 22,0 ms (`record` 15,5 ; tex+ubo 3,8 dont bind 3,2 ; vertices 1,8),
attente 17,8 ms ; **2,8 % ≥50 ms**. Objectif : médiane −6,4 ms et 0 ≥50 ms.
Conversion %≤33,4 : ~+2–3 pts par ms de médiane gagnée (calibration
NEXT-LEVER : −2 ms ⇒ 84 %→88–90 %). Déjà tranchés : `vtxcache2` neutre,
`flipdecouple` rejeté (−15,6 % fps), `bindlayout` rejeté, `chunk800`
**rejeté** (record ↓ mais 3 vb 13 %→57 %).

## Par candidate

| candidate | poste visé | gain médian estimé | %≤33,4 | ≥50 ms | risque | coût |
|---|---|---|---|---|---|---|
| `precreate-probe-2021` | créations pipeline en jeu (famille 1) | −0,5…−1 ms | +3…6 pts | 48→~30 ; les ≥100 ms disparaissent (5/5 corrélés `shader dumped`) | faible : repli on-demand conservé | 1 session, **2 boots** (plan+mots persistés au 1er) |
| `statememo` | `record` : bind group + VB/IB (pipeline/blend déjà mémoisés en base) | −0,2…−1 ms | +1…3 pts | inchangé | moyen : invalidation ⇒ draws faux ; compteurs saved/emitted tranchent en session | 1 |
| `pollless-1927` | `record` : polls du chemin **création** (pas par draw en régime) | −0…−0,5 ms ; plus en rafale de début | +0…2 pts | famille 1 ↓ si poll cher en rafale | faible : polls de frontière gardés | 1 |
| `putspin` | attente FIFO (réveil yield/sleep) | 0…−2 ms (les ~12 ms revendiqués ne sont pas corroborés en fenêtres calmes) | +0…5 pts | inchangé : spin 75 µs ≠ trous de 40–64 ms | faible-moyen : 1 cœur brûlé en attente | 1 |
| `interleave-1720` | `vertices` 1,77 ms (cache décodage, hit = memcpy) | −0,5…−1,2 ms si hits élevés | +1…3 pts | inchangé | moyen : autre cache vertex a coûté +1,9 ms (vtxcache2/base76) | 1 |
| `fifoaffinity-1918` | trous attente si préemption (famine non prouvée, CPU-FAMINE) | ~0 médiane | +0…2 pts | attente ↓ si famine réelle | moyen : contention si masque étroit | 1 |
| `asyncpipe-1931` | famille 1, clés jamais vues | ~0 | +0…2 pts |→ ~0 même sans plan | moyen-élevé : repli visuel faux / draws sautés | 1 — **conditionnel** |
| `vtxoffload-1916` | `vertices` (décodage // pool) | −0,5…−1 ms | +1…3 pts | inchangé | moyen : contention pool textures | 1 — doublon `interleave` |
| `ppuprio-posix` (`e458dfb0`) | production guest | 0…−1 ms | +0…2 pts | attente ↓ si producteur-bound | moyen : famine audio/fond | 1 — reporté |
| `texbatch` (branche `5269b0a1`) | tex+ubo 3,8 ms (envois `QueueWriteTexture`) | −0…−0,3 ms | ~0 | inchangé (uploads nuls aux spikes) | faible-moyen : stale si un flush manque ; copie d'octets ajoutée | 1 + DLL NAS non vérifiée |
| `texthreads-1919` | décodage textures | ≈0 : hypothèse réfutée (submit+sync couplés, tex 0,2 ms aux spikes) | 0 | inchangé | contention 8 threads / 8 cœurs ⇒ régression possible | — **ne pas tester** |
| `chunk0` | flushs de submit | négatif prédit (courbe : 0 désastreux, 400 ≈ optimum, 800 rejeté) | − | ↑ | dégradation quasi certaine | — **ne pas tester** |

Somme optimiste des gains médians des 6 premières sessions ≈ −2,7 ms :
**aucun candidat seul n'atteint les −6,4 ms requis** ; l'objectif suppose
empilement + un levier `record` suivant (submitbatch / non-draw FIFO 5,7 ms).

## Les 6 prochaines sessions

1. **precreate-probe-2021** — seul levier sur les pics ≥100 ms ; rejeté (plan non persisté) ⇒ `asyncpipe-1931` prend cette place.
2. **statememo** — seul attaquant direct de `record` restant ; neutre ⇒ S3 tranche définitivement la question `record`.
3. **pollless-1927** — ferme le volet polls à risque minimal ; complète S1 (créations au load moins chères).
4. **putspin** — compteurs hits : si ~0, l'attente n'est pas du réveil et on cesse de la chercher là.
5. **interleave-1720** — gain plafonné à 1,77 ms mais propre et mesurable (`hits` loggés).
6. **fifoaffinity-1918** — test décisif de famine si des trous attente persistent après S1–S5.

## À ne pas tester / reportés

- `chunk0` : courbe déjà caractérisée, gain prédit négatif — session sans hypothèse de gain.
- `texthreads-1919` : réfuté par TEXTURE-DECODE-WAIT ; risque de régression pur.
- `vtxoffload-1916` : même poste `vertices` qu'`interleave` ; ne tester que si S5 échoue pour une raison autre que le cache.
- `asyncpipe-1931` : doublon fonctionnel de S1 ; seulement si S1 rejetée.
- `ppuprio-posix`, `texbatch` : gain ≤1 ms non décisif, recoupe S4/S6 ; ne tester que sur signature confirmée (famine / uploads en rafale).
- `precreate-1711d` (sans sonde) : remplacée par `precreate-probe-2021`.

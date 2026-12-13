# NOPACE-RESULT — `nopace` rejeté : la grille n'est pas la cause

Session 03:02–03:08. A=`frames-hist-2332` (n=1445), B=`nopace-hist-0124` (n=1302). B confirme `nopace: presents=… waits=0` : le pacing a bien été supprimé.

| Bras | 2 vb | 3 vb | ≥3 vb | ≥4 vb |
|---|---:|---:|---:|---:|
| A | 75,8 % | 22,6 % | **24,2 %** [22,1 ; 26,5] | **1,7 %** |
| B | 38,7 % | 58,8 % | **61,3 %** [58,6 ; 63,9] | **2,5 %** |

Δ≥3 vb **+37,1 pts**, IC95 Newcombe [33,6 ; 40,4], z=19,7 : dégradation nette. Sans grille, les images glissent de 2 vb vers 3 vb au lieu de disparaître des ≥4 vb. **La grille n'est pas la cause** : elle aligne les trames sur 2 vb ; la supprimer dégrade. `nopace` **rejeté**, clos. La famille précision d'attente est disculpée (grille déjà précise <1 ms) ; restent côté attente, non testés, `presentmode` (swapchain) et `fifoprio` (réveil). Priorité : corps du `draw`/`record`.

**Réserves.** Source vb estimée (`round(gap/16,6667)`, ni GVBS1 ni `framebudget` dans ces builds) : 26 % d'images mal classées vs le tick exact, biais identique sur les deux bras. Régime anormalement bon de A dans cette session (24,2 % ≥3 vb contre 56,0 % dans la référence) : les niveaux absolus ne se comparent pas entre sessions, le Δ intra-session décide.

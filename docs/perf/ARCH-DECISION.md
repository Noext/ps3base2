# ARCH-DECISION — question pour Maxime

## Constat

À image identique, les leviers connus valent **4,7–8,2 ms au mieux**. Il en faut **9–16** pour le jalon (≤5 % d'images ≥3 vb) et **35–50** pour l'objectif (≈0). Rien de ce qui reste ne comble l'écart seul.

## Options

- **(a) Retrait de draws visibles** (`smallcull`/LOD, −10 à −30 % de draws) : gain ~3–10 ms ; risque, écart visuel/pop-in ; délai 1–3 sem. ; **irréversible visuel** : livré, il se voit.
- **(b) Architecture** : record à 1 image de retard (7–17 ms), encodage multithread (2–5 ms net) ; risque, latence/races ; délai 3–8 sem. ; **irréversible en complexité**, pas visuellement.
- **(c) Réviser la cible** (ex. 0 image ≥50 ms, sans 100 % ≤33,4 ms) : gain 0 ms, jalon atteignable ; risque, objectif affaibli ; délai immédiat ; **irréversible produit**.

## Recommandation

**(b) encodage multithread en principal, prototype (a) borné non livré, (c) en filet.** À ta place : aucun retrait de draws livré sans ton feu vert visuel explicite.

## Questions fermées

1. Autorises-tu le prototype (a) borné, non livré, captures avant/après à valider ? **Oui / Non**
2. Autorises-tu (b) encodage multithread en voie principale, record différé en réserve ? **Oui / Non**
3. Si (a)+(b) restent insuffisants, acceptes-tu la cible révisée « 0 image ≥50 ms » ? **Oui / Non**

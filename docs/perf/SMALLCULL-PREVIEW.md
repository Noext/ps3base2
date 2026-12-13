# SMALLCULL-PREVIEW — planche ON/OFF `smallcull16-0745` (aucun run ici)

Montrer à Maxime ce que le seuil 16 retire, avant accord. Campagne scriptée (`SMALLCULL-CAMPAIGN.md`) : même DLL `8c24f8ad…`, même seed/trajet, 200 captures par manche (0,2 s) — ON (`smallcull_on` présent, `threshold=16`) contre OFF (sentinelle absente), appariées **par index** `img-0001`…`img-0200`. Verdict attendu : `divergent`, par construction.

## Outils

- `xbox-pixel-proof.py --pairs <ON> <OFF> --min 200` : égalité stricte ; `divergent` attendu, `preuve OK` suspecte (levier inerte).
- `xbox-capture-diff.py` (`xbox-proof/scripts/`) : % de pixels différents (canal > 8) et blocs 16×16 divergents par paire — métrique de tri.

## Sélection (ni exagération, ni minimisation)

Trier les 200 paires par % de pixels différents. Planche de **8–12 paires** : 6–8 au plus fort écart, 2–4 à écart nul, 1–2 médianes. Jamais le seul pire cas.

## À écrire (court, aucun run)

`scripts/xbox-smallcull-preview.py <ON> <OFF> --out planche.png` : `--json` de `capture-diff`, paires côte à côte (OFF | ON) réduites (~640 px), blocs divergents entourés en rouge, légende `img-NNNN — X %`. PNG unique.

## Gain honnête

≈20 % de draws, ≈1,9 ms de gap, ≈8 pts de `≥3 vb`. Le jalon `≥3 vb ≤ 5 %` reste hors d'atteinte même avec ça : levier partiel, payé en pixels.

# MIRROR-LITE-SESSION — levier mirror-lite (16,55 → 8,4 µs/draw, ~82 % du `record`)

Build déposé, aucun run. Levier (`perf/mirror-lite-hist` @`bdc566d7`, B = `mirror-lite-hist-0452` NAS md5 `e9844786…`/63610368) : banc 16,55 → 8,4 µs/draw, soit −8,15 µs/draw ≈ **−7,7 à −8,5 ms/image**.

## Commande de session

A = `frames-hist-2332` (`fbb1c43f…`/63591936), B = `mirror-lite-hist-0452` (`e9844786…`/63610368), `--probe frames-hist`, `--order ABBA` si `BUDGET=960`, sinon `BA` :

```sh
cd /root/Dev/ps3/xbox-proof && A_SRC='smb:_candidates/gta/frames-hist-2332.dll' A_MD5=fbb1c43f067fded4ce823aa051a0584a A_SIZE=63591936 EXPECT_A_ID=frames-hist-2332 B_MD5=e9844786ee6b70f277859a64b62103d0 B_SIZE=63610368 EXPECT_B_ID=mirror-lite-hist-0452 WALK_SCHED='ly-@0.20:25' BUDGET=960 ./scripts/xbox-fair-ab-session.sh --probe frames-hist --order ABBA 'smb:_candidates/gta/mirror-lite-hist-0452.dll' mirror-lite-hist-0452
```

**Fenêtre 20 s** : `WALK_SCHED='ly-@0.20:25'` dès que le script est patché (défaut actuel `ly-@0.20:62`, override par variable déjà supporté) — fenêtre `ly-@0.20:25` = marche 20 s, puis régime tardif (≥20 s) analysable.

**Contrôle de charge** : `draws/image` tardif (≥20 s) par bras (`xbox-regime-check.py`, `xbox-vb-dist.py`) ; classes de régime identiques exigées entre A et B, sinon session invalide.

## Verdict attendu (3 lignes + contrôle)

```
% ≥3 vb : A ..,. % → B ..,. %   (Δ = −.,. pts, IC95 Newcombe ; amélioration si IC95 < 0)
% ≥4 vb : A ..,. % → B ..,. %   (garde-fou)
Δ draw  : −7,7 à −8,5 ms/image  (mécanisme : −8,15 µs/draw, 16,55 → 8,4 µs/draw)
Contrôle : draws/image tardif (≥20 s) A = .... , B = .... (régime comparable)
```

Agrégation : pool par bras, `xbox-vb-dist.py` + `xbox-record-delta.py` (mécanisme `Δdraw ≤ −1 ms`, IC90 excluant 0). Cohérence : `|%(A1)−%(A2)| > 5 pts` → session instable, verdict invalide.

## Preuves obligatoires

- Captures t0/t30/t60 par bras + `xbox-capture-diff.py` : **aucune différence visuelle tolérée**.
- `DEVICE_LOST` = 0 sur les 4 manches.

## Ce que le levier ne prouve pas

Il ne réduit **pas** le nombre de draws : il allège le coût **par draw** (mirror-lite). Le jalon **≤5 % de `≥3 vb` n'est pas garanti** même avec 8,5 ms gagnés — le verdict tranchera sur `Δ ≥3 vb` poolé, pas sur le seul mécanisme.

## Règles de session

Tour : GTA→LEGO→forge ; nouvelle GTA seulement si l'autre équipe est `free` ou libre ≥300 s (`TURN-RULES.md`), sinon refus (exit 2). **Référence contemporaine obligatoire** : A (`frames-hist-2332`) rejoué dans la même session ABBA — jamais de comparaison à une baseline historique.

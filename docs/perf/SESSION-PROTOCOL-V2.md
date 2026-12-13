# SESSION-PROTOCOL-V2 — protocole de session Xbox

Session de référence pour tout verdict de levier. Aucun verdict hors de ce protocole.

1. **Lancement.** Toujours détaché : `setsid nohup … >log 2>&1 &`, log dans un fichier. Suivi par lectures courtes et répétées. Jamais de shell attaché de plus de 10 min : un shell bloqué ne prouve rien et ne s'interrompt pas proprement.

2. **Fenêtre.** `ly-@0.20:25`, 20 s (`[t_inj+5,20 ; t_inj+25,20]`). Seule fenêtre où `draws/image` reste à ±10 % entre sessions ; au-delà, la scène diverge et le bruit devient compositionnel.

3. **Charge.** Aucun indicateur à ~10 s ne sépare les régimes BAS/HAUT (ρ=0,22, `CHARGE-CALIBRATION.md`) : la garde précoce (`draws/flip` aligné, log partiel, centre 1050 ±25 % = [788, 1313]) ne rejette **jamais** sur la charge — avertissement seul (`charge-early-warn.txt`), manche poursuivie ; elle ne sert qu'à signaler une casse grossière (gel/casse, aussi couverte par nav/totaux/`DEVICE LOST`). Le tri se fait **après** la manche, sur `draws/image` tardif (≥20 s) : dans le domaine [950, 1200] (`LOAD-CURVE`), la manche est **ajustée** (`xbox-load-adjusted.py --reference-load 1000`), avertissement si charge extrême vs régime visé `CHARGE_BAND` ; hors domaine, pas de `frames.bin` exploitable ou <300 images fenêtrées ⇒ ajustement impossible ⇒ verdict invalide (jamais d'abort en manche). Voir `CHARGE-POLICY.md`.

4. **Verdict.** `% ≥3 vb` et `% ≥4 vb` **ajustés @1000** (Δ Newcombe sur ajustés), ou à charge appariée ±10 % quand la couverture le permet — jamais de `% ≥3 vb` brut entre sessions. L'ajustement est un modèle (pente 0,136 pt/draw, σ 6,8 pts) : l'appariement prime quand il est disponible. ABBA intra-session, garde-fou `|A1−A2| ≤ 5 pts`. Seuils : 6,1 pts simple, 4,3 pts ABBA poolé.

5. **Objectif.** `≥3 vb ≈ 0` (56 % aujourd'hui). Le jalon `0 ≥4 vb` est un garde-fou, jamais présenté comme l'objectif atteint.

6. **Fin de session.** Restauration `c36ba73b` prouvée indépendamment (relecture du md5 restauré, hors log du lanceur), ligne `free` relue, archivage dans `sessions/`.

7. **Règle de tour.** GTA seulement après une autre équipe (`free`) ou 5 min de console libre. Aucun override, aucun retry : un refus de tour arrête la session.

# SESSION-PROTOCOL-V2 — protocole de session Xbox

Session de référence pour tout verdict de levier. Aucun verdict hors de ce protocole.

1. **Lancement.** Toujours détaché : `setsid nohup … >log 2>&1 &`, log dans un fichier. Suivi par lectures courtes et répétées. Jamais de shell attaché de plus de 10 min : un shell bloqué ne prouve rien et ne s'interrompt pas proprement.

2. **Fenêtre.** `ly-@0.20:25`, 20 s (`[t_inj+5,20 ; t_inj+25,20]`). Seule fenêtre où `draws/image` reste à ±10 % entre sessions ; au-delà, la scène diverge et le bruit devient compositionnel.

3. **Contrôle de charge.** En début de manche (~10 s), `draws/flip` aligné (log partiel, centre 1083 ±15 %) vérifié ; hors bande : manche rejetée, budget rendu, sans attendre la fin de fenêtre. Après manche, `draws/image` tardif vérifié contre `CHARGE_BAND` (±10 %) : hors bande ⇒ verdict invalide (jamais d'abort). Voir `CHARGE-GUARD-FIX.md`.

4. **Verdict.** `% ≥3 vb` et `% ≥4 vb` (Δ Newcombe), à charge appariée ±10 % ou en ms/draw — jamais de `% ≥3 vb` brut entre sessions. ABBA intra-session, garde-fou `|A1−A2| ≤ 5 pts`. Seuils : 6,1 pts simple, 4,3 pts ABBA poolé.

5. **Objectif.** `≥3 vb ≈ 0` (56 % aujourd'hui). Le jalon `0 ≥4 vb` est un garde-fou, jamais présenté comme l'objectif atteint.

6. **Fin de session.** Restauration `c36ba73b` prouvée indépendamment (relecture du md5 restauré, hors log du lanceur), ligne `free` relue, archivage dans `sessions/`.

7. **Règle de tour.** GTA seulement après une autre équipe (`free`) ou 5 min de console libre. Aucun override, aucun retry : un refus de tour arrête la session.

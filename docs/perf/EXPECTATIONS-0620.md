# EXPECTATIONS-0620 — jalon ≤5 % hors d'atteinte image identique (analyse, aucun run)

## Deux réductions d'attente

- **`mirror-lite` : 1–2 ms.** Seul `_STAGEU` transfère probablement (`MIRROR-TRANSFER-PROBABILITY`) ; `_BE` incertain, `_PROBES` nul. Ne plus annoncer −8 ms.
- **`ringmap-0455` : corrompu, hors jeu.** Re-map impossible, repli invalide : gelé jusqu'à `ringmap-fix` (1,5–2,5 ms ne comptent plus).

## Scénarios recalculés

Besoin pour ≤5 % ≥3 vb : **9–16 ms/image** (`VB-SAVING-SIM`).

| Leviers image identique | Gain | vs 9–16 ms |
|---|---:|---|
| `mirror-lite` seul | 1–2 | ≪ besoin |
| + `frustumcull` (3,7–6,2) | **4,7–8,2** | < 9, toujours |
| + `ringmap` si réparé | 6,2–10,7 | bas du besoin, hypothèse |

Le cumul réaliste ne couvre pas le plancher de 9 ms. Seule issue : `frustumcull` prouve `skipped ≥40–50 %`, au-delà de son plafond supposé 30–50 %, + pixel identique ≥200 paires. Sinon, jalon **inatteignable** en image identique.

## Deux voies restantes

1. **Retrait de draws sous accord** : `frustumcull` + `smallcull` (dessins visibles retirés, accord explicite).
2. **Architecture** : `record`/bundles fermé ; reste `ARCH-MULTITHREAD` (2–5 ms à N=2), borné et risqué.

## À dire à Maxime, sans enjoliver

- `mirror-lite` vaut 1–2 ms, pas 8 ; `ringmap-0455` est corrompu, indisponible.
- Même au mieux, 8,2 < 9 ms : ≤5 % est hors de portée sans toucher à l'image.
- Choisir : retirer des draws (`smallcull`), financer le multi-thread, ou revoir la cible.

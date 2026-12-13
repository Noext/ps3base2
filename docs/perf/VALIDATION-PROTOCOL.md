# VALIDATION-PROTOCOL — ce qui valide une mesure

Critère **pré-enregistré avant le run**, jamais après.

1. Deux runs `gta_walk` de 3 minutes mesurées (180 s), même machine et même
   minute, machine lock pris, un seul run à la fois : un pour la **variante**,
   un pour la **base**.
2. Même outil pour les deux : `python3 scripts/xbox-verdict.py <run_id>`
   (intervalles `wgpu: submit(frame): enter`, 180 dernières secondes).
   Consigner les quatre valeurs : p50, ≥50/min, ≥60/min, bande rouge (px).
3. **Capture de fin de run obligatoire** (`shot-*.png` de plus grand indice) :
   sans capture, pas de validation.
4. OK seulement si, sur **les deux** runs : `≥60/min == 0`, `≥50/min < 5`,
   `p50 ≤ 39 ms`, bande rouge < 500 px (vide). Un seul écart suffit à KO ; un
   gain de médiane ne compense pas un pic.

**Invalide** : build-id inconnu ou différent de celui annoncé ; `device_lost>0` ;
monde non atteint ; sonde qui perturbe le run ; fenêtre < 180 s (log tronqué).

# FORGE-ABBA-PLAN — ABBA forge séquentiel

A1 déjà soumis (`run-1797150582264960973-286066`). Ordre A→B→B→A, `POST /api/runs`, un seul run en file (`perf-gta`) : soumettre le suivant après terminal + contrôle (§Validité).

| Ordre | Bras | Build-id | Run |
|---|---|---|---|
| 1 | A1 | `frames-hist-vb2-0838` | `run-1797150582264960973-286066` |
| 2 | B1 | `mirror-vb2-0902` | après terminal A1 |
| 3 | B2 | `mirror-vb2-0902` | après terminal B1 |
| 4 | A2 | `frames-hist-vb2-0838` | après terminal B2 |

### A1 — déjà soumis

```json
{"game":"gta","dll_path":"_candidates/gta/frames-hist-vb2-0838.dll","build_id":"frames-hist-vb2-0838","commit":"400a9b02","expected":"vb exacts, pas de levier ; sert de temoin A","scenario_code":"gta_drive","max_duration_s":300,"priority":1,"submitted_by":"perf-gta","change_description":"bras A de mesure : reference 76ae9448 + hist portable + GVBS1 exact (vb non estimes)","probes":[]}
```

### B1 — après terminal A1 valide

```json
{"game":"gta","dll_path":"_candidates/gta/mirror-vb2-0902.dll","build_id":"mirror-vb2-0902","commit":"c261db25","expected":"vb exacts GVBS1, mirrorlite: present, hash_hit_pct ~99% ; delta draw ~-4 ms attendu","scenario_code":"gta_drive","max_duration_s":300,"priority":1,"submitted_by":"perf-gta","change_description":"bras B : mirror-lite bdc566d7 + hist portable + GVBS1 exact sur 76ae9448 (vb non estimes)","probes":[]}
```

### B2 — identique à B1

```json
{"game":"gta","dll_path":"_candidates/gta/mirror-vb2-0902.dll","build_id":"mirror-vb2-0902","commit":"c261db25","expected":"vb exacts GVBS1, mirrorlite: present, hash_hit_pct ~99% ; delta draw ~-4 ms attendu","scenario_code":"gta_drive","max_duration_s":300,"priority":1,"submitted_by":"perf-gta","change_description":"bras B : mirror-lite bdc566d7 + hist portable + GVBS1 exact sur 76ae9448 (vb non estimes)","probes":[]}
```

### A2 — identique à A1

```json
{"game":"gta","dll_path":"_candidates/gta/frames-hist-vb2-0838.dll","build_id":"frames-hist-vb2-0838","commit":"400a9b02","expected":"vb exacts, pas de levier ; sert de temoin A","scenario_code":"gta_drive","max_duration_s":300,"priority":1,"submitted_by":"perf-gta","change_description":"bras A de mesure : reference 76ae9448 + hist portable + GVBS1 exact (vb non estimes)","probes":[]}
```

## Validité

Accepté seulement si : `status=done` ; `error_code`/`error_detail` nuls ; `observed_build_id` et événements = attendu ; `frames/frames.bin` et `logs/ps3base.log` présents, non vides ; mesure ≈300 s (déploiement exclu). Invalide = l'ordre n'avance pas.

## Échec

Lire `error_code` (`ENVIRONNEMENT_KO`, `BUILD_ID_MISMATCH`, `RUN_CRASH`), corriger, resoumettre explicitement une fois. Deuxième échec : arrêt, rapport. Jamais de boucle ni remplacement silencieux : tout remplacement est dit, nouvel id joint.

## LEGO prioritaire

Avant chaque POST, si LEGO a un run prêt (`queued`/`running`), attendre son terminal. Toujours `priority: 1` ; jamais `priority: 2`.

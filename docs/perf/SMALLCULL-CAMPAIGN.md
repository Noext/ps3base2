# SMALLCULL-CAMPAIGN — campagne visuelle `smallcull16-0745` (aucun run ici)

DLL md5 `8c24f8ad…` (63 595 008 o), seuil fixe 16, armée par **présence** de `LocalState\smallcull_on` (jamais la sentinelle valeur, jamais `PS3BASE_SMALLCULL=32`). Boot journalisé `smallcull: sentinel=… mode=ON|OFF legacy=…` (ASCII vérifié en flux NAS) ; pré-contrôle `mode=ON|OFF` avant captures, mismatch ⇒ code 4, 0 capture. ON exigé : `smallcull: tested=… skipped>0 skipped_us>0 threshold=16`.

```sh
CAND_MD5=8c24f8ad3769e60a031ab01fddb2d865 CAND_SIZE=63595008 \
  scripts/xbox-pixel-campaign.sh --levier smallcull \
  --sentinel smallcull_on --mode presence --val-on 16 \
  --count 200 --interval 0.2 'smb:_candidates/gta/smallcull16-0745.dll' smallcull-presence
```

OFF = sentinelle absente, ON = fichier vide relu ; même DLL/seed/vpad, 200×0,2 s/manche. `xbox-pixel-proof.py --pairs <ON> <OFF> --min 200` **doit** dire `divergent` — attendu (pixels retirés par construction), pas un échec ; `preuve OK` serait suspect. **Usage réel hors périmètre sans accord explicite de Maxime.** Kill-switch : retirer `smallcull_on`.

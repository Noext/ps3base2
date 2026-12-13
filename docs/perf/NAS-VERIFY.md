# NAS-VERIFY — file de test vérifiable en une commande

```bash
python3 scripts/xbox-nas-verify.py                 # toute la file docs/perf/XBOX-TEST-QUEUE.md
python3 scripts/xbox-nas-verify.py winlite-0651 frustumcull-sentinel-0555   # IDs choisis
python3 scripts/xbox-nas-verify.py --json
```

Lit chaque DLL sur le NAS en flux (`smbclient get … /dev/stdout`) : présence, taille, md5, sentinelles (`sessionframes`, `GOWA_FRAMES_HIST`, `env.txt`, `sessionframes armed`) et compteurs du JSON compagnon. Aucune copie locale, aucun serveur HTTP, aucun run. Refuse : objet < 1 Mo (« OBJET TROP PETIT — probablement un JSON compagnon »), JSON dont `dll` ≠ nom, build-id absent du nom, md5/taille ≠ file et JSON. Exit 0 si tout est ARMABLE, 2 sinon, 1 erreur d’usage ou d’E/S. Auth : `$XBOX_SMB_AUTH`/`$SMB_AUTH` (déf. `/root/.config/xbox-smb-rw.auth`). Copie durable : `ps3base2/scripts/xbox-nas-verify.py`.

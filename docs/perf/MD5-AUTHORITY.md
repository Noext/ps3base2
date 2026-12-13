# MD5-AUTHORITY — relu en flux fait foi

Le md5 relu **en flux sur la DLL NAS** est la seule autorité ; le JSON
compagnon est indicatif, parfois périmé/absent. `B_MD5`/`A_MD5` (`smb:`)
doivent l'égaler, sinon refus avant déploiement (`xbox-fair-ab-session.sh`).

| DLL | md5 relu (flux NAS) | taille | JSON |
|---|---|---|---|
| drawgroups-fix-0514 | `ec7ef90dc73bd67834dde3caf1802612` | 63593472 | identique* |
| frustumcull-0515 | `2f2982911176caf9d75465edd9cd7da7` | 63596032 | identique |
| mirror-lite-hist-0452 | `e9844786ee6b70f277859a64b62103d0` | 63610368 | identique |
| ringmap-0455 | `e99314bc1d2c78eddbc717971d1d309b` | 63594496 | identique |
| drawbatch-fix-0525 | `03e08663f5c976d2e0c74945a66a234a` | 63601664 | **absent** |
| smallcull-0502 | `74bc60a6d4e26822c0b495fe09cd1691` | 63594496 | identique |

*Fiche variante périmée (`b66a078e…`) ; NAS+JSON = `ec7ef90d…`.
Aucun run, aucune console.

# PRESENTQ3-GOVERNANCE — accord de Maxime requis avant tout lancement `presentq3`

**Oui : lancer `presentq3` avec `Grove-presentq3-0744.exe` (md5 `ea03ff85…`, 296 960 o) viole la règle** (`GROVE-EXE-REF.md`) : préflight md5 obligatoire `8014db23349261421a3bf6720441d8f1` (295 424 o), `gta-unif` seul. Candidate autorisée : `Grove-presentmode-0012.exe` (`fa0ce0c4…`), pas `presentq3`. De plus `PRESENT-REFUTATION.md` réfute le levier (`flip_wait` p50 4,16 ms) ; la file le classe « Hors file ».

## `--presentmode` existant

`xbox-fair-ab-session.sh --presentmode` (désactivé par défaut, `gta-unif` seul) : préflight officiel, origine prouvée, déploiement en flux de la candidate scellée du script, restauration prouvée fin/trap, `GROVE-DIRTY.txt`+exit 3 si échec. `presentq3` ne réutilise pas ce chemin : ni md5 ni chemin scellés dans le script.

## Risques

Coquille tierce laissée si restauration ratée (sessions GTA/LEGO/forge faussées ou bloquées) ; faux préflight si md5 surchargé sans relecture NAS ; contamination du tour (`lego-unif`, `local.privategrove.shell` intouchables).

## Pour être en règle

Accord explicite écrit de Maxime (candidate + session, `gta-unif` seul, ligne `free` avec mention) ; préflight dédié (candidate relue en flux = `ea03ff85…`, origine = `8014db23…`) ; déploiement en flux, md5 relu après dépôt ; restauration prouvée dans la même session (trap inclus), md5 final = `8014db23…`, sinon `GROVE-DIRTY.txt`, exit 3, aucune session suivante. Aucun run, aucune console.

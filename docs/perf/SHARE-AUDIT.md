# SHARE-AUDIT — contrôle du partage avant session

`xbox-share-audit.sh` relit le partage `xbox-dev` en flux (lecture seule) : pour
`gta-unif`, `lego-unif` et `local.privategrove.shell` si exposé, md5 + taille de
`ps3base_uwp.dll` et `Grove.exe`, et présence de `GROVE-DIRTY.txt`.

```sh
SMB_AUTH=/root/.config/xbox-smb-rw.auth scripts/xbox-share-audit.sh        # tableau
SMB_AUTH=/root/.config/xbox-smb-rw.auth scripts/xbox-share-audit.sh --json # automatisation
scripts/test_xbox_share_audit.sh                                           # tests factices
```

Codes : `0` conforme ; `2` fichier manquant ou auth SMB absente ;
`3` `Grove.exe` ≠ `8014db23…` (295 424 o) ou marqueur `GROVE-DIRTY.txt` présent.
La DLL est affichée (`REF-GTA(c36ba73b)` ou `AUTRE-DLL`), jamais sanctionnée.

**Règle : refuser de démarrer si l'audit n'est pas `0`.** Aucun lancement
console avant un audit à `0`, pour GTA, LEGO ou forge.

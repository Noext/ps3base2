# Dépôt bac vers NAS en flux

Échec : `smbclient` dans le bac Harbor refusé (`NT_STATUS_ACCESS_DENIED`) ; l'auth en écriture n'existe que sur noext.

Méthode qui marche : lien signé Harbor (`sandbox_repo_serve`, download, 30 min), récupéré en flux sur noext, déposé via l'auth noext, sans fichier local ni `/tmp` :

```
curl -fsL "<lien>" | smbclient -A /root/.config/xbox-smb-rw.auth //192.168.100.100/xbox-dev -D _candidates/gta -c "put /dev/stdin chunksmall-0200.dll"
```

Vérif en flux : `smbclient … -c "get <fichier> /dev/stdout" | md5sum`, comparer au md5 du bac. Exemple 2026-12-13 : `chunksmall-0200.dll` md5 `6a14cee12d7b5e714ad761421078feea` (63 582 208 o), `.json` `bffac89034500d7d8e5e7eacb4721d64` (2 313 o) ; NAS identique au bac.

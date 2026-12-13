# INCIDENT-0712 — `frustumcull-ononly-0712` : édition pendant exécution

**Verdict (certitude élevée)** : abandon déclenché par l'exécution d'un
brouillon non commité du script, pas par le réseau. `session-meta.txt`
prouve `candidate_kind=smb`, mais le log montre `smbclient put` +
`ABORT: smbclient put candidate` — branche `else`/`put_share` (locale),
alors que `smb:` exige `put_share_smb` (« copie NAS->jeu »). `put_share`
sur l'argument `smb:_candidates/…` (fichier local inexistant) échoue
instantanément 3× (cadence 3 s), puis abandon. Restauration `c36ba73b`
(dll de référence, md5 relu en flux) ensuite prouvée.

Preuves : `.meta script_md5=2ff14aeb…` ≠ `1fbe2d86` (`d9f49e1a…`, sans
`--only`) et ≠ `40e4cb9e` (`8e2be37e…`, 07:14:36) ; les `line N:` stderr
à 07:13:01 (1321, 927…) correspondent à la mise en page quasi finale, pas
à HEAD (1065…). Le script n'avait pas la copie immuable des sessions
fair-AB. Mécanisme fin (offset bash vs typo du brouillon) indécidable :
l'intermédiaire est perdu. Bug latent secondaire, sans rôle dans
l'abandon : `mkdir on/off` vs `$OUT/$WP1` majuscule avant `run_manche`.

Réseau exclu : lecture partage OK 07:12:59, restauration put+md5 OK
07:13:14–26, `console-events.log` sans autre acquire concurrent.

**Parade** : ne jamais éditer un script lancé ; exécuter une copie
immuable figée. **Contrôle** : md5 script = HEAD commité, inchangé
après 60 s, `bash -n` + smoke GO avant tout lancement.

| Heure | Fait |
|---|---|
| 06:43:16 | `73f87d0c` (fair-ab/regime, hors pixel-campaign) |
| 07:12:33 | `pre-session-smoke.sh` modifié (2 copies, md5 prod) |
| 07:12:48 | HEAD `1fbe2d86` (docs seuls) |
| 07:12:51 | lancement détaché, md5 intermédiaire `2ff14aeb…`, `only=ON` |
| 07:12:59 | partage relu OK (`c36ba73b…`) |
| 07:13:01 | purge : stderr lignes post-édition (1321…) |
| 07:13:04–14 | `put_share` 3× KO, `ABORT`, cleanup |
| 07:13:26 | `c36ba73b` restaurée prouvée, lock libéré |
| 07:14:11/36 | écriture finale + commit `40e4cb9e` (`--only`) |

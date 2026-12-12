# Audit scripts de session Xbox — pièges restants

Méthode : lecture intégrale des 5 scripts (copies `xbox-proof/scripts/` +
worktree `perf-final/scripts/`), preuves `launch-bindlayout-go.log`
(17:07–17:20), fixtures/mocks sur copies dans `/tmp/opencode/audit-fixtures/`
(13/13 pièges reproduits, patch rejoué, `--validate-only`/`--check` réels).
Aucun script de production modifié ; patch prêt : `session-scripts-audit.patch`
(311 lignes, s'applique proprement). Lignes = copies xbox-proof 17:13–17:14.

## Divergence préalable (à régler avant tout patch)

Copies WT/proof **divergentes** pour mirror/chunk (WT-work ≠ proof ≠ HEAD) ;
`xbox-bindlayout-transfer.sh` absent du WT. Auth SMB : les deux fichiers
existent (`/root/.xbox-smb` 25 o, mono-token ; `~/.config/xbox-smb-rw.auth`
56 o, `username=`…) — preuve 17:08 : auth RO → `put` échoue 3×, session
avortée proprement. **Une seule source de vérité exigée** : corriger le WT,
copier vers proof, committer les deux.

## Tableau (par risque)

| # | Piège (fichier:ligne) | Déclencheur → conséquence | Correctif minimal |
|---|---|---|---|
| 1 | `put_share` arme `SHARE_TOUCHED` **après** succès (AB:331-341, mirror:430-440, chunk:221-231) ; `put_share_url` arme avant | `timeout` tue un put partiel (63–69 Mo) ou liaison coupée → copie tronquée sur le partage, `TOUCHED=0`, trap ne restaure pas → **restauration manquée, DLL fausse en place** | Armer `SHARE_TOUCHED=1; RESTORED=0` avant la boucle (comme `put_share_url`) ; `timeout 180→300` |
| 2 | `nav.log` jamais purgé ; `get_file … \|\| true` sans `-f` (AB:492, mirror:628, chunk:422) | Échec `get_file` (portail lent, timeout 60 s) → ancien `nav.log` relu : draws/flips/build-id périmés → **faux « monde atteint »**, marche mesurée sur log d'avant nav | `rm -f nav.log` avant `get_file` + garde `[ -s ]` sinon `continue` (patch inclus) |
| 3 | `get_file ps3base.log` final sans timeout explicite (AB:518, chunk:445 ; défaut 60 s) | Log ~5 Mo via portail lent → tronqué/vide → manche sans preuve alors que la mesure a tourné | `get_file … 180` + `rm -f` préalable (mirror OK:667 déjà) |
| 4 | `share_size` : AB corrigé en WT (`1er numérique`) mais **mirror/chunk lisent `$2`=colonne A** (mirror:394, chunk:184) ; WT non committé | `ls` réel `nom A 69076418 date` → taille=`A` → vérif taille toujours KO → **abort manche** (prouvé 17:13 : md5 juste, `size=?`) | Parser robuste : plus grand jeton numérique de la ligne (patch testé sur 3 formats) |
| 5 | Vérif taille asymétrique (AB:443, mirror:575, chunk:364) : `[ -z wsz ] \|\| SHARE_SIZE=wsz` | `SHARE_SIZE` vide (ls illisible) + `wsz` connu → 3 relectures md5 **identique mais rejetée** → abort + restauration inutile (prouvé 17:13) ; inverse (`wsz` vide) laisse passer toute taille | Exiger `SHARE_SIZE` non vide quand `wsz` connu ; journaliser explicitement |
| 6 | Argument nu pris pour source : 1er mot libre = B_SRC (AB:91-94), DLL (chunk:49), source (mirror:109) | `./script go` (ou `TAG` oublié) → `REFUS: DLL B illisible: go` **après** attente du verrou (prouvé 17:07) ; pire : un fichier nommé `go` serait déployé | Refuser `go\|GO\|--go` + exiger `*/*` ou `*.dll` ou `http(s)://` (patch) |
| 7 | `build_id_of` shell : 1re occurrence, sensible à la casse (AB:401, mirror:505, chunk n/a, archive:97) vs `xbox-metrics.py` : **dernière**, `IGNORECASE` | Log à 2 lignes `build:` (reboot, echo) ou `Build: ID` → garde shell et verdict metrics **divergent** → fausse preuve / abort à tort | `grep -ai … \| tail -n1` aligné sur metrics (patch) |
| 8 | Mirror `validate_probe` : `"ledger found" in log and "ARMED" in log` non scopé (mirror:164-167) | `ARMED` sur n'importe quelle ligne valide les deux sentinelles → **faux VALIDE** | Exiger les deux jetons sur la **même ligne** (patch, fixture FAIL→4 prouvé) |
| 9 | Chunk : aucun nettoyage LocalState en début (chunk:472-473 en fin seulement) ; `CHUNK150_SEEN` = mot `chunk150` nu (chunk:423) | `frameprof.csv`/`critpath.bin` d'une session précédente relus comme ceux de cette manche ; mot présent via un echo de nom de fichier → **fausse preuve** | Deltas en début comme mirror (7 fichiers) + regex `chunk150 (found\|armed)` (patch) |
| 10 | `xbox-bindlayout-transfer.sh` : **aucun verrou, aucun timeout, pas de `LC_ALL`** (l.10-13,26,38) ; `verify` sort toujours 0 (l.46) | Deploy manuel pendant une session → collision sur le partage ; `curl\|smbclient` pendu indéfiniment ; `verify` qui « réussit » sur md5 faux/vide → fausse preuve | `flock -n` sur `console.lock`, `timeout 240/300`, validation md5/url, `verify` exit 5 si KO (patch ; refus prouvé, verrou tenu par lego à 17:25) |
| 11 | Timeouts SMB : put local 180 s, flux md5 240 s pour 63–69 Mo (AB:334,303…) | Débit < 0,38 Mo/s → put tué à mi-chemin (cf. `lego-restore-proof.sh` : fragment 16 Mio) → cf. #1 ; relecture md5 expirée → boucle 3× puis abort | Put 300 s, md5 240→300 s ; garder l'armement #1 |
| 12 | Traps : `SIGKILL` impossible ; `cleanup` force `exit 3` seulement si `RESTORED≠1` (AB:389-391) mais chunk ne pose `RESTORED=1` que dans `cleanup` (chunk:271) | Kill -9 / dropout net → verrou libéré par le noyau mais **DLL B/sonde laissée en place + Grove vivant** ; au prochain lancement la porte d'entrée (md5≠A) refuse — rattrapage manuel obligatoire, documenté en tête de script | Aucun correctif logiciel complet : watchdog externe ou `timeout` global supervisé ; procédure manuelle déjà en en-tête (à conserver) |
| 13 | Portail supposé stable : clés `Processes/ImageName/ProcessId/PackageFullName` (AB:218-222), cookie CSRF par `sed` 1re ligne (AB:208), `IsRunning is False` | Renommage de clé / cookie dupliqué → liste illisible (abort propre) ou pid vide → Grove « absent » à tort → double lancement possible | Valider `ProcessId` entier >0, lever si `Processes` absent (déjà), journaliser 1 échantillon brut ; tolérance casse sur les clés |
| 14 | Archive : date `????-??-??` accepte `9999-99-99` (archive:267) ; preuve restauration par `grep` de wording FR (archive:255-257) | Date invalide → dossier `xbox-bindlayout-9999-99-99` ; reformulation du log de session → archive refusée à tort (ou acceptée si une vieille ligne `restaurée md5=…` subsiste) | Regex `^[0-9]{4}-(0[1-9]\|1[0-2])-(0[1-9]\|[12][0-9]\|3[01])$` (patch) ; preuve par code retour du script, pas par wording |

Points vérifiés sains (ne pas « corriger ») : `LC_ALL=C` dans les 3 scripts
de session (absent seulement de transfer → #10) ; `share_md5` exige 32 hex
avant de poser `SHARE_MD5` ; porte d'entrée = refus si md5≠A ; AB/mirror
suppriment les sondes en début de manche ; `max_counter` OK sur les formats
réels `wgpu: counters: draws N` / `rsx: flip N` (vérifié sur logs BA).

## Top 5 avant la prochaine manche

1. **#1 + #11** (put partiel non restauré) — armer `SHARE_TOUCHED` avant, put 300 s.
2. **#2 + #3** (log périmé/tronqué pris pour preuve fraîche) — `rm -f` + timeouts.
3. **#4 + #5** (taille lue dans `A`, vérif asymétrique) — parser max-numérique partout, synchroniser WT/proof.
4. **#6** (`go` pris pour source) — garde d'arguments.
5. **#10** (transfer sans verrou/timeout, `verify` toujours vert) — verrou + exit codes.

Patch unifié prêt à appliquer (copies testées, production intacte) :
`/tmp/opencode/audit-fixtures/session-scripts-audit.patch`.

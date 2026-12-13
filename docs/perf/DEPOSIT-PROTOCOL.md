# DEPOSIT-PROTOCOL — dépôt d'une DLL sur le NAS (procédure unique)

> Une DLL est « livrée » quand le NAS la sert, pas quand une copie locale existe. Quatre DLL ont été annoncées livrées alors qu'elles étaient absentes du partage (`spikestack3`, `spikestack4`, `stack-pdb`, `ringmap-fix`) : les agents prenaient une copie locale ou un lien Harbor pour un dépôt SMB. Perte de créneaux. Cette procédure est la seule voie.

## Les 5 étapes

1. **md5 calculé dans le bac** (Harbor) : `md5sum <build-id>.dll` (+ taille). C'est l'autorité ; rien d'autre ne fait foi.
2. **`smbclient put` explicite** vers `xbox-dev/_candidates/gta/<build-id>.dll` (+ `.json`), depuis noext (l'auth d'écriture n'existe que là ; `smbclient` dans le bac = `NT_STATUS_ACCESS_DENIED`), en flux, sans fichier local ni `/tmp` :
   `curl -fsL "<lien>" | smbclient -A /root/.config/xbox-smb-rw.auth //192.168.100.100/xbox-dev -D _candidates/gta -c "put /dev/stdin <build-id>.dll"`, puis même commande pour `<build-id>.json`.
3. **Relecture indépendante depuis le NAS** : `smbclient … -c "get <build-id>.dll /dev/stdout" | md5sum` — doit égaler l'étape 1 (idem pour le JSON).
4. **Garde** : `scripts/xbox-nas-verify.py <build-id>` doit répondre **ARMABLE** (exit 0).
5. **Seulement alors** : mise à jour de la fiche et de `XBOX-TEST-QUEUE.md` avec le md5 relu et la taille lue sur le NAS. Avant l'étape 4, rien n'est « livré ».

## Interdits

- Déclarer « relu NAS » après un `curl` sur un lien signé Harbor : c'est noext/local, pas le partage SMB.
- Confondre le cache local `_candidates/gta/` avec le partage : y figurent exactement les DLL trompeuses (`spikestack3-0554`, `spikestack4-0714`, `stack-pdb-0721`, `ringmap-fix-0638` y sont présentes ; le NAS, non).
- Déposer sans le JSON compagnon `<build-id>.json`.
- Nom sans build-id (`winline-0651.dll` = `winlite-0651` mal nommé).
- `http.server` ou tout serveur HTTP sur noext ; fichier > 50 Mo dans `/tmp` ; `smbclient` depuis le bac.

## Cas connus

| Build-id | Échec constaté | Cause | Correction |
|---|---|---|---|
| `spikestack3-0554` | annoncée livrée, absente du NAS (`ls` négatif) ; copie locale seule (md5 `9ccd1043…`, 63 637 504 o) | copie locale / lien Harbor pris pour un dépôt SMB | dépôt réel + relecture en flux ; ARMABLE, en file #2 |
| `spikestack4-0714` | idem | idem | dépôt réel ; ARMABLE (cpt 1/1, `4d77c528…`) |
| `stack-pdb-0721` | fiche « livrée » alors absente du NAS | idem | redéposée, fiche corrigée ; ARMABLE (cpt 5/5, `76d20386…`) |
| `ringmap-fix-0638` | **ABSENT du NAS** ; copie locale seule (63 596 032 o, md5 local `89d1978f…`) | jamais déposé | hors file à ce jour — bloque `mirrormap-0714` seul (#5a) |
| `winline-0651` | même build que `winlite-0651`, mal nommé | nom ≠ build-id | obsolète, ne pas lancer |
| `drawbatch-fix-0525` | présente sur le NAS, JSON compagnon absent | dépôt sans JSON | ARMABLE mais compteurs non vérifiés — ne pas reproduire |

## Audit `xbox-nas-verify.py`

Couvre : présence NAS en flux SMB (`ls` + `get … /dev/stdout`, jamais le cache local) ; refus < 1 Mo (« OBJET TROP PETIT — probablement un JSON compagnon ») ; JSON `dll` ≠ nom → refus ; md5/taille lus ≠ file ≠ JSON → refus ; sentinelles + compteurs JSON.

Manques (à combler côté dépôt, le script ne les impose pas) :

1. **JSON absent ≠ refus** : verdict ARMABLE « compteurs non vérifiés » (cas `drawbatch-fix-0525`). Pour un dépôt, l'absence de JSON doit être un échec — le protocole l'exige, le script non.
2. `build_id` JSON absent non refusé (test conditionnel) ; seuls `dll` et `md5` sont obligatoires quand le JSON est présent.
3. Sans md5/taille attendus (ni file ni JSON), aucune comparaison : ARMABLE possible sans référence.
4. Le nom interrogé est construit depuis le build-id demandé : un fichier présent sous un autre nom (`winline-0651`) reste invisible — d'où l'étape 3 (`ls` du dossier) indispensable.

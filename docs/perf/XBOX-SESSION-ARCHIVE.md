# Archivage d'une session A/B Xbox — `archive-xbox-session.sh`

Script durable : `/root/Dev/ps3/xbox-proof/scripts/archive-xbox-session.sh`
(copie dans ce worktree : `scripts/archive-xbox-session.sh`). Il archive le
dossier de session produit par `xbox-bindlayout-ab-session.sh` dans
`docs/perf/evidence/xbox-bindlayout-<AAAA-MM-JJ>/` du worktree `perf-final`
(branche `perf-draws`) : extraits de logs ≤ 200 lignes, captures réduites
≤ 200 Ko (640 px JPEG), `manifest.md`, `RESUME-10-LIGNES.md` chiffré depuis
`verdict.json`, `verdict.json/.md` copiés. Total < 2 Mio vérifié.

## Usage

```sh
A=/root/Dev/ps3/xbox-proof/scripts/archive-xbox-session.sh
S=/root/Dev/ps3/xbox-proof/bindlayout-session          # dossier de session

$A --check   "$S"        # validation seule (rapport OK/KO), aucune écriture
$A --dry-run "$S"        # validation + plan affiché, aucune écriture
$A           "$S"        # archive dans docs/perf/evidence/xbox-bindlayout-<date>
$A --force   "$S"        # remplace l'archive existante du même jour
$A "$S" --date 2026-12-12 --dest-base /chemin/evidence
```

Destination par défaut : `generated_at` du verdict, sinon `mtime` de
`session.log`, sinon aujourd'hui UTC. Base evidence détectée : worktree
`perf-final/docs/perf/evidence` (candidats connus), sinon `--dest-base` /
`$EVIDENCE_BASE`. `--dest DIR` = dossier cible exact.

## Validation (refus exit 2, rien écrit)

Présence : `A/B/ps3base.log`, captures `t0/t30/t60` (≥ 1/manche),
`verdict.json/.md`, `session.log`, `A/B/share-md5.txt`.

Contrôles de fond :

- md5 déployés : A = `c36ba73bee…` (référence), B = `$B_MD5`
  (défaut `587b4646…` clean-1435 ; `B_MD5=` vide explicite = observé consigné) ;
- md5/taille de la DLL de référence (`$A_DLL`, défauts fixes) ;
- build-id A ≠ B, et = `$EXPECT_A_ID`/`$EXPECT_B_ID` si posés ;
- verdict ∈ {adopte, neutre, rejete} — `invalide`/`indetermine` refusés ;
- restauration `c36ba73b` **prouvée** : ligne « restaurée/prouvée
  md5=c36ba73bee… » dans `session.log`, aucune ligne `restore=FAILED`.

Garde-fou taille : total archivé < 2 Mio vérifié après copie, sinon
l'archive est retirée (exit 3) ; chaque capture ≤ 200 Ko (convert/PIL).
Aucun contact console : lecture locale seule. Extrait de log = lignes
filtrées (build/fps/vpad/counters/flips/renderer/drawprof2/vblank/spike),
tronquées à 200 lignes avec marqueur « lignes omises ».

## Contenu archivé

| Fichier | Origine |
|---|---|
| `manifest.md` | md5/tailles/build-id/machine/horodatages générés |
| `RESUME-10-LIGNES.md` | fps/draw/mirror/vblanks/% à 2 vb/crashs/md5 partage depuis le verdict (+ métriques mono-log) |
| `verdict.json`, `verdict.md` | copie de la session |
| `A/B-ps3base-extract.log`, `session-extract.log` (+ `nav` si présent) | extraits ≤ 200 lignes |
| `A/B-t{0,30,60}.jpg` | captures réduites 640 px ≤ 200 Ko |

Codes retour : 0 ok ; 1 E/S pendant la copie ; 2 refus de validation ;
3 archive ≥ 2 Mio (retirée).

## Après archivage

```sh
cd /root/Dev/ps3/moteur/ps3base2/.agents/worktrees/perf-final
git add docs/perf/evidence/xbox-bindlayout-<date> docs/perf/XBOX-SESSION-ARCHIVE.md scripts/archive-xbox-session.sh
git commit -m "docs(perf): evidence xbox bindlayout <date> — <verdict>"
git push origin perf-draws
```

Vérification : `bash -n scripts/archive-xbox-session.sh` ;
`--check`/`--dry-run` sur une fixture ; `find docs/perf/evidence/xbox-bindlayout-* -type f -size +200k` vide.

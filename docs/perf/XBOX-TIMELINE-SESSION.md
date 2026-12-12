# Xbox — session timeline (sonde seule, `c36ba73b`) — protocole prêt, non exécuté

**Objet** : répondre à `WAIT-MAP.md` (attente 17,76 ms/img sur `76ae9448` :
FIFO/`put`, sémaphore, tail/`present`, poll, `stageu`) par une mesure par
image. Manche unique, **sonde seule** : DLL = contenu `c36ba73b` + sonde
`frametimeline` (branche `perf/sessionframes`, commits `c96b3134` +
correctif paresseux/flush `08d3889e`). Script :
`/root/Dev/ps3/xbox-proof/scripts/xbox-frametimeline-session.sh`
(verrou `flock` fd 9, budget ≤600 s, restauration `A` prouvée, trap EXIT).

## 1. Sonde vérifiée sur NAS le 12/12 soir : ABSENTE

Partage `xbox-dev/_candidates/gta/` (inventaire `smbclient` en flux) :
**aucun `frames-timeline-*`** (ni `.dll` ni `.json`,
`NT_STATUS_NO_SUCH_FILE`). Le défaut local du script
(`/root/Dev/ps3/artifacts/xbox/ps3base_uwp-frames-timeline-76ae9448.dll`)
est absent aussi — le rebuild est en cours ailleurs. Dernières sondes
connues, **toutes écartées** :

| Sonde | md5 / taille | Statut |
|---|---|---|
| `frames-timeline-1641` | `c9f90dba58852517a85268f24f4b9b09`, 67 845 487 o | run 17:56 **invalide** : CSV 0 o, sonde gelée off avant sentinelle — ne pas relancer |
| `frames-timeline-1812` | `3bd75e20fa7dbc254872814295e9c7da`, 67 847 315 o | build corrigé (lazy, flush, `SLOW=0`), artefact disparu de `artifacts/xbox/` — à redéposer |

Avant lancement : déposer la DLL rebuildée (durable sous `artifacts/xbox/`
ou lien signé), relire **en flux** md5 + taille + build-id (`strings`,
chaîne `frames-timeline-<n>`), vérifier ≠ `c36ba73b`, pré-vol posix
(`PREFLIGHT-ABI.md`). Le script refuse (exit 2) sans source lisible/md5.

## 2. Commande exacte (console libre, autorisation)

```sh
# Pré-contrôles seuls (aucun contact console/SMB) — d'abord :
FRAMES_MD5=<md5 relu flux> FRAMES_SIZE=<taille> EXPECT_ID=frames-timeline-<n> \
/root/Dev/ps3/xbox-proof/scripts/xbox-frametimeline-session.sh --dry-run \
  /root/Dev/ps3/artifacts/xbox/ps3base_uwp-frames-timeline-<n>.dll timeline

# Session réelle (TAG=timeline -> OUT=…/frametimeline-session-timeline) :
FRAMES_MD5=<md5 relu flux> FRAMES_SIZE=<taille> EXPECT_ID=frames-timeline-<n> \
/root/Dev/ps3/xbox-proof/scripts/xbox-frametimeline-session.sh \
  /root/Dev/ps3/artifacts/xbox/ps3base_uwp-frames-timeline-<n>.dll timeline
```

Constantes : fenêtre `WALK_SCHED='ly-@0.20:62,cross@63:62,lx-@63:62'`
(défaut du script ; mesurée `ly-` +5,20 s → +62,20 s), nav `cross@`
jusqu'au monde (`draws>1M` et `flips>2000`), captures t0/t30/t60/t90/t120,
mesure 120 s. Archiver (`mv`) l'ancien dossier invalide
`frametimeline-session/` avant tout rerun.

## 3. Sentinelle, récupération, restauration

- **Sentinelle** : le script dépose et relit `LocalState\sessionframes`
  (vide) avant lancement ; la DLL pose alors `GOWA_SESSION=1`,
  `GOWA_SESSION_DIR=<LocalState>\session`, `GOWA_FRAMETIMELINE=1`,
  `GOWA_SLOW_FRAME_MS=0`, `GOWA_CRITPATH=0` (aucun `env.txt`, jamais lu).
  Preuve exigée : `sessionframes armed` + `csv … header written` dans le log.
- **Récupération** (après arrêt, portail) : `LocalState\session\` →
  `frametimeline.csv` (1 ligne/image, flushée à chaque flip),
  `frames.bin`, `ps3base.log` (+ `frametimeline-summary.txt` si présent) ;
  repli : découverte des dossiers horodatés. Sortie dans `$OUT`.
- **Restauration** : `c36ba73b` (md5 `c36ba73beeb2ce327c031a3249c4a6ff`,
  69 076 418 o) redéployée et **prouvée par md5 relu en flux** après arrêt
  (+ trap EXIT ; exit 3 = alarme, restaurer à la main, ne pas relancer).

## 4. Analyses à produire (dès récupération, hors console)

```sh
DIR=/root/Dev/ps3/xbox-proof/frametimeline-session-timeline
python3 /root/Dev/ps3/artifacts/perf-draws-tools/frametimeline_report.py \
  $DIR/frametimeline.csv --check \
  --json $DIR/frametimeline.json --markdown $DIR/frametimeline.md \
  --csv $DIR/frametimeline-annotated.csv
python3 /root/Dev/ps3/artifacts/perf-draws-tools/frames_report.py \
  $DIR/frames.bin --json $DIR/frames.json --markdown $DIR/frames.md --csv $DIR/frames.csv
/root/Dev/ps3/xbox-proof/scripts/xbox-frametimeline-session.sh --validate-only $DIR
```

⚠️ Utiliser les rapporteurs de `artifacts/perf-draws-tools/` (identiques à
`perf-final/tools/`, lisent `residual_ms`/`put_wait_us`…) — **pas** la copie
`xbox-proof/scripts/frametimeline_report.py`, plus ancienne.

À trancher pour `WAIT-MAP.md` : histogramme des gaps
(`<33,4 / [33,4,50) / ≥50 ms`), `overlap_ms` vs `serialisation_ms`
(gap prod→draw), `flip_wait_ms`, et les attentes µs `put_wait_us`,
`sema_wait_us`, `sync_wait_us`, `stageu_us`, `submit_us` (médianes + spikes
≥50 ms) ; poste dominant par frame lente.

## 5. Critères — sinon mesure invalide (exit 4, à refaire)

- `frametimeline.csv` non vide, en-tête `frame,` + lignes de données ;
  **`|residual_ms| ≤ 5 ms`** (`--check` exit 1 au-delà, ligne 1 exemptée) ;
- `sessionframes armed` dans `ps3base.log` (sentinelle réellement armée) ;
- build-id présent, préfixe `EXPECT_ID` (≠ `unversioned` ≠ `c36ba73b`) ;
- **0 `DEVICE LOST`** ; `frames.bin` non vide (témoin — absent = WARN du
  script, mais analyse dégradée à signaler) ; restauration prouvée.

## 6. Manques bloquants AUJOURD'HUI

- **Sonde non déposée** : aucun `frames-timeline-*` sur le NAS ni en local
  (§1) — **ne pas lancer** tant que le rebuild n'est pas déposé et relu en
  flux (md5/taille/build-id ci-dessus). Ne jamais passer un md5 deviné.
- **Build-id « unversioned »** : A (`c36ba73b`) l'affiche par conception ;
  si la sonde logue `build: id unversioned`, session invalide d'avance
  (validation FAIL) — vérifier la chaîne dans la DLL et au nav avant mesure.
- En-tête du script périmé (`GOWA_SLOW_FRAME_MS=33`, branche « non
  poussée ») : la sonde livrée pose `SLOW=0` (`perf/sessionframes` poussée).
- Run 17:56 (`frames-timeline-1641`) invalide archivé : CSV 0 o — pas une
  preuve, ne pas réutiliser.

Interdits inchangés : aucun `http.server`, aucun fichier >50 Mo dans
`/tmp`, transferts en flux uniquement. Ne lancer que sur autorisation.

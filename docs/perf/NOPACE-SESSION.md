# NOPACE-SESSION — discriminateur direct grille `nopace-2342` (préparation, aucun run)

Prémisse `STALL-TIMING` (`4224751e`, worktree `perf-final@.agents` +
arbre `ps3base2`) : les stalls **≥4 vb** (8,6 % des images, 318/1187 en
fenêtre) sont **l'image prête qui attend le tick** — draw et submit
identiques aux 3 vb (même `top1` 12,1 ms, mêmes draws, submit ≈0,6 ms),
alternance stricte 2/3 ↔ 4/5 (lag1 −0,30, `P(≥4|≥4)=0,05`, motif `2,4,2`),
`total ≈4,3 ticks`. Seul le tick franchi diffère.

Le discriminateur direct est **`nopace-2342`** : `PS3BASE_NOPACE` actif par
défaut supprime l'attente de la grille —
`flip_done` immédiat après present, sans `sleep_until_ns(next_flip)` ni
spin `pending_flip` levé par `vblank_thread` (16683333 ns). Kill-switch
`PS3BASE_NOPACE=0` = historique exact. **Une manche suffit** (format
mécanisme, pas d'ABBA ni `--require-aa`).

## Vérification NAS en flux (13/12, aucun run, aucune DLL copiée sur noext)

Méthode : `smbclient //192.168.100.100/xbox-dev` (`_candidates/gta`),
`get nopace-2342.dll -` consommé en flux (md5 compté sur le flux, sortie
jetée, jamais écrit sur `/tmp`), `get nopace-2342.json -` relu en flux.

| Contrôle | Attendu (JSON NAS) | Relu en flux | État |
|---|---|---|---|
| taille | 68606719 o (`dir` + JSON `taille`) | 68606719 o (`dir`) | **conforme** |
| md5 | `b4da55494e15a3aba37e18b6c59e8c04` (complet JSON) | `b4da55494e15a3aba37e18b6c59e8c04` (flux, 2 passes) | **conforme** |
| chaîne `PS3BASE_NOPACE` | présente | 1× (strings du flux) | **présente** |
| chaîne `nopace: presents=` | présente | `nopace: presents=%llu waits=%llu grid_us p50=%lld max=%lld` (1×, template format) | **présente** |
| sonde `sessionframes` | — | 0× | **absente** |
| sonde `GOWA_FRAMES_HIST` | — | 0× | **absente** |
| JSON | `build_id=nopace-2342` | présent, conforme (commit `de0ac661`, base `76ae9448`=`c36ba73b`, posix, `aucun_run:true`) | **conforme** |

⇒ **Pas de p99.9 apparié** : `--probe frames-hist` est **impossible**
sur cette DLL (le pré-contrôle refuse « sessionframes armed »). Session
**sans sonde** : preuve par le compteur propre du levier
(`nopace: presents=… waits=… grid_us p50/max`) + buckets `gap >50 ms`
(`frames.bin`/repli log) + lignes `framebudget` si présentes (absentes
de cette DLL ⇒ `n/a`, jamais estimées). Un `--probe` exigera un rebuild
combiné scellé (`nopace` + sonde `sessionframes`), absent du NAS.

## Commande de session (une manche mécanisme, BA 480 s)

`--dry-run` d'abord (même commande + `--dry-run`), puis la même commande :

```sh
cd /root/Dev/ps3/moteur/ps3base2   # scripts/xbox-fair-ab-session.sh (arbre de travail)
B_MD5=b4da55494e15a3aba37e18b6c59e8c04 B_SIZE=68606719 EXPECT_B_ID=nopace-2342 BUDGET=480 \
  scripts/xbox-fair-ab-session.sh --order BA \
  smb:_candidates/gta/nopace-2342.dll nopace-2342
```

- Source `smb:` seule (jamais de copie >50 Mo sur noext, aucun
  `http.server`) ; md5/taille relus en flux par le script avant chaque
  manche (`B_MD5`/`B_SIZE` ci-dessus — ne jamais deviner depuis le runbook).
- Ordre **BA** (B = candidat, A = référence `c36ba73b`/`unversioned`) :
  le candidat passe en premier, la référence restaure ensuite ; une
  session de 2 manches ≈380–480 s dans la même prise de verrou.
- **Sans `--probe frames-hist`** (sonde absente, voir ci-dessus) et sans
  `--require-aa` (format mécanisme : le compteur du levier juge en une
  session).
- Captures **t0/t30/t60 obligatoires** : le script fair les prend
  automatiquement pendant la marche mesurée 60 s de chaque manche
  (`$OUT/{A,B}/t0.png|t30.png|t60.png`, montage `shoot` `t0`→`sleep 30`
  →`t30`→`sleep 30`→`t60`).

## Verdict de fidélité (superviseur : captures obligatoires pour nopace)

`nopace` supprime le pacing 59,94 Hz : risque d'**à-coups visibles** et
de **tearing** (intervalles irréguliers), documenté au JSON
(`ARTIFACTS-INDEX` : « tearing à documenter »). Les captures t0/t30/t60
des deux manches doivent être comparées à la référence **avant** tout
verdict adopte/rejete :

```sh
python3 /root/Dev/ps3/xbox-proof/scripts/xbox-capture-diff.py \
  --a <OUT_A> --b <OUT_B> --out capture-diff.md [--json r.json]
```

- Rapport par paire (PSNR/RMSE/MAE, % pixels différents, blocs 16×16
  divergents, détection noir/magenta) ; verdicts du tool :
  `identique` (RMSE=0), `acceptable` (PSNR ≥35 dB, RMSE ≤8), `divergent`
  (PSNR <25 dB / RMSE >20 / >10 % pixels différents / magenta ≥0,5 % /
  noir ≥90 %).
- **Fidélité** : runtime seulement, jamais le rendu — mêmes flips,
  mêmes draws (`draws/flip` contrôle, jamais motif d'invalidité).
  `divergent` aux captures ⇒ session invalide pour adoption (le palier
  visuel ne passe pas), même si le mécanisme marche ; `acceptable`/
  `identique` ⇒ fidélité OK, le verdict se joue sur le compteur.
- Le tearing est un risque d'**intervalles irréguliers** entre images,
  pas seulement une différence pixel : le verdict de fidélité doit
  noter explicitement l'irrégularité (`nopace grid_us p50/max` + buckets
  d'intervalles) en plus du diff d'images statiques.

## Ce que la session prouve

| Issue | Lecture |
|---|---|
| **Les ≥4 vb chutent** (buckets `gap >50 ms`/`≥50 ms` ↓ en manche B vs A, `nopace waits=0` confirmé au log) | **Le tick est bien la cause** : l'image prête attendait la grille 59,94 Hz ; sans attente, elle sort immédiatement. `STALL-TIMING` confirmé, levier `nopace` adopte-able sous réserve fidélité captures. |
| **`nopace` actif mais ≥4 vb inchangés** (`waits=0`, `presents` comptés, buckets inchangés) | **L'hypothèse tombe** : l'attente de grille n'est pas la cause ; les stalls ≥4 vb viennent d'ailleurs (GPU/present, submit), le levier est disculpé et retiré de la pile. |
| `nopace:` absent du log B ou `waits>0` inexpliqué | Levée non prouvée (kill-switch, build_id ≠ `nopace-2342`, ou `PS3BASE_NOPACE=0`) ⇒ session invalide, pas un verdict mécanisme. |

Compteur qui juge : `nopace: presents=N waits=N grid_us p50=… max=…`
(toutes les 600 presents) — `waits=0` exigé en manche B, `grid_us`
résiduel rapporté à titre de contrôle. `wait_ms` (lignes `framebudget`)
absent de cette DLL ⇒ `n/a`, jamais estimé ; le juge reste le compteur
`nopace` + les buckets ≥50 ms.

## Ce qui invalide

- `PS3BASE_NOPACE`/`nopace: presents=` absents du log B, `waits>0`
  inexpliqué, ou build-id déployé ≠ `nopace-2342` ⇒ invalide (levée non
  prouvée).
- Captures t0/t30/t60 `divergent` selon `xbox-capture-diff.py` (tearing/
  à-coups visibles) ⇒ invalide pour adoption, même avec mécanisme prouvé.
- `draws/flip` divergent >25 % (alerte, jamais motif d'invalidité) ou
  `DEVICE LOST`/crash ⇒ invalide.
- Restauration `c36ba73b` non prouvée (exit 3) ou coquille Grove sale
  ⇒ invalide.

## Règle de tour (rappel)

GTA seulement après une autre équipe (LEGO/forge a pris la console et
rendu `free` depuis la dernière session GTA) **ou** 5 min de console
libre (`TURN-RULES.md`, garde `scripts/xbox-turn-guard.sh` avant verrou
`flock` et tout contact console/SMB). Jamais de `console-turn-override`,
aucun retry/`flock` bouclé, aucune rafle du tour : refus tracé dans
`console-events.log`, arrêt propre.

**Garde-fous** : aucun run dans cette préparation ; flux SMB seuls,
rien >50 Mo sur noext, aucun `http.server` ; fidélité runtime seulement,
jamais le rendu (retirer des draws = étude seule sans accord de Maxime).

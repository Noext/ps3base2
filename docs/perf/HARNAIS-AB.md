# Harnais A/B du banc perf-draws

`tools/perf_draws_ab.sh` + `tools/perf_draws_ab.py`. Mesure entrelacée de
binaires de rejeu de draws, **sans build de moteur** : le harnais ne compile
rien, il exécute des binaires déjà présents et ne tue aucun processus.

## Ce qu'il fait

- tourniquet `A B A B ...` (ou `A B / B A ...` avec `--alternate`) dans un seul
  bac GPU, chaque invocation avec son propre `PS3BASE_DRAW_REPLAY_CSV` et son
  log ;
- rep 0 de chaque invocation jetée (froide) ; médiane des reps chaudes pour
  p50/p95 µs/draw, µs/draw total et la ventilation par étape ;
- ratio vs la référence ;
- compteurs lus dans le log : `pipelines created`, `bgcrea`, `wtex`, erreurs
  wgpu, première erreur, code de retour ;
- bruit A/A automatique quand deux étiquettes pointent le même SHA256 :
  ratios appariés `(cycle, rep)`, médiane, IC95 bootstrap, min/max, n ;
- échantillon d'horloge GPU (`pp_dpm_sclk`, lecture seule) pour attribuer le
  bruit DPM.

## Prérequis (bac Harbor GPU)

- deux binaires exécutables et la capture ;
- `DISPLAY=:0`, `WAYLAND_DISPLAY=wayland-harbor`,
  `XDG_RUNTIME_DIR=/run/harbor-display`, `LD_LIBRARY_PATH=/workspace/wgpu/lib`
  (posés par défaut par le harnais s'ils manquent) ;
- les deux fichiers du harnais dans le **même répertoire** ;
- aucun `ps3base*`, `replay*` ou `run-gta*` actif : sinon le harnais refuse
  (`--allow-busy` pour mesurer quand même, à ses risques). Il ne tue rien.

Copier les deux fichiers dans le bac (`sandbox_write_file`, `scp` si les clés
de l'opérateur sont enregistrées, ou tout autre moyen), puis `chmod +x`.

## Validation A/A — **à exécuter quand le bac est libre**

```sh
cd /workspace
./perf_draws_ab.sh --out /workspace/ab-aa \
  --capture /workspace/capture-cutscene.gta \
  --reps 6 --cycles 10 --alternate --ref A \
  --bin A=/workspace/ps3base-base --bin A2=/workspace/ps3base-base
```

Les deux étiquettes pointent le même binaire : le harnais détecte le SHA256
commun et imprime la section « Bruit A/A » avec l'IC95 du ratio. Lecture
attendue : `×réf p50` proche de 1,000 et l'IC95 qui contient 1,000.

## A/B

```sh
cd /workspace
./perf_draws_ab.sh --out /workspace/ab-base-cand \
  --capture /workspace/capture-cutscene.gta \
  --reps 5 --cycles 6 --alternate --ref base \
  --bin base=/workspace/ps3base-base --bin cand=/workspace/ps3base-v2
```

`--alternate` est recommandé : le tournoi strict `A B A B` laisse un biais de
position (B toujours après A dans le tour). Sans lui, l'ordre par défaut reste
`A B A B`, conforme à la demande.

Options : `--reps N` (reps internes, défaut 5), `--cycles N` (tours, défaut 1),
`--ref`, `--out`, `--workdir` (défaut `/workspace/perf-src` s'il existe),
`--timeout` (défaut 900 s), `--env K=V` (répétable), `--force`,
`--allow-busy`.

## Sorties

`--out` contient :

| fichier | contenu |
|---|---|
| `ab.md` | tableaux Markdown (aussi sur stdout) |
| `ab_summary.csv` | une ligne par binaire : p50/p95/total, ratios, CV, sclk, étapes, compteurs |
| `ab_reps.csv` | chaque répétition chaude (label, cycle, rep, draws, métriques) |
| `noise.csv` | ratios appariés des binaires de même SHA256 |
| `manifest.tsv` | une ligne par invocation (ordre réel, rc, horodatage, charge, horloge) |
| `bins.tsv` | chemin, realpath, SHA256, taille de chaque binaire |
| `runs/*.csv`, `runs/*.log`, `runs/*.sclk` | CSV/log/échantillons d'horloge bruts |

La ventilation par étape reprend telles quelles les colonnes du rejeu :
`draw`, `pre`, `bind`, `uniform`, `units`, `upload`, `key`, `set`, `present`
(µs/draw). `pipelines` est la médiane des valeurs `created` des lignes
`counters:` (avec min–max entre parenthèses si elles varient) ; `bgcrea` et
`wtex` sont le maximum des fenêtres `appels/trame:` ; `err` est le maximum des
compteurs `errors` observés (`first` si une première erreur est journalisée,
`rc≠0` si une invocation a échoué).

## Méthode

- Le tourniquet met les deux binaires dans le même bac et la même minute ; les
  CSV distincts empêchent tout écrasement.
- La rep 0 est froide (premiers uploads de textures) : elle est exclue de
  chaque invocation. Les statistiques sont des médianes sur les reps chaudes,
  toutes invocations confondues.
- Le bruit A/A est calculé sur les ratios **appariés** de même `(cycle, rep)`,
  pas sur la différence des médianes : c'est l'estimateur qui reste valide si
  l'horloge GPU dérive pendant la session.
- `--alternate` alterne l'ordre aux tours impairs pour annuler un biais de
  position ; il ne corrige pas une dérive de charge.

## Limites

- **GPU partagé** : la RX 6600 est utilisée par plusieurs bacs ; le sysfs est
  en lecture seule, donc le harnais ne peut pas forcer un niveau DPM. Une
  mesure concurrente (build, autre rejeu) pollue le résultat. Le garde-fou
  `ps3base*`/`replay*`/`run-gta*` refuse de démarrer dans ce cas, mais il ne
  voit pas les autres conteneurs.
- Le bruit par répétition est élevé sous charge (demi-étendue observée
  ±13–38 % pendant une mesure concurrente). Le ratio de médianes peut dériver
  de plusieurs pour cent entre deux sessions même en A/A : ne conclure sur un
  écart < 5–10 % qu'après plusieurs sessions ou un bac calme, et toujours
  regarder l'IC95 de `noise.csv`.
- `pipelines created` n'est pas déterministe d'un processus à l'autre pour un
  même binaire (145–205 observés) : compteur indicatif, pas critère.
- Le harnais ne vérifie pas la provenance des binaires au-delà du SHA256, ni
  que la capture contient bien le même nombre de draws (le log le donne).
- Pas de build : un binaire absent ou non exécutable est refusé au départ.

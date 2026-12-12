# Xbox — cross-check indépendant A/B (`tools/xbox_ab_crosscheck.py`)

Second analyseur des logs `ps3base.log`, écrit **sans réutiliser**
`scripts/xbox-metrics.py` : parser et méthodes différents, pour recouper le
verdict de la session A/B plutôt que le répéter. Lecture seule (aucun
contact console). Sorties JSON + Markdown, deltas B−A et IC bootstrap 95 %.

## Formules (choix indépendants, assumés)

| bloc | ici (`xbox_ab_crosscheck`) | `xbox-metrics.py` |
|---|---|---|
| fenêtre | ancrée sur la **dernière** ligne `vpad file: ly-` du log : `t_inj + at + 5,0 … t_inj + at + for` (62 s nominal), intersectée avec l'étendue des flips observés | `--start/--end` explicites, sinon dernières N s avant le dernier flip ; +5,20/+62,20 codés |
| fps | **pondéré par la durée** : `Δcompteur / durée_effective` ; compagnon = médiane des taux d'intervalle | moyenne pondérée par le temps des fps instantanés par intervalle |
| intervalles | espacement **de bloc** `dt/Δcompteur` pour tous les blocs ; p50/p95 type-7 ; buckets vb = `round(ms/16,683)` min 1 | seuls les intervalles `Δ=1` entrent en p50/p95, repli bloc-average sinon |
| vblanks/flip | moyenne **pondérée par les flips** des lignes sonde 5 s (`Σ flips·vb/flips`) | médiane des lignes sonde |
| drawprof2 | p50/p95 **pondérés par les draws** (poids = incrément du compteur cumulatif de la ligne) | médiane non pondérée des valeurs émises |
| ledger | moyennes pondérées par `for N draws` (window, in-draw, outside) | compté via slowframe/renderer seulement |
| slowframes / gels | comptés **tels qu'émis**, sans déduplication inter-sources | dédup slowframe/`worst`/gap (même durée ±1 ms / 6 s) |
| erreurs | `DEVICE LOST`, segfault/assert/crash dans la fenêtre | `DEVICE LOST` seul |

Bootstrap : rééchantillonnage indépendant des lignes (flips triées par t,
drawprof2 avec leurs poids), 1000 itérations (`--bootstrap N`), IC
percentile 2,5–97,5 de `stat(B) − stat(A)` ; fps recalculé par compteur sur
la même durée effective.

## Appariement draws/flip (`--match-draws PCT`, défaut 10)

Les fenêtres brutes A/B peuvent différer en charge (`draws/flip`) — ex.
V10 : ratio 0,880 (−12 %), rejeté comme incomparable — ce qui rend le
gain fps ambigu. Par défaut, la fenêtre effective est découpée en
sous-fenêtres pleines de 5 s (`--match-chunk-s`), flips/draws par
interpolation linéaire des compteurs cumulatifs (drawprof2, sinon
`counters:`), et les sous-fenêtres sont appariées par couplage biparti
maximum (Kuhn) sous contrainte `|draws/flip B − A| ≤ PCT % · draws/flip A`
(préférence à l voisin temporel). Le verdict, les deltas fps et la
couverture sont ceux des **paires retenues** (`verdict_matched`,
`match_draws` en JSON ; brut conservé en `verdict_raw`/`*_raw`). Aucune
paire ⇒ verdict `invalide` bloquant. `--match-draws 0` désactive.

Vérifié (lecture seule, aucun run) : V10/precreate-session — brut
+4,17 % (adopte) → apparié **−0,36 % (neutre)**, 10/11 paires,
couverture 87,7 % des deux côtés ; session-precreate1711b — 8 paires,
71–72 %, −14,5 % apparié (brut −15,6 %) ; bindlayout-session — 11 paires,
96,5 %, −0,49 % apparié (brut −4,35 %) ; synthétiques — +10,00 % apparié
sur charge identique, `invalide` sur charge ×3 sans paire.

## Limites

- Les flips agrégés (~60 trames/ligne sur les logs Xbox) donnent des
  **espacements de bloc**, pas des intervalles par trame : p50/p95 et
  buckets vb sont alors des moyennes de blocs (les deux outils convergent
  ici, voir ci-dessous). Sans ligne `ly-`, fenêtre = étendue des flips
  (avertissement émis).
- Lignes tronquées (extraits `evidence/…-extract.md`, 240 car.) : le
  parser à expressions tolère la coupure tant que les champs-clés
  précèdent la troncature ; les compteurs cumulatif en fin de ligne
  (drawprof2) peuvent manquer → log résumé, verdict dégradé.
- `frame: flip` (diagnostic 1280×720, 1 ligne au boot) n'est **pas** un
  compteur : compté à part (`frame_flip_lines`), jamais mélangé aux flips.
- Seuil de verdict : mêmes seuils protocole (fps ≥ +2 % → adopté,
  ≤ −2 % → rejeté), appliqués aux statistiques **pondérées** ci-dessus ;
  erreur/crash ou build-id identiques ⇒ rejeté/invalide.

## Tests (synthétiques vérifiés à la main + réels)

- Synthétiques (`/tmp/opencode/xcheck/synth{A,B,C}.log`, générateur
  `gen_synth.py`) : A = 30 fps exacts, 1710 flips, 100 % 2 vb, sonde
  alternante 2,00/2,50 ⇒ moyenne pondérée 2,25 attendu (2,227 lu : la
  dernière ligne sonde tombe hors fenêtre de 57 s — écart expliqué, pas
  un bug) ; B = 33 fps ⇒ apparié **+10,00 %**, IC bootstrap fps
  `[2,93, 3,09]`, verdict *adopte*. C = compteurs agrégés (Δ=60) +
  `DEVICE LOST` ⇒ 30,0 fps, 1 erreur comptée, intervalles de bloc.
- Réel B (`bindlayout-session/B/ps3base.log`, `ly-` à 86,638 s) vs
  `xbox-metrics.py --start 91,838 --end 148,838` : flips identiques (1320,
  23 lignes), p50/p95 intervalles identiques (39,318/42,852, source
  *block_average* des deux côtés — la convergence est attendue sur log
  agrégé), même `draws` delta (1 470 000), 0 slowframe >500 ms, 0 erreur.
  **Écarts attendus et observés** : fps 23,158 (pondéré durée effective
  57,0 s) vs 25,245 (moyenne pondérée temps, durée effective 52,287 s —
  la fenêtre de `xbox-metrics` démarre au premier flip post-`ly-`) ;
  mirror p50 **pondéré draws = 17 µs** vs **médiane lignes = 15 µs**
  (les lignes tardives à 19 µs portent plus de draws) ;
  vblanks/flip pondéré 2,429 vs médiane 2,38. Aucun de ces écarts
  n'inverse le verdict : seuls fps pondéré et effet fenêtre diffèrent.
- Extrait tronqué `xbox-probe-ps3base-extract.md` (40 lignes) : se parse
  sans crash (bug `win()`/ledger corrigé grâce à lui) ; fenêtre
  91,898→148,898 s, ledger lu (window 32,0 ms pondéré sur l'extrait),
  fps `None` (1 seule ligne flip dans l'extrait) — comportement voulu.

## Usage après session

```sh
cd <worktree perf-final>
python3 tools/xbox_ab_crosscheck.py --paired A/ps3base.log B/ps3base.log \
    --match-draws 10 --markdown --out crosscheck.json
python3 tools/xbox_ab_crosscheck.py B/ps3base.log --json   # log unique
```

`scripts/xbox-session-verdict.sh` passe `--match-draws ${XV_MATCH_DRAWS:-10}`
par défaut et fait remonter l'invalidité (0 paire) dans son verdict.

Comparer `verdict_crosscheck` à `verdict.json` de `xbox-metrics.py` :
accord ⇒ verdict robuste ; désaccord ⇒ relire les écarts ci-dessus
(fenêtre effective, pondération drawprof2, moyenne sonde pondérée) avant
de conclure. Ne jamais utiliser seul pour adopter.

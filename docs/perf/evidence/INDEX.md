# Pack de preuves reproductibles — `perf-draws`

Branche `perf-draws` (worktree `ps3base2/.agents/worktrees/perf-final`),
HEAD au moment du pack : `b8d483f2` (12/12/2026). Aucun binaire, aucune
donnée de jeu, aucune clé/licence/EBOOT : que des CSV/md de mesure, un
extrait de log et des captures réduites (< 200 Ko, ≤ 640 px).

## Contenu

| Fichier | Preuve | Source (branche / commit / bac) | Commande qui l'a produite |
|---|---|---|---|
| `ab_summary.csv` | A/B Linux RADV : base p50 13,50 µs vs v3 7,88 µs (×0,584), p95 ×0,699 ; pipelines 147→68, bgcrea 955→0 | bac Harbor GPU (nom non retrouvable au 12/12 : bacs ouverts sans les deux binaires), `/tmp/opencode/ab-final/` ; harnais `tools/perf_draws_ab.sh` (branche `perf/abharness` `ae16eacf`, intégré `293a027e`) | commande : `./perf_draws_ab.sh --capture capture-cutscene.gta --reps 6 --cycles 8 --alternate --ref base --bin base=/workspace/ps3base-base --bin cand=/workspace/ps3base-v3` (détail dans `docs/perf/HARNAIS-AB.md`) |
| `d3d12_summary.csv` | D3D12 VM (RYZEN9-VM, RX 6600) : base p50 ~25 µs vs v3 ~11,5 µs (×2,17), 12 lignes de reps | `/tmp/opencode/vm-repro/` ; binaires `perf-replay-base.exe`/`perf-replay-v3.exe` (md5 dans `d3d12_tableau.md`) | rejeu `PS3BASE_DRAW_REPLAY` ×3 reps ×4 frames, ordre base/v3/base/v3 (cf. `d3d12_tableau.md`) |
| `d3d12_tableau.md` | détail par run + compteurs d'appels v3 (4,479 appels/draw, `create_bind` 961) | `/tmp/opencode/vm-repro/tableau.md` | (même campagne ci-dessus) |
| `xbox_ref_metrics.csv` / `.md` | référence console Xbox : fps avg 26,37 (min/max 24,41/29,27), 0 SPIKE > 500 ms, 0 gel, fenêtre 114,085→168,694 s | DLL réf `c36ba73b` (md5 lu console), session `run2-ref` ; copié dans `/tmp/opencode/xbox-proof/ref-mesure/` | `python3 /tmp/opencode/xbox-metrics.py ps3base.log --start 112.83 --end 169.83` (même outil pour réf et optimisée) |
| `xbox_ref_log_extract.md` | extrait < 200 lignes : `vpad file`, `build: id`, `SPIKE`, `slowframe`, `pipelines created`, `bgcrea` | `/tmp/opencode/xbox-proof/ref-mesure/ps3base.log` (42 641 lignes, md5 `aab20720…`) | `grep -E 'vpad file\|build: id\|SPIKE\|slowframe\|pipelines created\|bgcrea'` borné à la fenêtre de marche |
| `ref-t0.jpg` / `ref-t30.jpg` / `ref-t60.jpg` | captures t=0/30/60 s de la session de référence, redimensionnées 640×360 JPEG q80 (46-48 Ko) | `/tmp/opencode/xbox-proof/ref-mesure/t{0,30,60}.png` (1920×1080, 1,7 Mo) | `convert tN.png -resize 640x -quality 80 ref-tN.jpg` |

## Mouvement (recalculé le 12/12, même définition que le runner)

Définition (cf. `/tmp/opencode/xbox-proof/gta-run.sh`, fonction `pixdiff`) :
zones HUD exclues (bandeau bas 12 %, coin haut-gauche), pixel « différent » si
`|ΔR|+|ΔG|+|ΔB| > 30`.

- **t0 → t30 : 66,84 %** (1 132 007 / 1 693 632 px) — mouvement confirmé.
- **t30 → t60 : 9,77 %** (165 495 / 1 693 632 px) — scène quasi figée :
  CJ bloqué contre une grille en fin de trajet (note déjà au
  `docs/perf/RAPPORT-FINAL.md` §5bis), pas une panne d'entrée.

## Ce qui manque — session optimisée (en cours au 12/12 12:05)

La session Xbox **optimisée** (`perfdraws-d3-1054`, DLL
`/tmp/opencode/uwp-perfdraws/ps3base_uwp-stripped.dll`, md5
`71f0241769d5c43ca7bda4d42c12d155`) tourne toujours : au moment du pack,
`run2-new/nav.log` n'a que les étapes de navigation (cross jusqu'à
`draws > 1 M`), **aucune capture t0/t30/t60, aucun `metrics.*`**. Dès
qu'elle produit `metrics.csv/.md` et ses captures, ajouter au pack :
`xbox_opt_metrics.csv/md`, `opt-t{0,30,60}.jpg` et les % de mouvement
recalculés avec la même `pixdiff`. Protocole :
`/tmp/opencode/xbox-proof/PROTOCOLE-OPTIMISEE.md` (même trajet
`ly-@0.20:62`, même fenêtre que la réf).

## Vérification

```sh
cd docs/perf/evidence
find . -type f -size +2M -print          # doit être vide
grep -riE 'eboot|BEGIN.*PRIVATE KEY|\.gta|\.elf' . || true   # clés/données de jeu : rien
identify ref-t0.jpg ref-t30.jpg ref-t60.jpg                 # ≤ 640 px, < 200 Ko
```

Chemins cités vérifiés existants le 12/12 : `/tmp/opencode/ab-final/`,
`/tmp/opencode/vm-repro/`, `/tmp/opencode/xbox-proof/ref-mesure/`,
`/tmp/opencode/xbox-proof/run2-new/` (partiel), `/tmp/opencode/xbox-metrics.py`,
`tools/perf_draws_ab.sh` (branche `perf-draws`, `293a027e`).

# VARIANT-MIRRORPIPEPRE — pile mirror-lite + pipepre (build only, aucun run)

Branche `perf/mirrorpipepre` depuis `76ae9448` (= `c36ba73b`), HEAD `e85c7f4f` :
empilement de **`mirror-lite`** (seul acquis prouvé, draw −4,29 ms) et de
**`pipepre`** (memo pipeline avant les gardes d'entrée, ≤0,12 ms/image attendus),
avec l'histogramme portable (sentinelle `sessionframes` seule). Aucun run,
aucune console pour cette variante.

## Composition (ordre, commits source → commits pile)

| Leviers | Source | Pile (`perf/mirrorpipepre`) | Kill-switch |
|---|---|---|---|
| fiche mirror-lite-hist | `9221d290` | `1d9b5eb5` (1 fichier doc) | — |
| `mirror-lite` + hist portable (−4,29 ms prouvé) | `bdc566d7` | `ec6f9438` | `PS3BASE_MIRROR_LITE*` (6 lots) |
| `pipepre` (memo avant gardes) | `b89560ad` | `7c8cd104` | `PS3BASE_PIPEPRE=0` |
| hist portable sur pipepre (déjà dans `ec6f9438`) | `9c4327ed` | `e85c7f4f` (commentaires seuls) | sentinelle `sessionframes` |

État NAS au moment de l'empilage : `pipepre-*` **absent** du NAS
(`xbox-nas-verify.py pipepre` / `pipepre-0016` → `ABSENT`, exit 2 ; la file
`XBOX-TEST-QUEUE.md` du 13/12 08:14 le classe « Hors file »). Le code `pipepre`
existe en revanche (`perf/pipepre` @`9c4327ed`, poussé sur `origin`) : la pile
a cherry-pické ce code, pas une DLL. Un autre agent construit `pipepre` seul sur
le bac `gta-pipepre-0814` (`pipepre-0820` en cache CMake au relevé) — aucun
fichier partagé, aucun conflit : deux artefacts distincts.

## Résolution des conflits (2 fichiers touchés, 1 seul fichier en conflit)

`runtime/src/gpu/wgpu_backend.cpp` uniquement, deux zones :

1. **`pipeline_for`** (entrée) : le bloc d'entrée mirror-lite (cache des mots
   SPIR-V + garde `mirror_probes_on`) et le bloc d'entrée pipepre (clé construite
   avant les gardes) se recouvrent. Résolution : le test memo PIPEPRE passe
   **en premier** (après la construction de la clé, code inchangé champ par
   champ) ; sur miss (ou kill-switch off) le bloc mirror-lite est rejoué
   **verbatim** — mêmes deux `g_*_words.count`, même garde gatée
   `mirror_probes_on` — puis le chemin historique `g.pipe_memo` rejoué intact.
   Kill-switch `PS3BASE_PIPEPRE=0` : aucun hit compté, chemin `76ae9448`
   octet pour octet (compteurs `0/0/0` assertés par le code).
2. **`bind_for`** (fenêtre 5000 draws) : `ml_emit_window()` (mirrorlite) et le
   bloc `pipepre:` se recouvrent. Résolution : les deux émissions coexistent,
   dans cet ordre — `mirrorlite:` puis `pipepre:`.
3. **`stageu_flush` / submit** (cherry-pick `9c4327ed`) : commentaires
   redondants entre les deux ports hist ; le texte HEAD (déjà adapté à la
   double voie StageU de mirror-lite) est conservé. Aucun code ajouté.

Diff net de la pile vs `ec6f9438` (mirror-lite seul) : **1 fichier,
+72/−10 lignes** — exactement le diff `b89560ad` adapté (déplacement du bloc
d'entrée + émission `pipepre:`). Diff vs `9c4327ed` : les lots mirror-lite.

## Kill-switches / repli

- `PS3BASE_PIPEPRE=0` = `76ae9448` exact pour le levier pipepre (memo après les
  gardes, aucun compteur).
- `PS3BASE_MIRROR_LITE=0` (+ lots `_BGKEY/_BE/_STAGEU/_PROBES/_DUMMY/_CLOCKS/
  _MISC/_COUNTERS`) = historique exact `76ae9448` pour mirror-lite.
- Les deux à 0 = `76ae9448` en comportement pour le rendu ; l'histogramme
  portable reste inerte sans sentinelle `LocalState\sessionframes`
  (1 branche/hook).

## Artefact déposé

`_candidates/gta/mirrorpipepre-0822.dll` (63 610 880 o, md5
`ad032ad00d9ed74716d2d99605ae881e`, relu en flux NAS = bac) +
`mirrorpipepre-0822.json` (4 039 o, md5 `b9cf07382566fd41e058f5ff223b08e5`,
relu en flux NAS = local).
Build-id `mirrorpipepre-0822`, `PS3BASE_BUILD_ID=mirrorpipepre-0822`.

Bac neuf `gta-mirrorpipepre-0822` (`sbx_5bsz5yvt7u`, xlarge r730, template
`ps3-native`, toolchain POSIX installée dans le bac : cmake 3.31.6, ninja
1.12.1, gcc/g++ 14-posix). Code amené par `git clone` direct GitHub `origin`
public `perf/mirrorpipepre` @`e85c7f4f` (branche poussée — aucun
bundle/archive >50 Mo sur noext). Recette corrigée POSIX :
`cmake/toolchain-posix.cmake` explicite (md5 `8374f61c…`), `poll_wait.h`
build-local (md5 `d213cbd5…`) copié dans `runtime/include/runtime/`,
`out-gta` + wgpu repris du bac témoin `gta-pipepre-0814` via liens signés
`sandbox_repo_serve`/`sandbox_fetch` (archives `8a758357…`/`5c5d6b98…`,
`libwgpu_native.dll.a` `a456e069…` vérifié des deux côtés), cibles explicites
`PS3BASE_GENERATED_DIR=out-gta/ppu`, `GOWA_SPU_GENERATED_DIR=out-gta/spu`,
`PS3BASE_SPU_NATIVE_GEN_DIR=out-gta/gen/spu`, cible unique `ps3base_uwp`,
`RelWithDebInfo`, `EXPORT_GATE=OFF`, `-j8`, strip.

Préflight `--profile gta` : `VERDICT: OK` (12 DLL importées == référence,
`KERNEL32=77`, `WINMM=1`, exports 6/6, `wgpu_native=51`, build-id exact à
l'ancre, delta PE = 0) — `dll-preflight.py` rc=0. Chaînes ASCII : `mirrorlite:`
×1, `pipepre:` ×1, `memo_hits=` ×2, `atomics_saved=` ×1,
`PS3BASE_MIRROR_LITE` ×9, `PS3BASE_PIPEPRE` ×1, `sessionframes` ×3 (+1 UTF-16LE),
`GOWA_FRAMES_HIST` ×3 (+1 UTF-16LE), `sessionframes armed` ×2,
`mirrorpipepre-0822` ×1.

`scripts/xbox-nas-verify.py mirrorpipepre-0822` (flux SMB `get … /dev/stdout`,
aucune copie locale, aucun run) → **ARMABLE** : md5 NAS `ad032ad0…` = bac,
taille 63 610 880 conforme, sentinelles SF+/GOWA+/ARM+, compteurs 4/4
(`pipepre:`, `PS3BASE_PIPEPRE`, build-id, préfixe JSON). Dépôt par
`smbclient put` en flux `/dev/stdin` (DLL et JSON) — aucun lien signé pour
l'écriture NAS.

## Critère de preuve (session, à venir — ne pas lancer ici)

Piloté par le superviseur, bras A = `mirror-lite-hist-0452` (md5
`e9844786ee6b70f277859a64b62103d0`, seul acquis, relu flux ARMABLE le 13/12),
bras B = `mirrorpipepre-0822` ci-dessus, `--probe frames-hist`, ABBA
(`BUDGET=960`, sinon `BA`/`BUDGET=480`), fenêtre `ly-@0.20:25`
(`CHARGE_BAND=999` ±10 %) :

- **Δgap apparié ±10 %** (`xbox-vb-dist.py --match-draws 10` /
  `xbox-load-adjusted.py`, jamais brut ; IC95 Newcombe < 0 exigé) —
  verdict principal ; cohérence `|%(A1)−%(A2)| > 5 pts` → session instable,
  verdict invalide.
- **Δ≥3 vb < 0 et Δ≥4 vb non dégradé** (appariés/ajustés) ; `Δdraw` et
  `Δµs/draw` en mécanisme seulement (`xbox-record-delta.py`,
  `xbox-ms-per-draw.py`) — jamais le verdict.
- **Pixel identique obligatoire** : captures t0/t30/t60 par bras +
  `xbox-capture-diff.py`, aucune différence tolérée (`diff=0`) ;
  `DEVICE_LOST` = 0 sur les 4 manches ; restauration `c36ba73b` prouvée.
- Armement à vérifier avant tout verdict : lignes `mirrorlite:` **et**
  `pipepre:` présentes dans `ps3base.log`, `sessionframes armed`,
  `frames.bin` + `frametimeline.csv` produits (sinon manche invalide).

## Abandon du levier pipepre

**Abandonner `pipepre` si `atomics_saved=0` sur des fenêtres où
`memo_hits>0`** — le levier n'est alors pas exercé (le memo ne sert jamais en
amont des gardes) et tout Δgap mesuré serait du bruit mirror-lite ou de
session, pas du levier. Même abandon si `pipepre:` est absent des logs alors
que `mirrorlite:` est présent (bloc de fenêtre non atteint = build non armé).
À l'inverse, `atomics_saved>0` avec `memo_hits` stable valide le mécanisme ;
le verdict reste le Δgap apparié ci-dessus (gain attendu ≤0,12 ms/image,
donc Δgap peut rester dans le bruit — un `pipepre:` actif sans effet gap
significatif se classe « neutre », pas « acquis »).

## Risque

Équivalence image : PIPEPRE ne change ni la clé, ni l'ordre des générations,
ni les draws — seul l'ordre des tests d'entrée change, et un hit implique un
couple déjà créé dont les mots SPIR-V sont déjà cachés (argument `b89560ad`,
revérifié dans la résolution : le cache des mots reste exécuté sur miss memo,
`precreate_planned` ne s'exécute que depuis `pipeline_for`). Invalidation du
memo inchangée (raz au seul clear du cache pipelines, test `g.pipe_memo &&`
conservé). Mirror-lite : équivalence documentée par lot dans
`VARIANT-MIRROR-LITE-HIST.md`. Aucun run, aucune console pour cette variante.

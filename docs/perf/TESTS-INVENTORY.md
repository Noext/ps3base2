# TESTS-INVENTORY — inventaire, aucun run

Recensement statique (fichiers + docs/commits), 2026-12-13. Aucun test
rejoué : « ✓ doc » = 0 échec documenté au commit d'ajout. B=`ps3base2/scripts`,
X=`xbox-proof/scripts`, BX*=copies divergentes. Tous : fixtures synthétiques,
aucune console, aucun `http.server`, fichiers <50 Mo purgés.

| Test | Dépôt | Cat. | Vert |
|---|---|---|---|---|
| `test_grove_preflight.sh` (~27 cas, Grove.exe md5 flux, dry-runs, `presentmode` gta-unif) | BX | S+P | — |
| `test_mirrorphases_report.py` (4 cas, résidu/cohérence `--check`) | X | O | — |
| `test_xbox_capture_diff.py` (~8 PASS, PSNR/blocs/JPEG) | X | O | — |
| `test_xbox_drawcost.py` (15 `check()`, µs/ms-per-draw, n requis) | B | O | — |
| `test_xbox_drawgroups.py` (56 doc / 21 `check()`, 2 formats, marges) | B | O | ✓ doc |
| `test_xbox_fair_ab_a_override.sh` (~33 cas, override bras A, restauration) | BX | S | — |
| `test_xbox_fair_ab_same_id.sh` (20 cas, `FAIR_ALLOW_SAME_ID`, annexe variance) | BX | S | ✓ doc |
| `test_xbox_fair_charge_guard.sh` (47 doc / 69 stat., fenêtre 20 s, garde draws/flip) | BX | S | ✓ doc |
| `test_xbox_frustum_verdict.py` (9 cas, compteurs `frustumcull:` ON/OFF) | BX | O | ✓ doc |
| `test_xbox_hist_verify.py` (11 `check()`, DLL factices, codes 0/2/3) | B | O+P | — |
| `test_xbox_live_ab_session.sh` (~44 cas, live A/B, sentinelles ; B ajoute `finishgate`) | BX* | S | — |
| `test_xbox_load_adjusted.py` (9 `check()`, %≥3/≥4 vb ajustés @1000) | BX | O | — |
| `test_xbox_mirror_verify.py` (10 cas, `mirrorlite:` Δµs, verdict) | BX | O | ✓ doc |
| `test_xbox_nav_robust.sh` (~22 cas, nav retry cross puis restart) | BX | S | — |
| `test_xbox_objective_gate.py` (22 cas, gate images PASS/FAIL) | B | O | ✓ doc |
| `test_xbox_pixel_campaign.sh` (21 cas, campagne OFF/ON 200 captures) | B | S | ✓ doc |
| `test_xbox_pixel_proof.py` (12 cas, égalité stricte ≥200 paires) | B | O | ✓ doc |
| `test_xbox_queue_runner.sh` (28 cas doc, file factice, abort INEXPLOITABLE) | BX | S | ✓ doc |
| `test_xbox_session_detached.sh` (18 cas doc, factice 30 s, `setsid`) | BX | S | ✓ doc |
| `test_xbox_share_audit.sh` (~16 cas, faux `smbclient`, audit lecture seule) | BX | S+P | — |
| `test_xbox_turn_guard.sh` (39 cas doc, libre ≥300 s, fail-closed) | BX | S | ✓ doc |
| `test_xbox_two_boot_session.sh` (~30 cas, deux-boots, refus sonde absente) | BX | S | — |
| `test_xbox_vb_dist.py` (24 `check()`, Wilson/Newcombe, appariement draws) | B | O | — |
| `test_xbox_vb_saving_sim.py` (12 `check()`, grille gain ms/img) | B | O | — |
| `test_xbox_verdict_all.py` (12 cas, vb bruts/ajustés, pixel, sonde) | B | O | ✓ doc |

S=script bash, O=outil python, P=validation de partage/DLL en flux. Cas :
comptage statique (`check()`/`pass`/`run_case`), sauf « doc » revu en doc/commit ;
les boucles gonflent le réel — launchers à rejouer.

## Smoke pré-session (1 commande)

```bash
cd /root/Dev/ps3/moteur/ps3base2 && { git diff --name-only HEAD; git ls-files -m -o --exclude-standard; } | grep '\.sh$' | sort -u | xargs -r -n1 bash -n && bash scripts/test_xbox_turn_guard.sh && bash scripts/test_xbox_fair_charge_guard.sh && python3 scripts/xbox-hist-verify.py "${DLL:?}" && bash scripts/xbox-share-audit.sh
```

`bash -n` sur les `.sh` modifiés, tour + charge, `hist-verify` en flux
(`DLL` : chemin, `smb:_candidates/gta/<nom>.dll` ou `-`), audit en flux.
Échec = session refusée ; à figer en `scripts/pre-session-smoke.sh`.

## Obsolètes, divergences, manques

- X `live-ab` sans `finishgate_off` (B l'ajoute) : copie X obsolète pour ce
  levier ; `fair-ab-session.sh` diverge aussi (X=`c79ef84f…`, ref.
  `PRE-SESSION-CHECKLIST.md` ; B≠X) — resynchroniser avant session.
- `mirrorphases_report.py`/`xbox-capture-diff.py` absents de B (capture-diff
  seulement via `mirror-verify --pixels` ; preuve remplacée par
  `pixel-proof`). X `xbox-session-verdict.sh`/`xbox-two-session-check.sh` :
  sans test, remplacés par `verdict-all` (B).
- Sans aucun `test_*` : B `aa-variance`, `abba-report`, `live-phases`,
  `mechanism(-verdict)`, `ms-per-draw` (wrapper), `paired-slowframes`,
  `perframe-regression`, `record-delta`, `regime-check`, `spike-verdict`,
  `drive-vpad`, `mirror-lite-report`, `session-follow` ; X `metrics`,
  `objective-tracker`, `session-table`. Aucun lanceur unique ni CI.

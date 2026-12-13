# SMOKE — lanceur unique pré-session

Une commande, aucun run, aucune console au-delà du journal et du partage :

```bash
bash scripts/pre-session-smoke.sh --dll smb:_candidates/gta/<nom>.dll
```

Contrôles (OK/KO chacun, `GO` exit 0, `NO-GO` exit 1) :
(a) `bash -n` des `.sh` modifiés (`git diff` + fichiers non suivis) ;
(b) `test_xbox_turn_guard.sh` et `test_xbox_fair_charge_guard.sh` ;
(c) `xbox-hist-verify.py <DLL>` = ARMABLE (flux, exit 0) ;
(d) `xbox-share-audit.sh` exit 0 ;
(e) md5 de `/root/Dev/ps3/xbox-proof/scripts/xbox-fair-ab-session.sh`
    = `c79ef84f…` ;
(f) console libre ≥300 s (`xbox-turn-guard.sh` en `--dry-run`, journal seul).

`--owner lego|gta` fixe le tour de (f) (défaut `gta`). `--dry` : plan seul,
aucun contrôle exécuté, aucun réseau (exit 0).

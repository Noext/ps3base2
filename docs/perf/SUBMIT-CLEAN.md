# SUBMIT-CLEAN — soumettre GTA dans une fenêtre propre

Un run `gta_walk` n'est posté que si : console libre (ni `busy`, ni run d'un
autre jeu) ; aucun LEGO `queued`/`running`/`collecting` ; aucun
`aborted`/`failed` terminé depuis moins de 90 s ; file `xbox` uniquement
`gta` ; JSON candidat lisible sur le NAS.

Sinon `xbox-submit-clean.py` attend (GET seuls, 20 s, plafond 1800 s) sans
occuper de créneau, puis poste une fois : `gta_walk`, 480 s,
`probes.watchdog_identical=0`, `submitted_by=perf-gta` ; il imprime run id,
heure et état console, et journalise dans `/tmp/opencode/submits.log`.

```
scripts/xbox-submit-clean.py BUILD_ID --dry-run
scripts/xbox-submit-clean.py BUILD_ID
python3 scripts/xbox-submit-clean.py --selftest
```

**Indispensable** : même binaire, base A/A′/B = **29 / 249 / 56** pics
≥60 ms/min. 249 vient d'un run lancé sur deux LEGO abandonnés en collecte :
la fenêtre explique l'écart, pas le code.

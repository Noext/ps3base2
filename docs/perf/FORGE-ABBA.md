# forge-abba.sh — ABBA forge pas à pas

`scripts/forge-abba.sh submit <A|B|B2|A2>` fait exactement une action
puis rend la main ; il délègue l'HTTP à `forge-client.py` (un POST,
aucun retry), lit md5/taille/commit des JSON locaux
`_candidates/gta/*.json` et les épingle. Bras A `frames-hist-vb2-0838`,
bras B `mirror-vb2-0902`, `gta_drive`, 300 s, priorité 1, `perf-gta`.
Refus si un run de l'équipe est déjà actif ou si le même
build+scénario est non terminal ; chaque id est écrit dans
`forge-runs/abba-state.json`.

```sh
forge-abba.sh submit A --dry-run ; forge-abba.sh submit A
forge-abba.sh wait <id> ; forge-abba.sh download <id> ; forge-abba.sh status
```

Tests : `scripts/test_forge_abba.sh` (faux client, 9 cas).

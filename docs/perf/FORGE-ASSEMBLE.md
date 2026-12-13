# Forge → session ABBA

`scripts/forge-assemble-session.py --tag T --a1 ID --b1 ID --b2 ID --a2 ID`
assemble `forge-sessions/T/{A1,B1,B2,A2}/` depuis
`forge-runs/<id8>/` (`frames/frames.bin`, `logs/ps3base.log`,
`traces/frametimeline.csv`, `screenshots/`). Copies réelles, jamais de
lien dur vers le NAS. `session.json` (ids, build-ids, md5, scénario,
durées, verdicts forge) et `session.log` minimal sont écrits ; artefact
absent = « donnée absente », jamais inventé. `--force` écrase, sinon
exit 7 si dossier non vide.

Vérifié sur archives existantes (aucun artefact forge réel, aucune
console) : `xbox-vb-dist.py`, `xbox-gap-verdict.py`,
`xbox-load-adjusted.py`, `xbox-window-check.py`,
`xbox-session-verdict.sh` lisent la session assemblée ; sans
`frames.bin` : repli csv/log étiqueté, `indéterminée`/`n/a` sans crash ;
sans `mirrorlite:` : mécanisme `indéterminé`.

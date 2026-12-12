# `mirrorphases_report.py` — dépouillement post-session mirror

**Quoi.** `tools/mirrorphases_report.py` lit `mirrorphases.csv` et
`callperf.csv` d'une session sonde mirror et produit immédiatement le
tableau phase/µs/draw/% trié, les octets/appels par draw, les totaux
callperf/draw et un verdict — au lieu d'un dépouillement manuel.

Sources du format (vérifiées dans le code, pas de mémoire) : émission
`mph_write_row` / `call_perf_open` dans
`runtime/src/gpu/wgpu_backend.cpp` (branche `perf/mirror-phases`
@5f862751, reprise par la DLL sonde `probe-mirror-1439`, protocole
`docs/perf/XBOX-MIRROR-SESSION.md` §2–§5) ; lecture de référence des
mêmes champs dans `validate_probe` de
`scripts/xbox-mirror-probe-session.sh`.

**Usage**

```sh
python3 tools/mirrorphases_report.py --csv-dir <dossier-session> \
    [--json rep.json] [--markdown rep.md] [--check]
```

- `--csv-dir` : dossier contenant les CSV (défaut `.`) ; `--mirrorphases`/
  `--callperf`/`--log` explicites acceptés. `ps3base.log` est auto-détecté
  dans `--csv-dir` (il porte la cohérence).
- `--residual-max-pct PCT` : seuil résidu (défaut 1 %, même défaut que
  `RESIDUAL_MAX_PCT` du script de session).
- Exit : 0 OK ; 1 si `--check` et KO ; 2 usage/fichier absent. Sans
  `--check`, le rapport affiche KO sans bloquer.

**Ce que le rapport prouve.** Le gate `--check` rejoue les deux
critères d'exploitation du protocole (§5) : résidu mirror ≤ seuil sur
chaque ligne window/aggregate (`|residual_ns| / (total_us_draw × draws)`)
et cohérence callperf `OK` dans `ps3base.log` (somme des lignes CSV ==
globaux au dernier présent). Le tableau est pondéré par draws sur les
lignes window : dans le C++, `window` est le delta de la fenêtre 3 s
et `aggregate` le delta depuis la dernière fenêtre — une lecture
naïve de la seule ligne aggregate sous-compterait le régime. Les
sous-totaux `sub_uni`/`sub_upload` sont affichés dans `units`, jamais
additionnés ; `frame_flush` (absolu, pas par draw) n'est jamais
attribué à un draw.

**Tests.** `tools/test_mirrorphases_report.py` : fixtures synthétiques
(valide, résidu >1 %, cohérence ECART, sans `--check`, JSON/Markdown)
— tous PASS. Aucun CSV réel n'existait dans les bacs/docs au moment de
l'écriture (session sonde non lancée, cf. `XBOX-MIRROR-SESSION.md` §1) :
aucun chiffre réel n'est donc présenté ici ; à la première session,
le rapport sur le dossier récupéré fera foi.

**Complémentaire, pas remplaçant.** Le `--validate-only` du script de
session reste le gate de validité de la manche (build-id, sentinelles).
Cet outil est le dépouillement : même critères résidu/cohérence, plus
le tableau directement exploitable.

# HIST-VERIFY — sonde `sessionframes` vérifiable en flux

`scripts/xbox-hist-verify.py DLL` lit la DLL en flux (locale,
`smb:_candidates/gta/…` ou stdin ; jamais de copie locale) et cherche
ASCII+UTF-16LE : `sessionframes`, `GOWA_FRAMES_HIST`, `env.txt`
(informatif), `sessionframes armed`, plus les compteurs de variante
(`--counters` exigés, sinon déduits du JSON compagnon, signalés seulement).

| Verdict | Code | Sens |
|---|---|---|
| ARMABLE | 0 | mécanisme + `armed` : p99.9/vblanks possibles |
| ABSENTE | 2 | aucun mécanisme : armement impossible |
| INCOHERENTE | 3 | mécanisme sans `armed`, ou compteur exigé absent |

`--all` balaye `_candidates/gta/` et liste les DLL sans p99.9. Aucun run.

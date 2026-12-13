# BUILDS-STATUS — inventaire NAS `_candidates/gta/` (2026-12-13 ~04:45 CET, aucun run)

Relectures en flux (`smbclient get … /dev/stdout | md5sum`, `wc -c`) ; `xbox-hist-verify.py smb:_candidates/gta/<id>.dll` relancé avec le préfixe `smb:` (le chemin nu double le préfixe NAS et donne un faux ABSENTE). Bras A de référence revérifié : `frames-hist-2332` md5 `fbb1c43f…`, 63 591 936 o, JSON présent.

| build | taille (o) | md5 relu = JSON | JSON | hist-verify | statut |
|---|---|---|---|---|---|
| `counterbatch-0320` | 63 591 424 | `c6c22db9…` oui | oui | ARMABLE | prête (livrée) |
| `drawbatch-0329` | 63 601 152 | `352d4696…` oui | oui | ARMABLE | prête (livrée) |
| `vslots2-hist-0334` | 63 595 008 | `d9cc4881…` oui | oui | ARMABLE | prête (livrée) |
| `texmemo2-hist-0322` | 63 594 496 | `29eef997…` oui | oui | ARMABLE | prête (livrée) |
| `bindmemo-hist-0327` | 63 592 960 | `a46e5294…` oui | oui | ARMABLE | prête (livrée) |
| `ringbatch-hist-0428` | 63 589 376 | `eec5047b…` oui | oui (04:42, pendant l’inventaire) | ARMABLE | prête (livrée en cours) |
| `mirror-lite-hist-*` | — | absent NAS | absent | sans objet | en build |
| `ringmap-*` | — | absent NAS | absent | sans objet | bloquée |

## Builds en vol

- **mirror-lite** : branche `perf/mirror-lite-hist` poussée (`a52a867e` = origin), bac `gta-mirror-lite-hist-0403` **en build actif** (`cc1plus` sur `gta_059…062`, 149 `.obj`, `-j4`, aucune DLL) ; fiche `MIRROR-LITE-LAUNCH.md` prête, `<n>/B_MD5/B_SIZE` à compléter au dépôt. Bloque : fin de build + dépôt NAS.
- **ringmap** : branche `perf/ringmap` poussée (`cc4c0ed2` = origin, hist portable inclus), **aucun bac actif** visible : build jamais lancé. Bloque : créer/lancer le bac.
- **ringbatch-hist-0428** : build terminé (`gta-ringbatch-hist-0415`, preflight OK) ; DLL déposée 04:39, JSON 04:42 — ne manquait que le JSON au premier relevé.

## Lançables maintenant (fenêtre 20 s `ly-@0.20:25`, `--probe frames-hist`)

Pour chacun des 6 ARMABLE ci-dessus (`TAG`/`B_MD5`/`B_SIZE`/`EXPECT_B_ID` du tableau) :

```sh
cd /root/Dev/ps3/xbox-proof && A_SRC='smb:_candidates/gta/frames-hist-2332.dll' A_MD5=fbb1c43f067fded4ce823aa051a0584a A_SIZE=63591936 EXPECT_A_ID=frames-hist-2332 B_MD5=<md5-B> B_SIZE=<size-B> EXPECT_B_ID=<build-id> WALK_SCHED='ly-@0.20:25' CHARGE_BAND=999 BUDGET=960 ./scripts/xbox-session-detached.sh --owner gta --tag <tag> ./scripts/xbox-fair-ab-session.sh --probe frames-hist --order ABBA 'smb:_candidates/gta/<build-id>.dll' <build-id>
```

Aucun run lancé par cet inventaire.

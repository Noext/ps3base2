# MIRROR-LITE-GO — vérification avant session (aucun run)

**Verdict : GO conditionnel** — la chaîne est saine ; un seul correctif
de copie avant lancement (point 2).

## Commande exacte validée (dry-run exit 0)

```sh
cd /root/Dev/ps3/xbox-proof && A_SRC='smb:_candidates/gta/frames-hist-2332.dll' A_MD5=fbb1c43f067fded4ce823aa051a0584a A_SIZE=63591936 EXPECT_A_ID=frames-hist-2332 B_MD5=e9844786ee6b70f277859a64b62103d0 B_SIZE=63610368 EXPECT_B_ID=mirror-lite-hist-0452 WALK_SCHED='ly-@0.20:25' CHARGE_BAND=999 BUDGET=960 ./scripts/xbox-session-detached.sh --owner gta --tag mirror-lite-hist ./scripts/xbox-fair-ab-session.sh --probe frames-hist --order ABBA 'smb:_candidates/gta/mirror-lite-hist-0452.dll' mirror-lite-hist-0452
```

## Contrôles passés

1. **NAS en flux** : `mirror-lite-hist-0452.dll` relu intégralement
   (`smbclient get … /dev/stdout`) : 63 610 368 o, md5
   `e9844786ee6b70f277859a64b62103d0` = JSON compagnon (6 420 o,
   commit `bdc566d7` sur `76ae9448`, preflight OK).
   `xbox-hist-verify.py --counters 'mirrorlite:'` : **ARMABLE**
   (exit 0) — `sessionframes` 3/1, `GOWA_FRAMES_HIST` 3/1,
   `sessionframes armed` 2/0, `mirrorlite:` 1/0.
2. **Copie de production — divergence critique** :
   `/root/Dev/ps3/xbox-proof/scripts/xbox-fair-ab-session.sh`
   (md5 `acdd2a6d…`) est **antérieure** au patch `07553fcf` :
   fenêtre 20 s `ly-@0.20:25` et `FAIR_ALLOW_SAME_ID` présents, mais
   garde-charge encore **bloquante** (`die()`, 1083 ±15 %,
   `charge-reject.txt`). La copie `ps3base2/scripts/…` (md5
   `c79ef84f…`, = HEAD + modifications non commitées) porte le patch :
   1050 ±25 %, avertissement seul + `charge-early-warn.txt`, jamais
   d'abort. **Avant lancement : recopier la version `ps3base2` dans
   `xbox-proof/scripts/`** (ou lancer depuis `ps3base2/`), sinon la
   session peut aborter à ~10 s hors bande.
3. **Dry-run ABBA (960)** exécuté sur les deux copies (exit 0, aucun
   contact console/SMB/verrou) : ordre `A1 B1 B2 A2`, 4 manches,
   budget 960 s, marche `ly-@0.20:25` (fenêtre
   `[t_inj+5,20 ; t_inj+25,20]` = 20 s), A = `frames-hist-2332`
   (`fbb1c43f…`), B = `mirror-lite-hist-0452` (`e9844786…`),
   restauration c36ba73b + purge + md5 relus en flux annoncés,
   sonde `frames-hist` armable des deux bras. Seule différence
   notable : ligne CHARGE (rejet bloquant en prod actuelle,
   avertissement en `ps3base2` — cf. point 2).
4. **CHARGE_BAND après `07553fcf`** : simple avertissement vérifié
   dans le code — précoce hors [788, 1312] ⇒ `charge-early-warn.txt`
   + `return 0` (manche poursuivie) ; post-manche ∈ [950, 1200] ⇒
   ajustée @1000 (avertissement si extrême vs `CHARGE_BAND` ±10 %) ;
   hors domaine / sans `frames.bin` / <300 images ⇒ verdict invalide,
   jamais d'abort en manche.
5. **Lanceur détaché** : `xbox-session-detached.sh --owner gta --tag`
   syntaxe valide (aide exit 0, sans argument exit 2) ; md5 identique
   dans les trois copies (`727c06ee…`). Essai réel refusé proprement :
   tour `lego` non rendue (`free` absent) ⇒ exit 2, **rien lancé** —
   comportement attendu, pas une erreur de commande. Lancer quand la
   console est `free` (autre équipe ou ≥300 s libre).

## À lire après la session

- Lignes `mirrorlite:` (`us_per_draw`, `candidates`, `hash_hits>0`,
  `memo_hits`) via `xbox-mirror-verify.py` (Δµs/draw + IC95) ;
- `Δ draw` ms (B − A contemporaine) ;
- `% ≥3 vb` **ajusté @1000** (`xbox-load-adjusted.py`, Δ Newcombe) +
  `% ≥4 vb` garde-fou + `|A1−A2|` ;
- Preuve pixel : captures t0/t20 par bras identiques
  (`xbox-capture-diff.py`, RMSE=0 / PSNR ≥35 exigés) ;
- `sessionframes armed` + `frames.bin` présents par manche,
  restauration c36ba73b prouvée (exit ≠ 3).

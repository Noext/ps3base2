# MIRROR-LITE-GO — GO conditionnel

Commande validée (dry-run exit 0, aucun contact) :

```sh
cd /root/Dev/ps3/xbox-proof && A_SRC='smb:_candidates/gta/frames-hist-2332.dll' A_MD5=fbb1c43f067fded4ce823aa051a0584a A_SIZE=63591936 EXPECT_A_ID=frames-hist-2332 B_MD5=e9844786ee6b70f277859a64b62103d0 B_SIZE=63610368 EXPECT_B_ID=mirror-lite-hist-0452 WALK_SCHED='ly-@0.20:25' CHARGE_BAND=999 BUDGET=960 ./scripts/xbox-session-detached.sh --owner gta --tag mirror-lite-hist ./scripts/xbox-fair-ab-session.sh --probe frames-hist --order ABBA 'smb:_candidates/gta/mirror-lite-hist-0452.dll' mirror-lite-hist-0452
```

Contrôles OK : NAS flux 63 610 368 o, md5 `e9844786…` = JSON (`bdc566d7`) ; `hist-verify --counters mirrorlite:` ARMABLE (`sessionframes` 3/1, `GOWA_FRAMES_HIST` 3/1, `armed` 2, `mirrorlite:` 1). Fenêtre 20 s `ly-@0.20:25`, `FAIR_ALLOW_SAME_ID` présent, dry-run ABBA/960 : A1 B1 B2 A2, restauration c36ba73b annoncée.

Bloquant : copie `xbox-proof` antérieure à `07553fcf` — garde encore bloquante (`die`, 1083 ±15 %). Recopier `ps3base2/scripts/xbox-fair-ab-session.sh` (1050 ±25 %, avertissement seul, `CHARGE_BAND` jamais abort) avant lancement. Détaché `--owner gta --tag` OK ; tour `lego` non-`free` ⇒ exit 2 propre, rien lancé.

Après : `mirrorlite:` (`hash_hits>0`, Δµs/draw IC95), Δ draw ms, %≥3 vb ajusté @1000 (+%≥4, |A1−A2|), pixel t0/t20 identique, `armed`+`frames.bin`, restauration prouvée.

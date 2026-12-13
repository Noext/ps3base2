# MIRROR-CONFIRM — confirmation `mirror-lite` (seconde session)

`mirror-lite` est prouvé sur une session (−4,6±1,0 µs/draw). Avant empilement, le confirmer sur une **seconde** session : mêmes DLL (A=`frames-hist-2332`, B=`mirror-lite-hist-0452`), ABBA 960 détaché, fenêtre 20 s `ly-@0.20:25`. Console libre ≥300 s après `free` ; lancement via `xbox-session-detached.sh`.

`xbox-window-check` avant tout verdict. Métrique primaire : `drawprof2 mirror`, A vs B dans la même session. Δ attendu : −4 à −5 µs/draw.

Critère : Δ ≤ −3 µs/draw, IC95 excluant 0, pixel identique → **`confirmé`** ; sinon **`non confirmé, à rejouer`**.

On ne refait pas : la mesure `pipecache`, ni l'isolation des lots — déjà clos.

```sh
cd /root/Dev/ps3/xbox-proof && A_SRC='smb:_candidates/gta/frames-hist-2332.dll' A_MD5=fbb1c43f067fded4ce823aa051a0584a A_SIZE=63591936 EXPECT_A_ID=frames-hist-2332 B_MD5=e9844786ee6b70f277859a64b62103d0 B_SIZE=63610368 EXPECT_B_ID=mirror-lite-hist-0452 WALK_SCHED='ly-@0.20:25' CHARGE_BAND=999 BUDGET=960 ./scripts/xbox-session-detached.sh --owner gta --tag mirror-lite ./scripts/xbox-fair-ab-session.sh --probe frames-hist --order ABBA 'smb:_candidates/gta/mirror-lite-hist-0452.dll' mirror-lite-hist-0452
```

Durée : ~16 min, détaché.

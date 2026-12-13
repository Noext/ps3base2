# MIRROR-CLEAN-RUN — session propre mirror-lite (design, aucun run)

Δdraw −4,4 ms partout ; gain ≥3 vb −6,4…−20,7 pts selon manche retirée,
A2 atypique (33,2 % vs A1 18,9 %) : moitié du gain = biais d'ordre ?

Deux sessions détachées séquentielles (combiné absent du script) :
ABBA 960 s, BA 480 s. `--probe frames-hist`, `ly-@0.20:25`, même vpad
figé (`FAIR_VPAD_FILE=…/vpad-frozen.txt`), fenêtre 20 s exploitable
exigée (`xbox-window-check` : n≥300, tardif≥100, couverte ; 0452 KO).
vb exacts si GVBS1 cohérent, sinon estimés `round(gap/16,67)` (absent).

Pré-enregistré, aucun ajustement :

1. |A1−A2| draws/flip >2 % ou ≥3 vb >2 pts → **invalide** (~1σ_diff,
   faux rejet ~50 % accepté).
2. Asymétrie persistante → **Δdraw seul** ; ≥3 vb plafonné **−6 pts**.
3. Biais = (Δ_ABBA−Δ_BA)/2 retranché ; corrigé = moyenne.

Pré-vol `python3 scripts/xbox-nas-verify.py mirror-lite-hist-0452
frames-hist-2332` → ARMABLE ; `--dry-run` ; libre ≥300 s. (24 min total.)

```sh
cd /root/Dev/ps3/xbox-proof && FAIR_VPAD_FILE=/root/Dev/ps3/xbox-proof/vpad-frozen.txt A_SRC='smb:_candidates/gta/frames-hist-2332.dll' A_MD5=fbb1c43f067fded4ce823aa051a0584a A_SIZE=63591936 EXPECT_A_ID=frames-hist-2332 B_MD5=e9844786ee6b70f277859a64b62103d0 B_SIZE=63610368 EXPECT_B_ID=mirror-lite-hist-0452 WALK_SCHED='ly-@0.20:25' CHARGE_BAND=1000 BUDGET=960 ./scripts/xbox-session-detached.sh --owner gta --tag mirror-clean-abba ./scripts/xbox-fair-ab-session.sh --probe frames-hist --order ABBA 'smb:_candidates/gta/mirror-lite-hist-0452.dll' mirror-lite-hist-0452
cd /root/Dev/ps3/xbox-proof && FAIR_VPAD_FILE=/root/Dev/ps3/xbox-proof/vpad-frozen.txt A_SRC='smb:_candidates/gta/frames-hist-2332.dll' A_MD5=fbb1c43f067fded4ce823aa051a0584a A_SIZE=63591936 EXPECT_A_ID=frames-hist-2332 B_MD5=e9844786ee6b70f277859a64b62103d0 B_SIZE=63610368 EXPECT_B_ID=mirror-lite-hist-0452 WALK_SCHED='ly-@0.20:25' CHARGE_BAND=1000 BUDGET=480 ./scripts/xbox-session-detached.sh --owner gta --tag mirror-clean-ba ./scripts/xbox-fair-ab-session.sh --probe frames-hist --order BA 'smb:_candidates/gta/mirror-lite-hist-0452.dll' mirror-lite-hist-0452
```

Verdict/session : fenêtre → asymétrie → `xbox-gap-verdict.py` (±10 %) ;
restauration `c36ba73b`, `DEVICE_LOST=0`.

- Valide, Δs égaux → ≥3 vb confirmé (moyenne).
- Valide, Δs distincts → corrigé seul, biais retranché.
- Invalide → Δdraw seul, ≥3 vb plafonné −6 pts.
- Δdraw ≈−4,4 ms aux deux ordres → mécanisme confirmé hors vb.

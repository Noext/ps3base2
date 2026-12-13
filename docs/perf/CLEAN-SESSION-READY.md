# CLEAN-SESSION-READY — session propre mirror-lite (pré-enregistrée, aucun run)

ABBA tranchant `mirror-lite`, prête dès que les deux DLL exactes sont sur le NAS.

## Bras

- **A** = `frames-hist-vb2-0838` — md5 `bcd3b1aec8c8050fd6978519c431e589`,
  63 596 032 o, `_candidates/gta/frames-hist-vb2-0838.dll` (GVBS1 exact).
- **B** = `mirror-vb2-<HHMM>` — md5 **À COMPLÉTER** (relu en flux au build),
  taille À COMPLÉTER ; GVBS1 requis des deux côtés.

Pré-vol : `xbox-nas-verify.py frames-hist-vb2-0838 mirror-vb2-<HHMM>` → ARMABLE ; `--dry-run` d'abord.

## Conditions (dans l'ordre, aucun ajustement)

a) Fenêtre exploitable (`xbox-window-check`), n ≥300 images/bras.
b) **Symétrie** A1 vs A2 à ±2 % sur draws/flip **et** sur `≥3 vb` — sinon session **invalide**, sans ajustement.
c) `Δdraw` ≈ −4 ms (contrôle de mécanisme).
d) `Δgap` apparié et `Δ≥3 vb` **en vb exacts** (GVBS1, `xbox-gap-verdict.py`).
e) `≥4 vb` non dégradé.

## Issues

- A1≈A2 et `Δ≥3 vb` ≈ −13 pts → **gain réel confirmé**.
- A1≈A2 et `Δ≥3 vb` ≈ −6 pts → **gain partiel** ; c'est le chiffre livré.
- A1≠A2 → **invalide** : on ne conclut pas, on passe à autre chose.

## Lancement (détachée, 16 min)

```sh
cd /root/Dev/ps3/xbox-proof && A_SRC='smb:_candidates/gta/frames-hist-vb2-0838.dll' A_MD5=bcd3b1aec8c8050fd6978519c431e589 A_SIZE=63596032 EXPECT_A_ID=frames-hist-vb2-0838 B_MD5=<À-COMPLÉTER> B_SIZE=<À-COMPLÉTER> EXPECT_B_ID=mirror-vb2-<HHMM> WALK_SCHED='ly-@0.20:25' CHARGE_BAND=1000 BUDGET=960 ./scripts/xbox-session-detached.sh --owner gta --tag mirror-vb2-clean ./scripts/xbox-fair-ab-session.sh --probe frames-hist --order ABBA 'smb:_candidates/gta/mirror-vb2-<HHMM>.dll' mirror-vb2-<HHMM>
```

Rappels : console libre ≥300 s après `free` ; restauration `c36ba73b` prouvée ; ligne `free` relue ; **pas de retry**.

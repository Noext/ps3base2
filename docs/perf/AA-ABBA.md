# AA-ABBA — dérive intra-session `frames-hist-2332` (préparation, aucun run)

**Vérifié (statique)** : `--aa` force `BA` (`ABBA` ramené à `BA` ; `ABA` seul explicite), `B=witness-1950` figé, `A=c36ba73b`, `--probe` refusé : ABBA-2332 inaccessible en `--aa`. Hors `--aa`, `A_SRC`=source B=`frames-hist-2332` est refusé avant contact (md5 A=B) puis en verdict (build-id identiques) ; aucun drapeau d'autorisation n'existe. Patch requis : `FAIR_ALLOW_SAME_ID=1` levant ces deux gardes seul (`--dry-run` d'abord).

```sh
cd /root/Dev/ps3/xbox-proof && FAIR_ALLOW_SAME_ID=1 A_SRC='smb:_candidates/gta/frames-hist-2332.dll' A_MD5=fbb1c43f067fded4ce823aa051a0584a A_SIZE=63591936 EXPECT_A_ID=frames-hist-2332 B_MD5=fbb1c43f067fded4ce823aa051a0584a B_SIZE=63591936 EXPECT_B_ID=frames-hist-2332 BUDGET=960 ./scripts/xbox-fair-ab-session.sh --probe frames-hist --order ABBA 'smb:_candidates/gta/frames-hist-2332.dll' aa-abba-2332
```

960 s (16 min, 4×~190 s, une prise de verrou, marche 60 s/manche, caméra `ly-@0.20:62` inchangée).

**Lecture (par manche A1/B1/B2/A2)** : gap moyen (`frames.bin`), `% ≥3 vb`, `% ≥4 vb` (`xbox-vb-dist.py`). Dérive : A2−A1, répliquée B2−B1. Biais pur : poolé (B1+B2)−(A1+A2) — positions symétriques, dérive linéaire annulée.

**Seuil pour toutes les sessions futures** : |A1−A2| > 5 pts sur ≥3 vb ⇒ session instable, verdict invalide à refaire (règle `ABBA-SESSIONS`, seuil ≈2,5σ binomial par manche).

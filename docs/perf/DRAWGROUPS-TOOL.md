# Drawgroups — parts par tranche (`xbox-drawgroups.py`)

```sh
python3 scripts/xbox-drawgroups.py ps3base.log [--json] [--skip-windows N]
```

Lit les fenêtres `drawgroups:` (sonde `drawgroups-0152`, 60 `present()`/fenêtre) : part de chaque tranche de taille (v1 <16 … v5 >1024 sommets) et de distance clip-space (`d_lt1`…`d_gt100`, `d_unk`) en **nombre** et en **temps CPU**, µs/draw, projection ms/image si la tranche disparaît. La sonde n'émet que les marges : les « petits lointains » (v1+v2, distance >10/>100) sont donnés en bornes de Fréchet + estimation d'indépendance, étiquetés ESTIMATION. Garde-fou : `d_unk` >50 % des draws (ou majorité des fenêtres) ⇒ distance **non concluante**. Piège sonde : `draws=` vaut le total µs ; le nombre de draws est recalculé depuis v1+…+v5. Tests synthétiques (3 profils) : `scripts/test_xbox_drawgroups.py`. Sortie « candidats au retrait image identique » (marges exactes v1+v2 / `d_gt100` en nombre, temps et ms/image + jonction estimée, avertissement « ESTIMATION, pas une preuve d'invisibilité ») et règle de décision ≥10 % → `frustumcull` proposée : `docs/perf/DRAWGROUPS-VERDICT.md`.

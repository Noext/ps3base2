# DRAWS-MODEL — `gap ≈ a + b·draws` (analyse, aucun run)

Fenêtre `ly-`, `GFRM1` seul (n=1324/1372/1419). Coût apparent `gap/draws` instable (CV 0,19–0,36, p99 poolé 72,4 µs) ; `draw/draws` stable en médiane (23,5–24,2 µs, p95 27–31 µs). Le résidu `gap−draw` (méd. 15,5 ms, p95 26,7 ms) ne corrèle pas avec `draws` (r=−0,03) : il gonfle `a`, pas `b`. OLS poolé gap : a=16,0 ms, b=24,8 µs, R²=0,09, σ résid 12,5 ms ; robuste (Huber/Theil-Sen) b=21–23 µs, a=17–19 ms. `draw` seul : a≈0,9 ms, b≈23,0 µs — même pente, intercept nul. Fit faible (9–16 % hors A1 4 %) : ordre de grandeur, pas prédiction.

xmax@33,4 ms ≈700 draws (684–789/bras) contre médiane 966–1071, p99 1246–1330, max 1431. Empiriquement ≥1200 draws → 100 % ≥33,4 ms (n=613, min 34,1 ms). Il faudrait retirer −27…−35 % à la médiane, −44…−51 % en queue pour que 100 % passent. À a=0, xmax=1346<1431 ; `draw` seul laisse 4,3 % ≥33,4 ms (p99 41,1 ms).

**Verdict :** non, b÷2 (~10 µs, pile DRAW-COST) ne suffit pas : a≈16 ms + σ≈12,5 ms condamnent la queue. Il faut un levier **nombre de draws** (culling/batching/LOD), pas seulement de coût unitaire.

| Bras | n | gap/draws µs p50/p95/p99 | draw/draws µs p50/p95 | a ms | b µs | R² | σ ms | xmax | draws méd/p99/max |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---|
| A1 | 1324 | 38,7/50,7/68,5 | 23,6/31,1 | 7,7 | 32,5 | 0,04 | 17,5 | 789 | 1049/1330/1431 |
| B1 | 1372 | 37,9/47,5/63,1 | 23,5/27,2 | 16,5 | 23,2 | 0,14 | 7,7 | 726 | 1071/1271/1340 |
| B2 | 1419 | 42,0/58,4/79,7 | 24,2/28,7 | 14,9 | 27,0 | 0,16 | 10,3 | 684 | 966/1246/1314 |
| Poolé | 4115 | 39,2/54,3/72,4 | 23,8/29,0 | 16,0 | 24,8 | 0,09 | 12,5 | 702 | 1022/1318/1431 |

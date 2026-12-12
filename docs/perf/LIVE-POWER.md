# LIVE-POWER — bascule intra-session (archives, aucun run)

16 boots `xbox-proof`, marche `ly-`+5,2→+62,2 s, blocs `>50ms`/60 flips ; `frametimeline.csv` A1/B1/B2.

**1. Intra-manche (CV fenêtres).** 10 s : 79 % ; 20 s : 45–63 % ; 30 s : ~36 % (glissantes) ; 60 s : 35 % (iid 79/√6) à 55 % (moitiés). Surdispersion φ = Var/moy ≈ 10 (bursts) ; lag-1(10 s) = −0,12 ≈ 0. Moitiés 28,5 s : spikes ±69 % médian, moyennes gap/draw ±2–12 %.

**2. Puissance.** Phases appariées (log) : MDE₈₀ = 1−exp(−2,80·CV·√(2/n)). CV₆₀=0,35/0,55 → ABA60 (n=1) : −75/−89 % ; ABAB60 (n=2) : −62/−79 % ; ×2 boots : −50/−66 %. Plancher Poisson (λ=92/min) ABAB60 : −27 %, inatteignable (φ≈10). Seuils officiels −22 %/−16 % (`SPIKE-NOISE`) non reproduits (σ_diff implicite trop faible). −29 % (`finishgate`) en spikes/min : 16–40 paires de 60 s.

**3. Caméra fixe.** Aucun log fixe-monde archivé. Menu stable (proxy) : 0–15/min vs marche 31–556 (×19) ; part >100 ms 28 % vs 3 %. Draws/image ~1000 inchangés : cycles Finish/chunk préservés, streaming supprimé — spikes fixes ≠ spikes de marche (leviers streaming exclus).

**4. Dessin nuit.** Bloquant : `finishgate_off` seulement en stash `202fcfae` (branche : `getenv` statique ; NAS : zéro `*-live`). Puis ABAB 60 s×4, 1 boot, caméra fixe, hist : primaire Δ moyens draw/gap (prédit −8,6 ms vs dérive ≤5 ms), spikes secondaire. Non prouvé : −29 % en marche, p99 sans `frames.bin`, pixel.

# LIVE-POWER — bascule intra-session (archives, aucun run)

16 boots `xbox-proof`, marche `ly-`+5,2→+62,2 s (`>50ms`/60 flips) ; `frametimeline.csv` A1/B1/B2.

**1. Intra-manche.** CV fenêtres : 10 s 79 %, 20 s 45–63 %, 30 s ~36 % (glissantes), 60 s 35 % (iid) à 55 % (moitiés). Surdispersion φ≈10 (bursts) ; lag-1(10 s)≈0. Moitiés 28,5 s : spikes ±69 % médian, moyennes ±2–12 %.

**2. Puissance.** Apparié log : MDE₈₀ = 1−exp(−2,80·CV·√(2/n)). CV₆₀=0,35/0,55 : ABA60 −75/−89 %, ABAB60 −62/−79 %, ×2 boots −50/−66 %. Poisson (λ=92/min) ABAB60 : −27 %, inatteignable. Seuils −22 %/−16 % (`SPIKE-NOISE`) non reproduits. `finishgate` −29 % : 16–40 paires de 60 s.

**3. Caméra fixe.** Aucun log fixe-monde archivé. Menu stable (proxy) : 0–15/min, marche ×19 ; part >100 ms 28 % vs 3 %. Draws/image ~1000 inchangés : cycles Finish/chunk préservés, streaming supprimé — non représentatif des leviers streaming.

**4. Nuit.** Bloquant : `finishgate_off` seulement en stash `202fcfae` (branche : `getenv` statique ; NAS : zéro `*-live`). Puis ABAB 60 s×4, caméra fixe, hist armée : primaire Δ moyennes draw/gap (prédit −8,6 ms/img), spikes secondaire. Non prouvé : −29 % en marche, p99 sans `frames.bin`, fidélité pixel.

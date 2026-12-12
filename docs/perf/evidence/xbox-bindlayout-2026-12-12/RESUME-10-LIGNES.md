# RESUME — xbox-bindlayout 2026-12-12 (A=c36ba73b, B=bindlayout-clean-1435)
1. Verdict : **rejete** (degradation fps -1.39 %, draw +0.63 ms) — build-id A=`unversioned` B=`bindlayout-clean-1435`.
2. fps A/B : 25.14 / 24.79 (Δ -0.35, -1.392 %) — à compléter : stabilité/écart-type.
3. draw médian A/B (ms) : 21.99 / 22.62 (Δ 0.63 ; critère protocole −0,5 ms).
4. mirror médian A/B (µs/draw) : 18.0 / 15.0 (Δ -3.0) ; before mirror : 6.0 / 9.0.
5. vblanks/flip (sonde) A/B : 2.38 / 2.38 (Δ 0.0).
6. % trames à 2 vb A/B : 87.5 % / 70.83 % (metrics mono-log, fenêtre par défaut).
7. Crashs (DEVICE LOST) A/B : 0 / 0.
8. md5 partage : final restauré `c36ba73beeb2ce327c031a3249c4a6ff` ; déployés A=`c36ba73beeb2ce327c031a3249c4a6ff` B=`587b4646ac44bceacf97ffc9d9621b49`.
9. Captures : A-t{0,30,60}.jpg B-t{0,30,60}.jpg (≤200 Ko) + extraits logs ≤200 lignes — voir manifest.md.
10. À compléter : décision (adopter/rejeter), écarts de monde/trajet signalés dans verdict.md, limites.

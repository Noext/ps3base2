# ARCH-RECONSIDERED — architectures réévaluées (analyse, aucun run)

**Lag-1 : 0–7 ms. Multithread : 1–4 ms. Ni jalon (9–16 ms) ni ≈0 côté `record`.**

## Fait nouveau

`record` ≈17,7 ms/img = copies et préparation CPU, FFI wgpu ≤0,44 ms/img. Trame invitée-bornée ; grille de flip exacte, attente disculpée. Leviers simples épuisés (`mirror-lite` 1–2 ms, `ringmap` corrompu).

## Lag-1 (`ARCH-PIPELINE-LAG`)

Masquer `record` exige l'invité produisant N+1 pendant N. File de flip profondeur 1 ⇒ chevauchement nul, gain ≈0. Limitant : d'abord la file de flip, puis le CPU saturé. **0–7 ms** (était 7–17) ; sonde flip d'abord. Attentes ≥4 vb inchangées.

## Multithread (`ARCH-MULTITHREAD`)

f≈0,5–0,7 supposait de la FFI ; réel f≈0,44/17,7≈3 %. Workers : presque rien à émettre ; seules copies partageables, `bind_for`/créations au principal. Diviser l'émission ne divise pas `record`. **N=2 : 1–3 ms ; N=3 : 2–4 ms** (était 2–5 / 3–7).

## Conclusion

Même annulé, `record` (17,7) < 35–50 ms : ≈0 impossible. 9–16 ms exige réduire le travail total : retrait de draws (`frustumcull` ≥40 % sautés + 200 paires, ou sous accord). Lag/MT : appoint après sonde, jamais seuls.

| Architecture | Avant | Révisé | Jalon 9–16 | ≈0 | Coût |
|---|---|---|---|---|---|
| Lag-1 | ≈7–17 | 0–7 | Plafond seul | Non | Élevé |
| MT N=2/N=3 | 2–5/3–7 | 1–3/2–4 | Non seul | Non | Élevé |
| Retrait draws | 3,7–6,2 | À prouver ≥40 % | Si plafond dépassé | Non | Preuve pixel |
| Requis | — | — | 9–16 ms | 35–50 ms | — |

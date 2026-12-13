# AB-DECISION — ce que `stallprobe3` tranche (aucun run)

**Mesure.** Image = `gap_ms` d'une ligne `stall:` (fenêtre `ly-`, ≥50 ms, n≥20).
`rM = cpu_MainThread/gap`, `rS = Σcpu_threads/gap` : deltas de
`host::thread_cycles(void*)` sur la même fenêtre, médianes.

**Lecture.** `rM ≥ 0,8` → A. `rM ≤ 0,5` et MainThread `running` (pc, pas `sys=`)
→ B, `rS ≥ 7,5` confirmant la saturation. `rM ≤ 0,5` avec `sys=N`/`since` →
sommeil demandé (141/240 déjà mesurés) : ni A ni B. Entre 0,5 et 0,8 → mixte,
`sample=1` sur 20 images, trancher sur l'IQR. Conversion cycles→ms calibrée
une fois (`thread_cycles` vs `qpc`, 10 ms) ; une granularité 15,6 ms invalide le
run. Invalide si `rM > 1` ou n < 20.

**A.** Ni JIT ni cache de blocs : le titre est déjà AOT. Le coût est par
instruction : `rsv::store_range` prend un CAS de groupe, 3 sondes et un memcpy
sur **chaque** store, et les GPR vivent dans `ctx.gpr[]`. Il faut ≈25 % de CPU
PPU en moins pour tenir 2 vb. Chemin rapide de store : −4 à −8 ms (3–5 j, risque
faible, `spu_dmabench`) ; puis GPR/CR en locaux : −3 à −7 ms (1 sem., risque
moyen). Plafond 33,4 ms.

**B.** ~20 threads hôtes (16 invités + FIFO + VBlank + fenêtre) sur 8 cœurs ;
FIFO vide = 256 `SwitchToThread` puis 1 ms (`rsx.cpp:459-466`), plus 1 ms de
yield dans `pace`. Une attente bloquante rend le cœur : −3 à −8 ms (1–2 j,
risque faible). Priorités/affinité (cœur P réservé) seulement après.

| Issue | Signature | Prochaine DLL, un changement | Attendu | Abandon |
|---|---|---|---|---|
| **A** | `rM ≥ 0,8` | `storefast-<hhmm>` : `rsv` sans verrou de groupe quand la ligne n'a ni waiter ni sonde (`GOWA_RSV_FAST=0` coupe ; compteur `fast/total`) | gap méd. 43,5 → 36–38,5 ms ; ≥3 vb 29,2 → 23–26 % ; `rM` −0,10 | Δgap < 4,6 ms (bande) **ou** `rM` inchangé **ou** lwarx/stwcx rouge |
| **B** | `rM ≤ 0,5`, running | `fifowait-<hhmm>` : 4 yields puis 200 µs, jamais 256 (`GOWA_FIFO_IDLE_US`) | gap 43,5 → 36–39,5 ms ; ≥4 vb 26,8 → ≤20 % ; `rM` +0,15 ; gels 8 → ≤6 | Δgap < 4,6 ms **ou** methods/s −5 % **ou** `put−get` qui gonfle |
| mixte | `0,5 < rM < 0,8` | aucune : `sample=1` sur 20 images | trancher A/B | IQR à cheval sur un seuil |

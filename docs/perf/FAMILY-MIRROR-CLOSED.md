# FAMILY-MIRROR-CLOSED — famille mirror/pipe close (13/12)

**Verdict à l'œil, juge final (Maxime, 13/12) : « même performance pourrie », aucune différence visible.**

| Run joué le 13/12 | Contenu | Log forge |
|---|---|---|
| `mirror-vb2-0902` | mirror-lite + sonde GVBS1 | 1833 |
| `mirrorwin-0816` | mirror-lite + winlite | 1841 |
| `mirrorpipepre-0822` | mirror-lite + pipepre | 1849 |

**Ce que ça clôt.** Toute la famille mirror/pipe et ses micro-leviers d'accompagnement : `mirror-lite` (et `mirrorwin`, `mirrorpipepre`, `mirrormap`), `winlite`, `stageu-lite`, `pipepre`, `pipecache`, `spikestack*`, `stack-pdb`. Voir aussi `QUEUE-GTA-ARCH-ONLY`.

**Règle.** Plus aucune soumission de cette famille, même si un chiffre de mécanisme est bon. La file GTA ne reçoit que des prototypes d'architecture.

**Pourquoi le Δdraw −4,4 ms pouvait être vrai sans effet visible.** Le mécanisme coûte réellement moins cher par draw, mais le juge est la cadence perçue en jeu, pas le coût par draw. L'intervalle entre images est borné par l'attente (vblank/flip, ~39 ms médian) et le débit de méthodes (~39 000/image, FIFO occupé 70–88 %), donc quelques ms de draw ne deviennent pas des images en plus.

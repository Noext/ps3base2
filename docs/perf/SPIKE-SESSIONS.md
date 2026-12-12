# SPIKE-SESSIONS — seuils de lecture (analyse, aucun run)

Seuils officiels : `SPIKE-DECISION` (sources `SPIKE-NOISE`
`39d010b7`, `SPIKE-MARGIN` `aaeb0550`). Spikes/min appariés :
**1 session −22 % (÷1,28)** ; **2 sessions −16 % (÷1,19)**.
En dessous du seuil : non significatif, jamais « léger gain ».

Prouvables en 1 session : `finishgate`, cumul de pile.
2 sessions ou kill-switch intra-session : `precreate`, `unifone`.
Sous le bruit seuls : `texmemo2`, `bindmemo`.

p99 sans `frames.bin` : **`n/a`** (p99-bloc ~45–50 ms masque le
vrai p99, 77 ms mesuré). Commandes inchangées : `SPIKE-STACK`.

**Révision `MEASUREMENT-DESIGN`** (cf. `LIVE-POWER` `5852d26f`) :
les seuils −22 %/−16 % ci-dessus ne suffisent plus seuls.
Lecture officielle : primaire = Δ moyen `draw`/`gap` + IC ;
secondaire = `spikes/min` répété (≥4 sessions pour −20 %) ;
tertiaire = `p99` sur `frames.bin` uniquement.
Vérifier `draws/flip` avant tout verdict.

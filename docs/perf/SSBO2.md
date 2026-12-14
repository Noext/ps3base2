# SSBO2 — une seule écriture, avant les draws

**Cause.** Le chemin arena ne tamponnait pas `g_stageu.frame` : dès le premier
tick de `g_frame_no` (3 s), le flush de tête de `bind_for` prenait la fenêtre
pour une autre trame et versait le staging **à chaque draw** — une 2e
`QueueWriteBuffer` par draw, pas par chunk. D'où 158 µs/draw.

**Correction.** Plus d'arène en fin de ring : les quatre blocs, dédupliqués par
hash 128 bits (gain attendu ≈0,2–0,5 µs/draw, pas le levier), sont alloués dans
le flux du ring et partent avec l'unique `QueueWriteBuffer` de staging, avant le
submit qui les lit. `ssbo_rewrite_after_record=0` (compteur + WARN).

**Run attendu.** p50 proche de `stackop` (41–43 ms, pas 224) et `write_bytes` ≤
base (−49 %), une écriture par point de flush ; rejeu : PPM et octets lus
identiques, `wbuf` 2→1 (6→3 en chunk 400), errors=0.

**Repli.** Run encore lent : abandonner SSBO, corriger `bindless3`.

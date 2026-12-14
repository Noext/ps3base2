# RENDERQUEUE — 130 µs de pacing, pas un levier

**Le thread.** `RenderQueue` (PPU invité `0x1000008`) tient le drain libgcm lifté
`f_000570d4` (`out-gta/ppu/gta_002.cpp:26226`) : `f_00056eec` (26070) exécute **tous**
les paquets disponibles — boucle `goto L_56f10`, un appel indirect par paquet — et
renvoie 1 s'il en a consommé un. Passe fructueuse ⇒ `usleep(30+100)` (`lr 0x57268`,
`gta_000.cpp:14347`, syscalls 43 puis 141) : c'est le site mesuré.

**227–252 n'est pas un poll de ring vide.** Ring vide ⇒ retour 0, aucun sommeil, la
passe repart en spin ; 227–252 = passes fructueuses, pas paquets. Les paquets partent
en lot, pas un par réveil.

**Retard.** Un dépôt pendant un sommeil attend ≤130 µs (65 en moyenne) et le réveil
suivant emporte le lot : 227 × 65 µs ≈ 14,8 ms de latence de flux, recouverte par les
33,9 ms de producteur. La trame ne paie que la queue (≤0,13 ms) et le rendez-vous
(2,91 ms).

**Levier : non.** Le batching est déjà fait et le sommeil est post-travail, dans le
code Sony. `fifoevent`/`fifofast` visaient le walker **hôte** (`get == put`,
1000 µs, `rsx.cpp:455`) : autre site, autre thread.

| grandeur | valeur | source |
|---|---:|---|
| passes fructueuses / image | 227–252 | `USLEEP-COUNT` |
| sommeil demandé / image | 29,5–32,7 ms | × 130 µs |
| capacité du consommateur | 7,7 k passes/s | 1 / 130 µs |
| demande | 5,9–6,6 k/s | passes ÷ 38,3 ms |
| attente / paquet | ≤130 µs, 65 en moyenne | code |
| latence de flux / image | 14,8–16,4 ms | × 65 µs |
| queue payée par la trame | ≤0,13 ms | un quantum |
| rendez-vous `f_0001b000` | 2,91 ms | `OVERLAP5` |
| méthodes / image (`fifo packets`) | ≈35 k, dont draws ≈2,2 k | `rsx.cpp:714` |

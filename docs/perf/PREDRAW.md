# PREDRAW — ce qui se passe avant le premier draw (run 266, `ppureg2-2400`)

Fenêtre 70–130 s, thread `[17836]`. Frame bornée par `wgpu: submit(frame): exit`
(10 369 sur 399 s) ; « premier draw » = premier `final bind`/`drawprof2`/`chunk`.

| ms (médiane) | lentes ≥50 (n=210) | normales <45 (n=1126) | Δ |
|---|---:|---:|---:|
| frame | 54,5 | 36,0 | **+18,5** |
| **avant 1er draw** (`exit` → `final bind`) | **12,1** | **9,9** | **+2,2** |
| queue : dernier draw → `submit` | 14,7 | 10,3 | +4,4 |
| plus long trou de la frame | 24,3 | 16,9 | +7,4 |
| silence **processus entier** | 21,1 | 15,5 | +5,6 |

Le plus long trou finit devant `submit(frame)` (47/210 lentes)
(`end_pass`+`EncoderFinish`+`stageu_flush`), pas avant draw : **12 % du surplus seulement
est « avant draw »**. Même contenu dans la fenêtre — 7 lignes des deux côtés : bloc
`counters`/`resize`/`appels`/`live`/`bind`, `rsx: flip`, `slowframe`, `presentdiag`×2,
`rsx: renderer per frame`.

Faux coupables (`nv308a` 6, `vksampler` 32, `vkCreateSampler` 1, `vkWaitForFences failed`
1) : tous à t<6 s. `rsx: fifo 5s` : busy 86–89 %, idle 10–12 %,
**`semaphore wait 0,0 % (0/s)`**. Adapter `0x1414`/`0xd000` (`SraKmd`) = WARP : sur les
8 vCPU ; draws et µs/draw identiques (26,3 vs 24,8 ms ; 18,5 vs 21,0 µs), aucun burst
(`wtex`/`bgcrea`/`texcrea` médians 0).

**Conclusion (c)** — ni PPU de jeu, ni verrou : le travail GPU (logiciel) déjà en file est
finalisé puis attendu en fin de frame. `present`/`fence` à 0,0 sont des sondes mortes,
d'où le trou inattribué.

**Ligne à ajouter** : `I [17836] framesplit: predraw 12.1 | record 26.2 | finish+flush 15.3 | submit 0.4 | present/fence 0.9 polls 3 | wall 54.5 cpu 33.0`.

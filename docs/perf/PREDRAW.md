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

Le plus long trou finit devant `submit` (47/210) (`end_pass`+`EncoderFinish`+`stageu_flush`),
pas avant draw : **12 % du surplus**. Même contenu — 7 lignes :
bloc `counters`/`resize`/`appels`/`live`/`bind`, `rsx: flip`, `slowframe`, `presentdiag`×2.

Faux coupables (`nv308a` 6, `vksampler` 32, `vkCreateSampler`, `vkWaitForFences failed`) :
tous à t<6 s. `rsx: fifo 5s` : busy 86–89 %, idle 10–12 %,
**`semaphore wait 0,0 % (0/s)`**. Adaptateur DX12 `SraKmd_arden` (GPU console) ; `type=Cpu`
est une classification wgpu de ce pilote, **aucune preuve de rasterisation logicielle** — la
même ligne met la build OS dans `vendor='10.0.26100.9662'` : champs peu fiables. Draws et µs/draw identiques (26,3 vs 24,8 ms ; 18,5 vs 21,0 µs), aucun burst
(`wtex`/`bgcrea`/`texcrea` médians 0).

**Conclusion (c)** — ni PPU de jeu, ni verrou : le travail GPU déjà en file est finalisé
puis attendu en fin de frame. `present`/`fence` à 0,0 sont des sondes mortes : le trou reste
inattribué.

**Ligne à ajouter** : `I [17836] framesplit: predraw 12.1 | record 26.2 | finish+flush 15.3 | submit 0.4 | present/fence 0.9 polls 3 | wall 54.5 cpu 33.0`.

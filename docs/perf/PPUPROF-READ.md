# PPUPROF-READ — grille du top 30

`top=` = dernier `enter` : aucun retour n'est instrumenté, donc la part d'une fonction absorbe la fin de son appelant. `pairs=` tranche. Piège d'adresse : jeu = `0x00xxxxxx` ; `0x33xxxxxx` = libgcm, `0x3000xxxx` = liblv2. Nommer via `xbox-fn-map.py --module-map docs/perf/FN-MAP.md`.

| rôle | bande à vérifier | reconnaissance décisive |
| --- | --- | --- |
| boucle/image | `0x1a000–0x2fa000`, `0x550000` (`0x1a6f4`, `0x2f8e38`, `0x550480`) | syscall 43+141 (usleep), appelle update+`0x2db4a0`, 1×/image |
| rendu | `0x330000–0x349fff`, `0x3c0000–0x3c4fff` (`0x3c4310`, `0x3c284c`) | import 35–59 = `cellGcm*`, `0x3c4310` (matrice·vecteur), stores float |
| physique | `0x2b0000–0x2fffff`, `0x34a000–0x34bfff` (`0x2b9ad0`, `0x2bac44`, `0x34a9e8`) | FPU dense (`fma`/`fnan`), vecteurs 3 floats, 0 import |
| script/gameplay | `0x540000–0x570000`, `0x420000–0x470000` (`0x550480`, `0x42ffc8`, `0x46957c`) | switch sur u16 `+34`, appels indirects, drapeau `+0x598`, 0 import |
| streaming | `0x100000–0x140000`, `0x2d0000–0x300000` (`0x12704`, `0x13b14`, `0x13620`, `0x2db4a0`) | import 0–10 = `cellFs*`, `0x1a6f4`, memcpy/memset `0x64ac70` |

| si le top 3 contient | conclusion | prochain levier |
| --- | --- | --- |
| (a) rendu jeu (`0x33`/`0x3c`, import 35–59) | le PPU soumet/transforme ; l'attente RSX n'est pas la cause | drawgroups/drawbatch (moins de draw calls), inline matrices ; A/B |
| (b) script/physique (`0x550480`, `0x2b*`, `0x34a9e8`) | simulation/update dominant | boucle ou feuille chaude : LOD, tick décimé, `-O3` local ; pas le rendu |
| (c) runtime (`0x3000xxxx`, `0xFFFF000x`) | nos attentes/HLE ou un verrou pèsent | lwmutex/sleep/syscall ; lire `wait_us=` et `pairs→0x3000545c` ; ne pas toucher au jeu |
| (d) profil plat, aucun >25 %, top3 <40 % | coût diffus, aucun levier unique | `-O3` global + inline des accès `ppu::ld/st` ; un build A/B, aucune fonction |

**Seuil.** ≥20 % sur une fonction de jeu (≥15 % si c'est une feuille) → run ciblé : nommer, lire le corps, réduire ses entrées (LOD/draw) ou l'optimiser. 10–20 % → run seulement si `pairs=` montre un couple ≥30 % ; sinon réduction globale. <10 % ou top3 <40 % → `-O3` et inline mémoire, pas de fonction. Si liblv2+runtime ≥40 %, l'attente prime sur tout. >25 % sur `0x3000xxxx`/`0xFFFF000x` = priorité runtime.

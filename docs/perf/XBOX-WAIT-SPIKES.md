# XBOX-WAIT-SPIKES — famille 2 (A/B bindlayout, lecture seule)

Les 3 `slowframe` confirment : draw 22–25 ms, pipelines/uploads/copies
nuls, `present=fence=0`. Le wait est entre draws et submit. A1 : trou
de silence du seul thread FIFO, 66,8 ms (107,813→107,879), juste avant
le submit déclenchant ; les autres threads loguent normalement
(`usleep` RenderQueue/audio), le submit dure <1 ms. B1 : même trou
(≈55 ms), chunk englobant 53,4 ms contre 5,7–6,4 voisins — temps
consommé dans la boucle FIFO, sans ligne. A2 est diffus : deux
intervalles submit étirés (51,8+54,3 ms).

Ni vblank ni streaming ne signent le trou : sondes 5 s couvrant les
spikes, intervalles 14,9–18,1 ms, retards ≤0,96 ms ; `presentdiag`/
`frame published` à cadence normale ; file/CdStream +0 syscall,
audiops3/StreamThread en `usleep` routine, 0 ligne W/E en ±1 s. Piles
FIFO (~3 s, décalées 0,1–0,8 s) : `NtWaitForSingleObject` en A2 mais
aussi en calme (27/49 en A) — repos, objet inconnu. `present/fence`
= 0 sur 229/229 slowframes : compteurs inopérants, pas une preuve GPU.

Verdict (d) indéterminée, forme (a) : attente FIFO non instrumentée
entre draw et submit. (b) contredite (vblank propre), (c) contredite
(aucune activité IO/audio). `frames.bin` tranchera : fence GPU en
retard = (a) ; fence immédiate + reprise calée vblank 16,7 ms = (b) ;
draw étiré corrélé IO = (c).

| Spike | slowframe gap/draw/wait | Submit dt (méd.) | Trou FIFO / preuve |
|---|---|---|---|
| A 107,88 s | 86,1 / 22,1 / 64,0 ms (L28918) | 86,0 ms (38,6) | trou 66,8 ms L28914→L28916 |
| B 113,25 s | 79,9 / 24,7 / 55,2 ms (L26577) | 80,1 ms (40,7) | chunk 4432 = 53,4 ms (L26578) |
| A 128,33 s | 75,5 / 23,1 / 52,4 ms (L33260) | 51,8+54,3 (41,0) | pile FIFO en attente (L33336) |
| Calmes A/B | aucun slowframe | ≈37–41 ms | lignes FIFO continues, `usleep` routine |

# Threads Xbox : calme vs spikes (A+B, 12/12 17:15–17:20)

633+620 lignes `status: ppu` = **49+48 dumps / ~3,05 s** (pas 0,25 s).
Calme : 39 dumps sans spike ≥50 ms à ±1,5 s. Spike : 37 dumps à ≤0,5 s
d'un `slowframe:` (84/229 spikes couverts).

| thread | calme run/141/autre % | spike run/141/autre % |
|---|---|---|
| main_thread | 0/100/0 | 0/100/0 |
| MainThread | 82/18/0 | 89/11/0 |
| RenderQueue | 23/77/0 | 19/78/3 |
| audiops3 | 13/87/0 | 22/78/0 |
| StreamThread | 5/90/5 | 0/100/0 |
| file | 100/0/0 | 97/3/0 |
| textdb | 100/0/0 | 97/3/0 |
| CdStream | 100/0/0 | 100/0/0 |
| _gcm_intr_thread | 0/0/100 (130) | 0/0/100 (130) |
| Movie | absent | absent |
| BankLoader | 100/0/0 | 100/0/0 |
| term | 0/100/0 | 0/100/0 |

« running » de file/textdb/CdStream/BankLoader = échantillonné dans
`pthread_cond_wait` (Δsyscalls ≈0/3 s) : attente, pas du travail.
RSX/FIFO (`NtWaitForSingleObject`) : 62 % calme, 57 % spike — inchangé.

**Thread fautif : aucun visible.** Écarts calme→spike ≤9 pts (audiops3) ;
streaming (file/CdStream) identique. Les spikes se divisent en
`draw≈gap` (84/229) et attente pure `draw<30 ms` (156/229), sans signature
PPU distincte.

**Cohérence budget** (draw ~22 ms, frame ~39,8 ms, attente ~17,8 ms) : oui —
PPU en usleep/cond_wait pendant le record (thread hôte absent des dumps) ;
draw>22 ms dans 58/146 lignes `renderer per frame`.

**Manque** : 3,05 s ≫ durée d'un spike ; Movie/Bink jamais dumpés
(ids 0x100000a–c absents). Dump déclenché par `slowframe:` requis.

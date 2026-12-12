# File de tests Xbox — variantes de DLL

Règle : une variante = **un seul** changement par rapport à `c36ba73b` (`76ae9448`).
Chaque sous-agent patche, build dans son bac Harbor, vérifie (md5, taille,
build-id, `diff --stat` sans `lv2/` sauf but explicite), livre un paquet de
test (lien signé, md5, build-id, ce qui change, ce qu'on doit voir).
Rien sur noext. Session 5–8 min, marche + conduite, sonde `frames.bin`,
restauration `c36ba73b` prouvée, verdict automatique.

## Référence (une fois)

| # | variante | sous-agent | état | verdict |
|---|---|---|---|---|
| V0 | `c36ba73b` + sonde `frames` (SLOW=0, CSV flushé) | sessionframes (correction) | build en cours | — |

## File

| # | variante (un changement) | sous-agent | état | verdict |
|---|---|---|---|---|
| V1 | pré-création pipelines/modules au chargement | precreate | **DLL prête** `precreate-1711` md5 `d0d6743e…` (review corrigée : snapshot plan, budget init 2 s, provenance `poll_wait.h`) | à tester |
| V1b | pré-création + sonde frames | precreate-probe | build en cours | — |
| V2 | découplage attente vblank du FIFO (`flipdecouple`) | flipdecouple | branche `ece7c9ca`, paquet à livrer | à tester |
| V3 | chunk de submit 400 → 800 (moins de flushs) | chunk800 | dispatché | — |
| V4 | cache de pipelines D3D12 persistant (si wgpu le permet) | pipecache | dispatché | — |
| V5 | réduction du `record` (levier médiane) | record | à dispatcher après diagnostic | — |
| V6 | chunk de submit 400 → 1600 (moins de flushs que V3) | chunk1600 | **DLL prête (rebuild)** `chunk1600-1812` md5 `d806128d2dbf53bf4bf0ac1eb1c34fc3`, 63 578 624 o, build-id `chunk1600-1812`, NAS `_candidates/gta/` (branche `perf/chunk1600`). NB : `chunk1600-1811` (`b4d4af04`, build win32/cache contaminé) crashait au boot — écartée | à tester |

## Protocole de session (≤10 min, autorisation permanente)

1. verrou `console.lock` ; refus Grove étranger ;
2. déploiement DLL par flux (md5 relu), sentinelle `sessionframes` ;
3. monde (`draws>1M`, `flips>2000`) ; marche 60 s + conduite 60 s ;
4. récupération `session/frames.bin` + log + captures t0/t30/t60/t90/t120 ;
5. suppression sentinelle, restauration `c36ba73b` (md5 relu), verrou rendu ;
6. verdict <2 min : histogramme ≤33,4 / 33,4–50 / ≥50, p50/p99, draw, spikes
   classés (shader / draw / attente), `SLOWCREATE`, `pipelines created`.

## Résultats connus (référence)

- c36ba73b, marche 94–151 s : 2,8 % ≥50 ms, draw 22,0 ms, frame méd. 39,8 ms.
- Sonde 17:56 (biaisée par 1 183 logs `slowframe`) : marche 2,4 % ≤33,4,
  72,5 % 33,4–50, 25,1 % ≥50 ; draw méd. 27,2 ; conduite 5,7 / 91,6 / 2,7.
- Les gros spikes sont corrélés à `CreateRenderPipeline` (~139 ms, max 741)
  et aux 81 créations en rafale ; `record` = 15,5 ms/image.

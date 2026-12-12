# NEXT-LEVER — V10 vtxcache2-1839

Analyse seule (`precreate-session/A|B/ps3base.log`, fenêtres verdict A 91,8–148,8 s / B 94,2–151,2 s). Aucun run.

## B : 48 slowframes (≥50 ms)

40 gaps 50–67 ms, 3 à 67–100, 5 ≥100. Draw méd. 27,5 ms, gap 54,5, attente 27,0. `renderer` draw méd. 25,0 ms ; `phases` : record 16,5 (66 %), vertices 3,7, textures+ubo 3,9, programs 0,5. `vtxcache` ~96 % hits, saved 5,0 MB, plafond 4 096 entrées. FIFO busy 79,8 %, sémaphore 0 %. Sonde 2,42–2,68 vb/flip. Spikes ≥100 ms : 5/5 draw-dominés à <0,3 s d'un `shader dumped`, uploads ≤2, zéro `SLOWCREATE` en fenêtre.

## A→B

Slowframes 54→48, sonde 2,28→2,25 vb/flip (fenêtres non comparables, draws/frame −13 %). Vertices 1,7→3,7 ms, record inchangé 16,7→16,5. FIFO, textures, programs, 17 SLOWCREATE identiques.

## 3 vb restantes (16 %)

22/48 draw-dominées (dont 5 spikes shader), 26 attente-dominées (15 draw <25 ms). Bornes : record −50 % ⇒ −8 ms ; vertices −3,7 ; bind −3,3 ; pré-création ⇒ 5 pics ≥100 ms.

## Levier : chunk 800

DLL `chunk800-1807` prête (V3, préflight OK). Record = 66 % du draw : flushs /2 ⇒ draw −1,5 à −2,5 ms, % à 2 vb 84 %→88–90 %, slowframes ~48→35–40. Preuve : histo `frames.bin`, `phases record`, slowframes. Kill-switch `PS3BASE_WGPU_CHUNK_DRAWS=400`.

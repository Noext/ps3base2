# SPIKES-EVIDENCE — le temps hors `draw` (run 266, `ppureg2-2400`)

**Synthèse : les pics sont +36 ms additifs, isolés, invariants entre builds, sans signature graphique ni écriture disque ; la mesure de la phase dominante est en cours (`frameprobe2`).**

180 dernières secondes, thread `[17836]`, frames bornées par `submit(frame): exit` : 4 596 frames,
p50 38,7 ms, 68 ≥50 ms.

| cohorte | gap | draw | présent | fence | reste | plus gros trou |
|---|---|---|---|---|---|---|
| normale (<50 ms, n=4528) | 38,7 | 25,7 | 0,0 | 0,0 | **13,0** | 16,6 |
| ≥50 ms (n=68) | 58,3 | 25,7 | 0,0 | 0,0 | **32,6** | 30,7 |
| 30 pires | 74,5 | 25,6 | 0,0 | 0,0 | **48,9** | 33,2 |

`présent`/`fence` sont des **sondes mortes** : `frame timing` imprime `draws 0, present 0, fence 0` sur
898 lignes, `last_fence_wait_ms` n'étant alimenté que par le présenteur Vulkan, absent en headless.

Trous >1 ms sans aucune ligne du thread (ms/frame) et module où ils finissent :

| trou se termine avant | normale | 30 pires | contenu |
|---|---|---|---|
| `submit(frame): enter` | 10,4 | 19,0 | `end_pass`+`CommandEncoderFinish`+`stageu_flush` |
| `drawprof2` | 5,9 | 10,8 | draw unitaire hors compteur `chunk` |
| `final bind` | 4,7 | 8,7 | bind group / upload |
| `chunk` | 3,7 | 7,5 | 1 chunk sur 4 loggé |
| `frame timing`+`counters` | 2,3 | 10,2 | dumps de stats |
| autres threads | 1,3 | 6,3 | dumps PPM, status (biais de largeur) |

6–8 lignes par frame : 72–83 % de la frame est un trou **sans ligne**, le journal n'est pas le coût.
Aucun marqueur `wait/lock/sem/queue` ; `lwprobe … all zero`.

`chunk` : 1 sur 4 (delta toujours 4) ⇒ somme 8,1 contre `draw` 25,7 : `draw` est juste.

**Sommeils : aucune conclusion par absence.** `usleep caller` est échantillonné **1 sur 500**
(`process.cpp`) : taux à **×500**, une frame sans ligne ne prouve rien ; « 6 des 68 images » est retiré.
`0x191a4` = thread 13108 (`cellSysutilCheckCallback`), les autres `lr` = backoff de file vide, slot
audio, attente de flip. Aucune ligne `spu`/`audio`/`ppu`.

## Causes candidates

1. **Finalisation hors chrono `draw`** — `end_pass`+`CommandEncoderFinish`+`stageu_flush`
   (`wgpu_backend.cpp:5169`) : 10,4 → 19,0 ms, jusqu'à 73,5. *Mesure :* une ligne
   `finish %.2f ms flush %.2f ms chunks %d`.
2. **Backpressure de l'anneau de staging** (`ring_retired 0`). *Mesure :* y ajouter l'occupation de
   l'anneau et `ring_retired`.
3. **Coût inter-draw** — bind/upload ou rafale PPU, 10,6 → 19,5 ms à draws constant.
   *Mesure :* horodater le 1er et le dernier draw de la frame.

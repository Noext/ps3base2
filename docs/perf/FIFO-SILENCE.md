# FIFO-SILENCE — où le thread FIFO peut dormir sans log (analyse statique)

Spikes Xbox : A 107,88 s (silence 66,8 ms `final bind`→`submit enter`),
B 113,25 s (~55 ms), A 128,33 s (51,8/54,3 ms). Chemin : `final bind`
(wgpu_backend.cpp:5217, *dans* `bind_for`, donc avant la fin du draw)
→ fin du `draw()` → chunk/`present_frame` (`submit(frame): enter`,
wgpu_backend.cpp:6644) → `flush_all_live()` :6645 → `live_flush_pass` :
1579 (`stageu_flush` :812 = `wgpuQueueWriteBuffer`, `Finish`, `wgpuQueueSubmit` :1595).

| Point (fichier:ligne) | Attendu | Débloqué par | 50–67 ms ? | Silence ? |
|---|---|---|---|---|
| `semaphore_wait` rsx.cpp:306-330 (méthode 0x68, :414) | mot guest `== valeur` | PPU guest | **Oui** | Oui : seul `LOG_DEBUG`, aucun compte/timer sauf TDR 1 s |
| `TextureDecodePool::sync` rsx_renderer.cpp:1906-1930 (via `execute` :398/:401, `sync_decodes` :5608) | `pending_==0` | threads décode | Oui | Oui : spin `_mm_pause`, aucun log |
| `lock_group` reservation.cpp:114-128 (via `LineReader::read` :485, `store_locked` :291) | spinlock groupe | PPU (store) | Rare (spin, pas d'attente) | Oui |
| `idle_wait` rsx.cpp:525-533 (`get==put` :622) | put guest avance | PPU guest | **Oui si put retardé** | Oui : yield puis `sleep_us(1000)` |
| `wgpuQueueSubmit` :1595 | file D3D12 wgpu | GPU/driver | Possible (<1 ms mesuré) | Oui |
| `NtWaitForSingleObject` (pile) | inconnu (cf. §2) | ? | Voir §2 | Oui |

Écartés : `poll_until` :914/`readback` :6564 et `read_frame` :7210
(autre thread) — jamais entre draws et submit Xbox ;
`wgpuDevicePoll(false)` :1041 (non bloquant) ; `sleep_ms(0)` = `Sleep(0)`
host.cpp:212 (yield, aucun timer) ; `g_frame_mu` :7065 (capture, hors trou).

## 1. `NtWaitForSingleObject` en calme (27/49)

Sur Windows, `std::mutex`/`condition_variable` et `WaitForSingleObject`
débouchent sur `NtWaitForSingleObject` — le symbole ne nomme pas l'objet.
Dans le chemin FIFO, les candidats sont : (a) le timer de `host::sleep_us`
(hostsleep.cpp:72/:85, `WaitForSingleObject(INFINITE)`) atteint via
`idle_wait` (rsx.cpp:531, 1 ms) après 256 yields ; (b) un mutex
`g_frame_mu`/log ; (c) la file interne wgpu/D3D12 pendant `QueueSubmit`
ou `QueueWriteBuffer`.

Le calme (~6 ms = chunk médian) s'explique par (a) : entre deux chunks le
FIFO attend le `put` guest, qui arrive en quelques ms — le thread dort
dans `idle_wait` et la pile montre `NtWaitForSingleObject`. Le spike
(50–67 ms) serait la même attente prolongée : le `put` ne vient pas
(le guest produit en retard, ou le thread est désordonnancé), et l'endroit
exact (idle vs submit) reste indécidable sans horodatage — d'où §3.

## 2. Instrumentation `frames-timeline` (2–3 points)

| Champ CSV (par image) | Point | Ce que ça prouve |
|---|---|---|
| `put_wait_us` | entrée/sortie du `get==put` (rsx.cpp:622-625) | trou = attente du put guest (PPU en retard) |
| `submit_us` (+`stageu_us`) | autour de `wgpuQueueSubmit` :1595 / `stageu_flush` :812 | trou = file GPU/stageu, pas le guest |
| `sema_wait_us` (+`sync_wait_us`) | `semaphore_wait` :306 / `sync()` :1906 | trou = sémaphore guest ou décode bloqué |

Si `put_wait_us` absorbe le trou, le fix est côté guest (rythme de
production) ; si `submit_us`/`sema_wait_us` l'absorbe, il est dans
notre pipeline. Aucun run effectué pour cette analyse.

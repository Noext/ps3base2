# FIFO-SILENCE — blocages FIFO entre draws et submit (analyse statique)

Spikes Xbox A 107,88 s / B 113,25 s / A 128,33 s : silence 50–67 ms
entre `final bind` (wgpu_backend.cpp:5217, *dans* `bind_for`) et
`submit(frame): enter` (wgpu_backend.cpp:6644), puis `flush_all_live`
:6645 → `live_flush_pass` :1579 (`stageu_flush` :812, `Finish`,
`wgpuQueueSubmit` :1595).

| Point | Attendu | Débloqué par | 50–67 ms ? |
|---|---|---|---|
| `semaphore_wait` rsx.cpp:306 (méthode 0x68 :414) | mot guest ==valeur | PPU guest | Oui, silencieux (TDR 1 s) |
| `TextureDecodePool::sync` rsx_renderer.cpp:1906 (via `execute` rsx.cpp:398) | `pending_==0` | threads décode | Oui, silencieux |
| `idle_wait` rsx.cpp:525 (`get==put` :622) | put guest | PPU guest | Oui si put retardé |
| `lock_group` reservation.cpp:114 (`LineReader` :485) | spinlock groupe | PPU store | Rare, spin |
| `wgpuQueueSubmit` :1595 | file GPU wgpu | GPU/driver | Possible, <1 ms mesuré |

Écartés : `poll_until` :914/`readback` :6564 et `read_frame` :7210
(autre thread) ; `DevicePoll(false)` :1041 non bloquant ;
`sleep_ms(0)`=yield host.cpp:212 ; `g_frame_mu` :7065 hors trou.

## NtWaitForSingleObject en calme (27/49)

Sur Windows, mutex/condvar/timer convergent sur
`NtWaitForSingleObject` : l'objet n'est pas nommé. Candidats FIFO :
timer `host::sleep_us` (hostsleep.cpp:72/:85) via `idle_wait`
(rsx.cpp:531, 1 ms après 256 yields), mutex `g_frame_mu`/log, file
wgpu pendant submit/write. En calme (~6 ms), le FIFO dort en
`idle_wait` en attendant le `put`, qui vient vite : même pile, courte
attente. Le spike prolongerait cette attente (put tardif ou thread
désordonnancé) ; idle vs submit reste indécidable sans horodatage.

## Instrumentation frames-timeline (priorités)

| Champ CSV | Point | Preuve |
|---|---|---|
| `put_wait_us` | `get==put` rsx.cpp:622 | trou = put guest tardif |
| `submit_us`, `stageu_us` | `wgpuQueueSubmit` :1595, `stageu_flush` :812 | trou = GPU/stageu |
| `sema_wait_us`, `sync_wait_us` | :306, :1906 | trou = sémaphore/décode |

Aucun run effectué.

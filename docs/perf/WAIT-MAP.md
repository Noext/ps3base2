# WAIT-MAP — attente 17,76 ms/image sur `76ae9448`

Budget A (`c36ba73b`) : 39,78 = draw 21,98 + attente 17,76.

## 1. Attentes

- **FIFO vide** `lv2/rsx.cpp:620-625`, `idle_wait:525` → `put` guest.
- **Sémaphore** `rsx.cpp:306-330`, appel `:414` → valeur guest.
- **`pending_flip`** `rsx.cpp:265-266`, levée vblank `935`.
- **Grille unlock** `rsx.cpp:252-263` `sleep_until_ns` → échéance.
- **`present_frame`** `wgpu_backend.cpp:5043,5076,5082,5084-5125,5327` → fin CPU/vsync.
- **Verrous** `presenter.cpp:1368` `g.m`, `g_frame_mu`.
- **Poll** `wgpu_backend.cpp:522` ring, `:396` init/readback → fence.

## 2. Signaux Xbox (pollless B vs A)

Marche : idle 23/13 %, sleeps/s 203/123, horspaquets 2 % ; vblank 2,4–2,6/flip, retard ≤2,6 ms ; submit 0,3/0,4 ms ; résidu 28/32 ms ; sémaphore 0 %.

Exclus : sémaphore, fence Vulkan, grille, hors-paquets. Reste : `put`, tail, Fifo, préemption.

## 3. Hypothèse → variante

| Hypothèse | Variante | Signature | Risque |
|---|---|---|---|
| Réveil `put` | `putspin` | hits %, sleeps/s ↓ | CPU |
| Famine hôte | `procprio` | fam.2 ↓ seule | masque cause |
| Tail avant present | `earlypresent` | presentprof ↓ | release différé |
| Grille 2 vb | `sublock` | vb/flip→2,00 | +16,7 ms |
| Poll/draw | `pollless` | **testée : nul** | fences |
| Decode vertices | `vtxoffload` | vertices ↓ | pool |
| `wtex` rafale | `texbatch` | uploads ↓ | stale |

## 4. Ordre + manque

`putspin` → `earlypresent` → `procprio` → `sublock`. `pollless` rejetée ; après : `vtxoffload`, `texbatch`. Manque : sonde/image (CSV vide), `presentprof`, fence wgpu.

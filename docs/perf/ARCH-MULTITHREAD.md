# ARCH-MULTITHREAD — encodage wgpu parallèle (analyse, aucun run)

**Verdict : voie réelle, bornée ; complexité/risque élevés.** Gain net 3–7 ms (N=3) : ≥3 vb ≤5 % plausible seulement cumulé, ≈0 impossible. Image identique si l'enregistrement parallélise, la soumission non.

## 1. Faisabilité (wgpu-native v29.0.1.1)

En-tête fournisseur (`third_party/wgpu-native` gitignoré, `CMakeLists.txt:381`) : `wgpuDeviceCreateCommandEncoder` (:6286), `wgpuCommandEncoderBeginRenderPass` (:6196), `wgpuCommandEncoderFinish` (:6206), `wgpuQueueSubmit` (:6464), `wgpuRenderPassEncoderExecuteBundles` (:6530). Un `Device`, un `Queue` (`wgpu_backend.cpp:3164`) : un encoder par thread, `CommandBuffer` soumis ordonné. Même cible : passes Load→Store chaînées, jamais ouvertes ensemble (un seul `g.encoder`/`g.pass` aujourd'hui, :204-205,1097). Bundles exclus (`BUNDLES-FEASIBILITY`). Thread-safety non garantie (callbacks quelconques :472-476) : créations `BindGroup`/`Pipeline` parallèles non prouvées — thread principal seul.

## 2. Découpage GTA

Tranches contiguës intra-segment-cible (`make_targets`), jamais par état (réordonne le compositing). Capture copiée obligatoire : pointeurs `DrawInputs` non survivants (:755-762). Le principal copie vertex/index/uniforms, réserve les offsets ring, résout pipelines/textures/bind groups ; les workers n'émettent que `Set*`/`Draw*`. Xbox : 8 cœurs Zen 2 déjà chargés (OS/UWP, émulation) : 2 workers prudents (+principal), 3–4 seulement si mesuré.

## 3. Gain : `gain = E·f·(1−1/N) − C`

E=13–17 ms ; f≈0,5–0,7 (FFI seule) ; C≈0,5–1,5 ms (passes/fusion/jointure). Micro-leviers 3,1–4,6 ms non prouvés (`STATUS-0400`) : cumul optimiste ≈6–12 ms — ≤5 % (9–16 ms) possible, jamais garanti ; plafond <17 ms ≪ 35–50 ms : ≈0 hors de portée.

| N workers | Gain brut E·f·(1−1/N) | Net (−C) |
|---|---|---|
| 2 | 3,3–6,0 ms | 2–5 ms |
| 3 | 4,3–7,9 ms | 3–7 ms |
| 4 | 4,9–8,9 ms | 4–8 ms |

## 4. Risques

État séquentiel unique : bump ring (`ring_upload`, :576-649), flush `stageu` (:308-324), `clear_bind_cache` (:111-119) — jointure avant tout release (`present_frame`, :5523-5541). GPU : 512 Mio dédiés, 230 utilisés, ring 64 Mio (:585-606) : ring partagé partitionné, jamais N rings. Un submit ordonné, `Begin/End/Finish` ×N. D3D12 : contention possible des heaps de descripteurs wgpu-hal sous créations concurrentes ; offsets dynamiques distincts par tranche.

## 5. Première étape

Micro-sonde console : 2 threads, encoders propres, même cible, submit ordonné — scaling `CreateBindGroup`/`SetBindGroup`, zéro erreur. Puis prototype `PS3BASE_WGPU_MT_ENCODE=2`, N=2, frontières de chunk (:4715-4755), repli actuel, hash d'image identique exigé.

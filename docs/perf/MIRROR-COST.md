# MIRROR-COST — le « mirror » est le rendu wgpu (76ae9448, analyse, aucun run)

Verdict : **non retirable à image identique sur Xbox**. Mirror = `wgpu::draw(win)` (`wgpu_backend.cpp:4092`, `rsx_renderer.cpp:4694`) : rejeu complet du draw décodé. Console : Vulkan `vk_nop` (`g_enabled=false`), `uwp_entry` force `PS3BASE_WGPU=1`+panel — retirer = noir. (Bureau, `PS3BASE_WGPU` unset : Vulkan seul, identique, hors cible.)

Par draw : `pipeline_for`, `begin_pass`, copies ring vertex/index, `bind_for` (4 uniforms, 16 `add_pair`, clé BG `std::string`+`std::map`, `SetBindGroup`), `DrawIndexed`, submit/400–800. FFI wgpu ≤0,44 ms/img (`BUNDLES-FEASIBILITY@396052b9`) : les 15–20 µs sont copies + CPU, pas appels.

`before` (8 µs) = `draw()` avant l'appel : décode/bind (phases 0–5, 7), DynState `vk_nop`, remplissage `win` (~2 µs ; `texture_regs` ×2/unité). Aucun verrou chaud.

| Poste | µs/draw | ms/img @1050 | Retirable ? |
|---|---|---|---|
| `wgpu::draw` entier | 15–20 | 15,8–21,0 (plafond `record` 17,7) | Non (Xbox) |
| `before` : décode amont | ~6 | ~6,3 | Non (alimente le rendu) |
| `before` : remplissage `win` | ~2 | ~2,1 | Partiel (1 relevé `texture_regs`) |
| Sondes/allocation chaudes (76) | inclus ci-dessus | — | Oui : `mirror-lite` |

**Variante `mirror-lite`** (image identique) : porter `5a750c03` (`perf/mirror`, descendant de `76ae9448`, absent de HEAD) — sondes gatées, `be[44]`/`dyn[4]` fixes, clé BG hachée + memo, `StageU` sans zero-fill, `dummy_view` O(1). Banc Harbor RADV : 16,55→8,4–9,2 µs/draw (−7,7…−8,5 ms/img), non mesuré Xbox/D3D12. Kill-switch : `PS3BASE_WGPU_DRAW_PROBES=1` réactive les sondes.

Besoin `VB-SAVING-SIM@10ab3adc` : 9–16 ms (≥3 vb ≤5 %), 35–50 ms (≈0). `mirror-lite` (~8 ms) + micro-leviers non prouvés (3,1–4,6 ms) : bas du jalon au mieux, jamais ≈0. Re-mesure ABBA Xbox requise avant tout cumul (`UNIFONE-NULL@37c879f4`).

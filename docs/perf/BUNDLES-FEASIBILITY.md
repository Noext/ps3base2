# BUNDLES-FEASIBILITY — bundles wgpu/D3D12 vs ≥3 vb ≈ 0 (analyse, aucun run)

Verdict : **non faisable** en levier ≥3 vb. L'API est complète et exportée par la DLL v29, mais un bundle fige pipeline, bind groups, buffers et offsets dynamiques à l'enregistrement — or chaque draw GTA réserve des offsets ring frais (uniforms, vertex, index) : réutilisation multi-draws ≈0, bundle mono-draw sans gain net.

| Point | Relecture |
|---|---|
| API v29.0.1.1 (`webgpu.h`, DLL [76][136-154][165]) | `wgpuDeviceCreateRenderBundleEncoder`, `wgpuRenderBundleEncoder{SetPipeline,SetBindGroup(+dyn),SetVertexBuffer,SetIndexBuffer,SetImmediates,Draw,DrawIndexed,DrawIndirect,DrawIndexedIndirect,Finish}`, `wgpuRenderPassEncoderExecuteBundles` |
| Limites | Descripteur fige `colorFormats/depthStencilFormat/sampleCount/depthReadOnly/stencilReadOnly` ; pas de `SetViewport/Scissor/BlendConstant/StencilReference/OcclusionQuery` sur l'encodeur bundle |
| Draws bundle-ables (≈1050/img) | Multi-draws ≈0 % (offsets ring strictement croissants, `STATEMEMO-DEAD`) ; mono-statiques ≤5-10 % généreux |
| Gain | FFI wgpu ≤0,4 µs/draw ≈0,44 ms/img (`DRAW-COST`) ; borne irréaliste copies incluses 13-17 ms. Besoin : 9-16 ms (≥3 vb ≤5 %), 35-50 ms (≈0) ; leviers connus 5,5-7,0 ms |
| Risques | Invalidation à chaque write ring / éviction texture (`clear_bind_cache`), rétention des buffers empêchant le retrait du ring, un bundle par configuration de cible, replay D3D12 non exercé sur la cible |

Alternative : pile des leviers mesurés (5,5-7,0 ms), puis retrait de draws sous accord visuel, ou objectif révisé (`PRODUCT-DECISION` d).

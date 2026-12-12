# D3D12 par appel — les ~7 µs/draw non chiffrés (base76, sonde Xbox)

Mirror 17,4 µs/draw (`MIRROR-BREAKDOWN`) = chunkpost 6,66 + bind_for 6,04 +
bind+vert 1,40 + reste ~3,6. Copies ~2,6 + hash ~0,5 déjà comptés
(`MIRROR-COPIES`). Question : où passent les ~7 µs « d'appels wgpu/D3D12 » ?

## Ce qui est mesuré par draw (log `ps3base.log`, régime)

| Appel (site) | Mesure directe | µs/draw |
|---|---|---|
| `SetPipeline` (`wgpu_backend.cpp:5933`, élagué si identique `:5931`) | `drawprof pipeline` | 0,00–0,01 |
| `SetVertexBuffer` ×1 entrelacé (`:6058`, sinon N slots `:6110`) | inclus `bind+vert` 0,001–0,002 ms | ≤0,3 |
| `SetIndexBuffer` (`:6120`) | `drawprof index` | 0,000 |
| `SetBindGroup` (`:5275`/`:5405`, élagué `:5262`) | `bind_for set` (diff 5000 draws) | 0,07–0,11 |
| `SetBlendConstant` (`:6198`, élagué `:6195`) | `drawprof tail blend` | 0,000 |
| `DrawIndexed` (`:6207`) | `drawprof tail enc` | 0,000 |
| `begin_pass`/`guard_sampled` (`:5927-5928`) | **non chronométrés** | ? |
| `chunkpost` : `stageu_flush`+`flush_all_live` (`:6305-6307`, chunk 400 `uwp_entry.cpp:398`) | ledger `chunkpost` | 6,6 |

`bind_for detail` en régime (différences sur 5000 draws, fin de log) :
uniform 2,15 + units pures 3,10 (dont upload 0,02/0,83 appel) + cachekey 0,25
+ set 0,09 ≈ 5,6 µs, cohérent avec tail-bind 6,0 (double comptage units
assumé, `:5238`). `callperf`/`appels/trame` : compteurs à zéro dans ce log
(`PS3BASE_CALL_PERF` non armé, `CALLCOUNTER-PROBE.md`) — **aucun comptage
d'appels par draw n'existe** ; `encoders` vivants 0–12, `bindgroups` ~1400.

## Ce qui s'exécute en aval (wgpu-hal dx12, lecture seule)

Chaque `wgpuRenderPassEncoder*` traverse wgpu-core (validation + bookkeeping)
puis wgpu-hal : `SetPipelineState`+`IASetPrimitiveTopology` immédiats
(`command.rs:1245-1255`), `IASetIndexBuffer` (`:1274`), `OMSetBlendFactor`
(`:1323`), vertex buffers **différés** jusqu'au draw (`prepare_vertex_buffers`
dans `prepare_draw:131`, `:1279-1290` ne fait qu'écrire un état sale),
root elements appliqués au draw (`update_root_elements:175`, boucles
`SetGraphicsRoot*` par élément sale jusqu'à `dirty_root_elements` vidé) ;
`ResourceBarrier` seulement aux transitions de passe/copy (`:452,507,1090`),
pas par draw. Le coût par draw est donc borne par les appels déjà existants
ci-dessus, pas par des barriers supplémentaires — sauf `prepare_draw`, qui
rejoue à chaque `DrawIndexed` tout l'état marqué sale par les `set_*`
précédents.

## 3 causes probables des ~7 µs, actions, bornes

| # | Cause | Action mesurable Linux | Gain borné µs/draw | Risque fidélité |
|---|---|---|---|---|
| 1 | `begin_pass`+`guard_sampled_before_draw` non chronométrés (`:5927`, scans `g_live_passes`/`g_pending_pass` ×16 unités `:2024-2068`, `live_ensure_order_ready:1677`) + têtes de `draw()` avant `t0` (pipeline lookup, interleave) : c'est le « non couvert » ~3,6 + units pures non-upload ~3,1 | Chronométrer ces deux blocs (ledger) puis court-circuiter le scan si `texture_offset` tous nuls / passe déjà ouverte sans partage (déjà le cas `:1876`) ; A/B rejeu Linux | 0 à 3,6 (plafond = non couvert) | Faible si garde-fous comptés ; moyen si élision de flush |
| 2 | Rejeu d'état au draw dans wgpu-hal (`prepare_draw`→`prepare_vertex_buffers`+`update_root_elements`) : chaque `SetVertexBuffer`/`SetBindGroup` ne coûte que le dirty-flag, payé au `DrawIndexed` suivant — expliquerait `enc≈0` avec un coût réel ailleurs | Réduire les `Set*` émis par draw : toujours 1 seul `SetVertexBuffer` entrelacé (déjà `:6058` quand `ndeclared≥2`), élaguer `SetIndexBuffer` si buffer/offset inchangés (aujourd'hui inconditionnel `:6120`), élaguer `SetBlendConstant` déjà fait `:6195` ; vérifier sur Linux via compteurs `callperf` existants (`:145`) | 0 à ~1,5 (1 set/draw en moins) | Faible (élision d'identique) ; nul n'est mesurable sans sonde `callperf` armée |
| 3 | `SetBindGroup` répété malgré le cache : hits 2 788 593 / miss 1 406 (fin de log) mais `set` mesuré 0,07–0,11 µs/draw seulement ; le coût réel est le rejeu root-elements au draw (cause 2), et l'expérience offsets dynamiques a déjà coûté 0,52→10,1 ms/draw (`:407`) — à ne pas retenter | Ne pas toucher au binding ; mesurer d'abord (cause 1/2). Si un gain est prouvé : bind groups à offsets dynamiques seulement sur passes mono-draw, jamais en rejeu partagé | 0 à 0,1 prouvé ; reste non mesurable | Élevé si offsets dynamiques (mesure négative datée) |

**Non mesurable sans sonde** (à dire clairement) : la répartition exacte des
~3,6 µs « non couverts » entre `begin_pass`, `guard_sampled`, têtes de
`draw()` et rejeu hal au draw ; tout gain chiffré au-delà des bornes
ci-dessus ; l'effet d'une validation wgpu-core désactivée (aucun knob lu
dans le backend — `WGPUDeviceDescriptor` `:4358` ne fixe que limites et
callbacks ; wgpu-native release ne s'y prête pas depuis ce code).

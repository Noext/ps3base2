# RINGMAP-CODE-REVIEW — audit `ringmap-0455` (`cc4c0ed2`), aucun run

Verdict : **à corriger** — ne pas lancer la session en l'état.

Les cinq dé-maps annoncés précèdent bien submits et reuse. Deux défauts
bloquants subsistent. Après le premier `Unmap`, `ringmap_try_write`
rappelle `wgpuBufferGetMappedRange` : invalide sans re-map, impossible en
usage `Vertex|Index|Uniform`, donc refus au deuxième segment. Le repli
latché écrit alors par `QueueWriteBuffer` (`stageu_flush`, `bind_for`)
vers un ring créé sans `CopyDst` : écritures rejetées en silence, image
corrompue sans crash — exactement le risque visé. Le journal aggrave :
un seul drapeau `g_ringmap_logged` sert le succès `INFO` et le refus
`WARN` ; après un premier succès, le refus est muet. Oublis réels :
`stageu_flush` directs pouvant verser dans un ring encore mappé, et
`release_frame_buffers` sans garde. Les autres submits ne référencent
pas le ring : sûrs sur ce point.

Correctif minimal : au premier refus, recréer les rings en mode
historique (`CopyDst`, `mappedAtCreation=false`) pour rendre le repli
valide — ou ne mapper que des buffers frais par segment ; séparer les
drapeaux de journal ; dé-mapper dans `release_frame_buffers`.

| Site | Usage ring ? | Dé-map avant ? | Statut |
|---|---|---|---|
| chunk `draw` 4798 → submit 4806 | oui | oui | OK (1er segment) |
| fin de trame `present` 5150 → 5154 | oui | oui | OK (1er segment) |
| `readback` 5050 → 5051 | oui | oui | OK |
| reuse `ring_upload` 706 | oui | oui, avant pool | OK* |
| reuse `ring_reserve` 751 | oui | oui, avant pool | OK* |
| re-map `ringmap_try_write` 363 | — | `Unmap` déjà fait | **Bloquant** : `GetMappedRange` invalide après `Unmap`, aucun re-map possible en `Vertex\|Index\|Uniform` |
| repli `stageu_flush` 311 / `bind_for` 3594 | `QueueWriteBuffer` | — | **Bloquant** : ring créé sans `CopyDst` (681, 738), écriture rejetée, corruption silencieuse |
| `stageu_flush` directs 3522, 3526, 394 | `QueueWriteBuffer` | non | À corriger : peut verser dans un ring encore mappé en mode mixte |
| self-test 4124, 4150 | non (layout vide, copie texture) | oui via 5150 | OK ; « `g_ring` nul » inexact en `present`, conclusion intacte |
| overlay surface 5427, `WriteTexture` 5400 | non (texture `g.color`) | oui via 5150 | OK |
| `capture_frame_for_host` 5613 | non (texture→buf dédié) | n/a | OK re ring ; appelant `rsx_renderer.cpp:4644` en pleine trame, non audité avant |
| `read_frame` 5694 (thread capture 5499) | non (texture→buf dédié) | n/a | OK re ring ; concurrence préexistante hors ringmap |
| `panel_gpu.cpp` 56, 195 | non (device shell propre) | n/a | OK |
| resize `make_targets` (draw 4336) | non (clear dans encoder, aucun submit) | n/a | OK |
| `release_frame_buffers` 787 | pousse `g.ring` au pool | non (garde absente) | Fragile : appelants actuels dé-mappent avant (5150, 5050) |
| lectures CPU du ring | aucune : seul `GetMappedRange` ring = 363 ; autres = buffers dédiés | — | OK |
| journal refus | `WARN` une fois via `g_ringmap_logged` 365 | — | **Bloquant** : drapeau partagé avec `INFO` succès 373, refus muet après succès |

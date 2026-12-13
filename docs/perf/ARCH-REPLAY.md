# ARCH-REPLAY — batching / cache rejouable (analyse, aucun run)

`record` 17,7 ms/img sur `draw` 24,6 ms (`76ae9448`), ~1049 draws/img. Objectif 35–50 ms, jalon 9–16 ms, image identique.

## 1. Stabilité inter-trames

Aucun log ne la mesure : `drawgroups` = taille/distance, `slowdraw` = outliers, `pipememo` sans chiffre — `SetPipeline` déjà élagué (`g_cur_pipeline`, ≈0). Le code tranche (`STATEMEMO-DEAD`) : offsets du ring **strictement croissants par draw** ; deux draws consécutifs ne partagent ni offsets, ni VB, ni IB. Multi-draws ≈0 % ; mono-statique ≤5–10 % (≤50–105/img).

## 2. Faisabilité wgpu-native

API bundle complète dans la DLL v29 (`CreateRenderBundleEncoder`…`ExecuteBundles`), bundle rejouable. Mais il **fige** pipeline, bind groups, buffers, offsets, descripteur de cible (viewport/blend exclus). Or GTA change à chaque draw : VP/trame, modèle/lumière/draw, uploads frais au ring — ce qu'un bundle ne peut varier. `WGPUCommandBuffer` = usage unique.

## 3. Deux pistes

(a) **Cache par état stable** : vrai seulement si deux trames partagent buffers/offsets/uniforms — faux (§1). (b) **`drawbatch`** (`perf/drawbatch` 90f06687, bâti) : contigus de même état coalescés en un `DrawIndexed` (VB/IB recolés, flushs barrières, compteurs `merged/emitted/refused/saved_calls`). (b) n'exige que de la contiguïté intra-trame ; (a) en est un sous-cas non viable, sans cache. Non cumulables.

## 4. Risques

Write ring / éviction texture invalide tout bundle ; uniform manqué = image fausse. Un bundle retient les buffers du ring. (b) garde l'ordre par flushs ; rejeu D3D12 non exercé sur cible.

## 5. Conclusion

Ni (a) ni (b) n'atteignent 9–16 ms, a fortiori 35–50 ms. (a) ≈0, abandonner. (b) 0,5–2 ms/img si contigus nombreux, non mesuré — une session tranche. Déjà vérifiable sans session (déjà relu au code) : monotonie du ring, élagage `SetPipeline`, API dans `webgpu.h`. Non vérifiable sans session : taux de contigus et `saved_calls` réels.

| Piste | Couverture | Gain estimé | Complexité | Risque |
|---|---|---|---|---|
| (a) Cache rejeu tel quel | ≈0 % multi ; ≤5–10 % mono | <0,05 ms/img (borne FFI 0,44 ms à 100 %) | élevée | élevé (invalidation, rétention) |
| (b) `drawbatch` (bâti) | contigus intra-trame, inconnue | 0,5–2 ms/img si contigus nombreux | moyenne | moyen (ordre d'émission) |
| Pile leviers connus | — | 5,5–7 ms/img | faible | faible |
| Requis | — | 9–16 ms (jalon) ; 35–50 ms (objectif) | — | — |

# MIRROR-TRANSFER-PROBABILITY — quel lot transfère de RADV à D3D12 ?

Le gain de banc est combiné (−8,15 µs/draw) : **aucune part par lot n'est mesurée séparément** — l'ablation H0→H4 de `MIRROR-ISOLATION` n'a pas tourné, et le total inclut `_DUMMY`/`_CLOCKS`/`_MISC`, hors périmètre. HEAD `332a8eca` (code `bdc566d7`) ; `9221d290` absent. Classement par mécanisme seul.

`_STAGEU` supprime le zero-fill de `vector::resize` et réserve le span exact (pas la fenêtre 8160) : coût CPU pur, identique MSVC/libstdc++, indépendant du driver, et moins de remplacements de ring donc moins de `clear_bind_cache`. `_BE` remplace deux allocations `vector`/draw par des tableaux pile : réel mais faible des deux côtés. `_BGKEY` (clé fixe + hash + memo contre `string` + `map`) ne vaut que si la clé matche ; sa clé lite ajoute les tailles uniformes (plus stricte que l'historique) et, sous dx12, la réutilisation a coûté 10,1 ms/draw en `SetBindGroup` (0.8.15.0) : le driver écrase l'économie de clé. `_PROBES` : sondes déjà éteintes sur la base Xbox (`PS3BASE_WGPU_DRAW_PROBES` absent) ⇒ gain nul par construction.

**Avant la session, le dire** : si `_BGKEY` et `_BE` ne transfèrent pas, il reste `_STAGEU` seul, ~1–2 ms/image — pas −8 ms. Ne pas annoncer −8,15 µs/draw sur Xbox.

| Rang | Lot | Part de −8,15 | Transfert D3D12 | Mécanisme décisif |
|---|---|---|---|---|
| 1 | `_STAGEU` | non mesurée (combiné) | élevée | memset évité ; span exact ⇒ ring/cache préservés |
| 2 | `_BE` | non mesurée (combiné) | faible mais sûre | 2 allocs/draw supprimées, absolu petit |
| 3 | `_BGKEY` | non mesurée (combiné) | faible, incertaine | hits volatils + `SetBindGroup` dx12 ; clé plus stricte |
| 4 | `_PROBES` | non mesurée (combiné) | ~nulle | déjà off sur la base Xbox |

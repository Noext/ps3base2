# Réalignement archi — 76ae9448 (c36ba73b) vs perf/base76

Statique, aucun run. Réf. Xbox : `76ae9448` (`wgpu_backend.cpp` 5 727 l).
base76 = `76ae9448+0db9c388` (7 365 l, +2 496/−429 backend).

## 76ae9448 réel

- **Un seul encoder, une seule passe ouverte** : `g.encoder`/`g.pass`
  (`wgpu_backend.cpp:199-200`). `begin_pass():1042` no-op si passe ouverte ;
  `loadOp=Load` couleur+profondeur+stencil (`:1047-1061`, profondeur
  sauf `PS3BASE_WGPU_NO_DEPTH`). Changement de cible : `end_pass()` puis
  nouvelle passe **même encoder** (`make_targets():933,952`). `clear():4818`
  émet une passe vide dédiée dans l'encoder de trame (`:4890`), sans submit.
  Ordre = enregistrement ; **aucun flush producteur**, aucune passe vivante.
- **Flushs** : `present_frame():5002` (`end_pass():5036`, puis
  `Finish+Submit:5039-5045`) ; chunk périodique dans `draw()`
  (`:4665-4703`) : `stageu_flush()+end_pass()+Finish+Submit` tous les
  `PS3BASE_WGPU_CHUNK_DRAWS` draws. Valeur live UWP : **400**
  (`uwp_entry.cpp:396,398`, fonction active ; `:204,206`=800 morte sous
  `if(false&&preinit)`).
- **Caches** : bind groups `g_bg_cache` (`:105-106`, clé string, LRU tick,
  `frame_bind_groups:248` + retraite différée `bg_retiring[3]:254`) ;
  pipelines `Device.pipelines` (`:230`, `PipeKey`), modules VS/FS
  (`:212-213`) ; cibles `g_targets:767`, profondeurs `g_depths:793`,
  index `g_target_index:799` ; vues texture `g_views:2469` ; ring
  allocateur (`:264,272`, pool + retraite par submit). Mémo d'état partiel
  déjà présent : `g_cur_pipeline:806/4426`, `g_cur_blend:825/4582`
  (invalidés à chaque `begin_pass:1073-1074`).

## `record` 16,5 ms — sous-postes réels sur 76ae9448

`phase[6]` (`rsx_renderer.cpp:4711`, imprimée `:5835-5836`) = segment
après lookup pipeline jusqu'à `wgpu::draw()` inclus. Dans `wgpu::draw`
(`wgpu_backend.cpp:4093`) : pré (gate) → pipeline lookup (`t0-t1`,
`:4268/:4413`) → prof `bind_for`+uploads vertex (`t1-t2`) → index
(`t2-t3`, `:4503/:4521`) → tail (`:4557-4614` : bind_for, viewport/blend,
`DrawIndexed:4594`, compteurs) → bloc chunk (`:4655-4710`).
`bind_for(:3312)` sous-postes timers `:3416-3788` (uniform, units/upload,
cachekey, `SetBindGroup`). Le chunk inclut `Finish` (~76 % mesuré base76,
non re-mesuré 76ae) — mais sur 76ae le coût est `End+Finish+Submit`
**unitaire** (1 encoder), pas `flush_all_live`.

## base76 seul (non applicable à c36ba73b)

`LivePass:1442`, `PendingClear:1463`, `guard_sampled_before_draw:2011`,
`live_flush_pass:1579`, `flush_all_live:1608` — **0 occurrence sur 76ae**.
Passes multiples par cible, clears différés en `loadOp`, flush producteur
avant échantillonnage : absents. Tout gain/devis qui suppose ces
structures est base76.

## Variantes vs 76ae9448 (`merge-base --is-ancestor`)

Ancrées 76ae, sans base76 → applicables : `statememo, clearless,
chunk800, chunk0, chunkbudget, chunks, precreate(+probe), pollless,
putspin, interleave, fifoaffinity, asyncpipe, texthreads, ppuprio,
vtxcache2, flipdecouple, bind, state, pipe, targets, texbatch` —
diffs runtime ciblés (1-7 fichiers, pas de `LivePass`).
Contiennent l'arbre combiné (`14cb550a`/`57ce1cda`) → **non applicables
telles quelles** : `guard` (=base76), `passes`, `crossflush`,
`submitbatch`, `encoderreuse`, `flushless` (diff backend +2 500 l).
`guardless` : rien à court-circuiter sur 76ae (cf. VARIANT-GUARDLESS).

## Docs marquées

`RECORD-COMPOSITION.md`, `PASS-COUNT.md`, `PASSES.md` : notes base76
ajoutées. `XBOX-FRAME-BUDGET.md` : budget A=`c36ba73b` **applicable**
(colonne B base76 déjà signalée dans le doc). `XBOX-SPIKES.md`,
`NAS-CANDIDATES.md`, `NEXT-LEVER.md`, `LEVIERS.md`, `BEFORE-BREAKDOWN.md`,
`QUEUE-ORDER.md` : mesures Xbox ré-référence, applicables (B/base76
toujours signalé). `XBOX-TEST-QUEUE.md` : file réalignée ci-dessous.

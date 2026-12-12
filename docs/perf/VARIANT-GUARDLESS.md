# Variante guardless — absente de la référence Xbox (rien à livrer)

Base `76ae9448` (= `c36ba73b`, référence Xbox). Aucun build, aucun dépôt
NAS, aucun run. `diff` vide : la variante n'existe pas sur cette base.

## Vérification (`git show 76ae9448`)

- `guard_sampled_before_draw` : **0 occurrence** dans `runtime/`
  (`wgpu_backend.cpp` 5 727 lignes, aucun scan équivalent dans
  `rsx_renderer.cpp` ; le seul « guard » y est `std::lock_guard`).
- Passes vivantes / clears différés : **0** — pas de `LivePass`,
  `g_live_passes`, `PendingClear`, `g_pending_pass`, `live_flush_pass`,
  `live_shares_target`, `live_materialize_shared_clears`,
  `live_ensure_order_ready`, ni de compteur `draw_seq`. Il n'y a donc
  ni version ni masque « surface écrite / clear pendant » à consulter
  pour un early-out exact.
- Architecture `76ae9448` : **un seul encoder** (`g.encoder`) et une
  seule passe ouverte (`g.pass`). Un changement de cible fait
  `end_pass()`/`begin_pass()` sur le même encoder (`make_targets`,
  `clear()` émet sa passe dans l'encoder de la trame, sans submit).
  L'ordre d'exécution = ordre d'enregistrement : un producteur est
  déjà soumis avant tout draw qui sample sa surface, sans flush
  supplémentaire. Le poste « `begin_pass`+`guard_sampled` ≈ 3,6 µs/draw
  non couvert » de `RECORD-COMPOSITION.md` appartient à l'arbre combiné
  (`perf/guard` = `76ae9448`+`14cb550a`, `wgpu_backend.cpp` +2 082/−429),
  pas à la référence Xbox.
- Auto-échantillonnage sur `76ae9448` : `bind_for` lie directement la
  vue de la cible (`target_view_for_unit`, `g_target_index`) ; les
  scratch copies (`g_scratch_*`) ne servent qu'aux copies de frame au
  submit. Aucun scan 16 unités par draw du type de l'arbre combiné.

## Conséquence

Un early-out « exact » sur `76ae9448` serait un no-op (rien à sauter)
ou un faux équivalent (nouveau scan sans flush à éviter). Il n'est pas
livré : aucune DLL `guardless-<HHMM>`, aucun paquet
`_candidates/gta/`, aucun kill-switch `PS3BASE_GUARD_FAST`.

## Main rendue au fil principal

Le coût mesuré sur la console (`XBOX-FRAME-BUDGET.md`, fenêtres A/B
`c36ba73b`) doit être attaqué ailleurs, dans l'ordre :

1. **Attente au flip** — 17,76 ms/image (44,6 %), famille 2 des spikes
   (draw normal 22–25 ms, attente 40–64 ms). Sonde par image requise.
2. **Compilations de pipelines/shaders en jeu** — famille 1 des spikes
   (draw 86–158 ms, `shader dumped` corrélé, pics ≥100 ms).
3. **Médiane `record`** — 15,48 ms/image (38,9 %) mesurée sans le guard
   de l'arbre combiné ; les leviers déjà en file (`statememo-2023`,
   bind/VB/IB mémoïsés) restent les cibles valides sur `76ae9448`.

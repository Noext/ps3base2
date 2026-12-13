# STATEMEMO-DEAD — `statememo` inopérant sur `76ae9448` (écarté, ne pas construire)

Conclusion vérifiée par lecture du code de `76ae9448` (`runtime/src/gpu/wgpu_backend.cpp`), aucun run.

## Démonstration

1. **Les offsets du ring sont strictement croissants par draw.** `ring_upload`
   (:557) et `ring_reserve` (:637) alignent chaque allocation sur 256 octets
   (`kAlign = 256`, `aligned = ceil256(span)`), rendent `offset = g.ring_used`
   (:613/:668) puis avancent `g.ring_used += aligned` (:630/:669). Chaque draw
   réserve au moins un bloc aligné : l'offset ne peut que croître dans la passe
   (remise à zéro seulement sur réallocation du ring ou au submit, jamais entre
   deux draws consécutifs).
2. **Donc `statememo` ne peut jamais économiser.** Les `dyn[0..3]` viennent de
   `ring_reserve` (:3475, `dyn[bi] = boff` :3498), le vertex buffer de
   `ring_upload` (:4486), l'index buffer de `ring_upload` (:4507) : deux draws
   consécutifs ne partagent ni les offsets dynamiques, ni le triplet VB, ni l'IB.
   Une clé `(bg, dyn[0..3], vb, ib)` diffère à chaque draw par construction —
   `saved_bg`/`saved_vb`/`saved_ib` resteraient à zéro. Le mémo serait mort-né.
3. **Le reste est déjà élagué en base.** `SetPipeline` est gardé par
   `g_cur_pipeline` (:806, garde :4426) et `SetBlendConstant` par
   `g_cur_blend`/`g_cur_blend_valid` (:825-826, garde :4582) : rien à mémoïser
   de ce côté non plus.

## Le chiffre mal attribué

Le « poste 16,5 ms/img » de `EXEC-PLAN` S1 / `STACK-PLAN` / `RECORD-PLAN` est le
**total du `record`** mesuré sur base76 (`RECORD-COMPOSITION@8bac65ae`, bras A/B
non comparables : 1291 vs 1091 draws), recopié comme poste du levier — cf.
`RECORD-CLAIMS-AUDIT.md`. La borne réelle du poste appels wgpu est ≤0,4 µs/draw
≈0,44 ms/img (`DRAW-COST@ec0b1939` sur `76ae9448`).

## Pourquoi il ne faut pas le construire

Même construit et testé, le levier rendrait `saved = 0` dès la conception :
aucune session ne peut le valider. Partager les offsets entre draws exigerait de
changer la discipline d'allocation du ring (c'est l'objet d'`unifone`/`vslots2`,
pas d'un mémo d'état).

## Règle générale

Tout levier qui mémoïse un état doit d'abord **prouver que des draws consécutifs
partagent cet état sur la base cible** (lecture du site d'allocation dans le
code de la base, ou compteur sur la base avant de bâtir le levier) — et vérifier
qu'il n'est pas déjà élagué en base. Sans cette preuve, `saved = 0` dès la
conception : levier écarté sans run.

## Leviers `record` réellement viables (confirmé)

`unifone` (2,41 ms/img), `vslots2` (1,47), `texmemo2` (1,24), `bindmemo` (0,38)
— bornes `DRAW-COST@ec0b1939` sur `76ae9448`, non testées ; `ringmap`
(1,5–2,5 ms/img estimé, **en build**) ; `drawbatch`/`counterbatch` (**en build**,
cf. `RECORD-PLAN.md`).

# RECORD-CLAIMS-AUDIT — provenance des gains `RECORD-PLAN.md` (audit, aucun run)

Bases : `76ae9448` (`c36ba73b`, Xbox vive) vs `perf/base76` (`0db9c388`, absente de `76ae9448` — `ARCH-ALIGNMENT@8d8e1eae`). Tous les leviers ci-dessous sont ancrés code sur `76ae9448` (vérifié `merge-base`), jamais testés en session.

| Chiffre cité | Document / mesure | Base | Statut |
|---|---|---|---|
| `draw` 24,6 ms, `record` 17,7 ms/img | `GUEST-TIME-LEDGER@b8bc7f92` : médianes `frames.bin`+CSV `20261213-0016-pipecache-abba` (n=10 159 bin) | `76ae9448` | **Fiable** : total médian mesuré, fenêtre marche |
| `statememo` 16,5 ms/img | `RECORD-COMPOSITION@8bac65ae` : total `phase[6]` des logs `precreate-session/A\|B` (A 24–26 ms/1291 draws, B 17,4–18,3 ms/1091 draws, non comparables), repris par `VARIANT-STATEMEMO@d4d6c172`, `EXEC-PLAN@d1427ae7` (S1), `STACK-PLAN:34` | **base76** (structures `LivePass`/`guard_sampled` absentes de `76ae9448`) | **Faux comme gain** : 16,5 ≈ total du `record`, pas le poste B/VB/IB ; borne réelle ≤0,4 µs/draw ≈0,44 ms/img (`DRAW-COST:39`) ; `RECORD-BREAKDOWN@5ab4a3b4` : « statememo sans gain » |
| `bindmemo` | `DRAW-COST@ec0b1939` : clé BG+`SetBindGroup` hit 0,36 µs/draw | `76ae9448` (timers log) | Borne ≈0,38 ms/img, plausible, non testée |
| `pipememo` (à chiffrer) | aucun document ; `RECORD-BREAKDOWN@5ab4a3b4` : « pipememo inexistant » | — | **Non sourcé** ; `SetPipeline` déjà élagué en base (0.8.262.0, `g_cur_pipeline:4426`) → gain ≈0 |
| `texmemo2` | `DRAW-COST@ec0b1939` : unités 1,18 µs/draw ; `TRIAGE@8233547f` : 1,24 ms/img | `76ae9448` | Borne haute, non testée |
| `vslots2` | `DRAW-COST@ec0b1939` : ~1,40 µs/draw ; `TRIAGE` : 1,47 ms/img | `76ae9448` | Borne haute, non testée |
| `unifone` 2,3 µs/draw | `DRAW-COST@ec0b1939` : uniforms 4×reserve 2,30 µs/draw ; `TRIAGE` : 2,41 ms/img | `76ae9448` | Borne haute du poste, non testée |
| `ringbatch` | `DRAW-COST@ec0b1939` : flushs stage « n.i. » | `76ae9448` | **Non sourcé** (aucune borne) |
| `clearless` ≤0,5 ms/img | `RECORD-COMPOSITION@8bac65ae` §3 : saut de passes 0,3–0,5 ms/img | **base76** | Non transposable tel quel ; à re-mesurer sur `76ae9448` |

## `statememo` 16,5 ms/img : invraisemblable

16,5 ms = 94 % du `record` (17,7 ms), 67 % du `draw` (24,6 ms). La même source borne les appels wgpu à ≤0,4 µs/draw (~0,44 ms/img) et `bind_for` entier à 6,04 µs/draw. `RECORD-BREAKDOWN@5ab4a3b4` (`76ae9448`, 17,95 ms recalculé) met 13–17 ms d'encodage+copies ring, irréductibles hors bundles : « statememo/callelim sans gain ». Le 16,5 ms est un **total recopié comme poste** (`EXEC-PLAN` S1, `STACK-PLAN:34`, `RECORD-PLAN:8`), hérité d'une mesure base76 non comparable.

## Conclusion

Fiables pour prioriser : totaux 24,6/17,7 ms mesurés sur `76ae9448` et bornes `DRAW-COST` (`unifone` > `vslots2` > `texmemo2` > `bindmemo`, non testées). À re-mesurer : `statememo` (≤0,44 ms/img réel), `clearless` (base76), `ringbatch`/`pipememo` (aucune borne). Aucun gain prouvé ; `TRIAGE@8233547f` donnait déjà ≤0,38 ms/img sauf `unifone`.

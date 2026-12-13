# COUNTERS-DICTIONARY — signification, unité, émission, piège

Fenêtre verdict : marche `ly-` +5,2→+62,2 s (≈1 187 images), sauf mention.

| Source | Champ | Sens exact · unité · émission | Piège |
|---|---|---|---|
| `frames.bin` GFRM1 `<d12f6I` | `t,gap,draw,tex,vert,idx,bind,…` (f32, ms) | 1 rec./image : `t` (s), `gap` inter-flip, `draw` CPU draw, `tex`… | Queue partielle (<80 o) ignorée ; non-finis exclus. |
| ″ | `draws@13, skipped@14, uploads@15, upload_kb@16, pipelines@17, copies@18` (u32) | par image | `vb` **absent** de GFRM1. |
| ″+GVBS1 `<4q3q2Q2I` | `nb_vb` (i64@56, rare -1), `vb_seq` monotone | paires adjacentes GFRM1[n]/GVBS1[n], cohérence vérifiée | Sans appariement cohérent : `nb_vb=None`. Dernier GFRM1 orphelin si coupé. |
| GFRM1 seul | `vb≈round(gap/16,67)` | estimé, jamais exact | ≈26 % mal classés vs tick exact → IC/Δ étiquetés « estimés ». |
| `framebudget:` (1/image) | `f,draws,draw_ms,top1_ms,top5_ms,submit_ms,wait_ms,vb,total_ms` ms | `top1⊆top5⊆draw` ; `vb` tick exact | `wait_ms = total−draw−submit` : **résidu tautologique**, pas une mesure indépendante. |
| `framebudget-win:` | 60 frames : `over265/334/50`, parts draw/wait/submit (%) | par fenêtre | Parts sur frames >26,5 ms seulement. |
| `drawgroups:` (nouveau, 60 present()) | `v1..v5` nb draws par taille (<16,16–63,64–255,256–1024,>1024 sommets) ; `vus1..5` µs CPU ; `done/skipped`, `*_us*, total_us` ; remis à 0/émission | Σv=draws, Σvus=total_us | — |
| `drawgroups:` (ancien 0152) | `d_lt1,d_1_10,d_10_100,d_gt100,d_unk` nb ; `dus_*` µs | distance clip-space du 1er sommet | **Morte** : VP264 nulles, w=0 → `d_unk=100 %`, `dus_unk` idem. Garde-fou >50 % = non concluante. |
| ″ ancien | `draws=` | — | **Bug sonde : `draws=` reçoit `total_us` (µs), pas un nombre** → recalculer Σv. |
| `mirrorlite:` (5000 draws) | `us_per_draw p50,avg` µs ; `candidates, hash_hits, hash_miss, hash_hit_pct, memo_hits, draws` | **cumulatifs** depuis boot ; µs/draw incrémental = Δavg entre fenêtres | Lire `avg` comme par-fenêtre = faux. Si `hash_hits=0`, gain impossible. |
| `frustumcull:` (60 present()) | `tested, skipped, skipped_state, vp_nonaffine, us` µs/fenêtre ; `planes=x±…z±` | OFF : **aucune ligne** | Ligne en OFF = invalide ; `tested=0` ON = sentinelle non prise. Coût prohibitif si `us/tested>1 µs`. |
| `ringmap:` (5000 draws) | `writes, mapped, direct, fallback, copy_saved_bytes` | cumulatif | `mapped<writes` ou `fallback>0` ⇒ levier inactif/refusé. |
| `pipecache:` | `loaded, created, missed, hits` (arbre clés disque) | boot | `loaded=0` boot2 = cache non survécu → invalide. `created` en jeu malgré cache = blow-through. |
| `vslots2:` (5000 draws, bloc `bind_for`) | `setvertexbuffer` appels, slots historiques, `/draw`, entrelacés, `sauves`, `padding evite` (o) | appels/draw vs historique | `sauves=0` en scène ⇒ inactif. Aucun parseur dans `xbox-mechanism.py`. |
| `texmemo:` | `saved, emitted` (cumul) | uploads évités | `saved=0` ou absent ⇒ levée non prouvée (kill-switch/build). |
| `counterbatch:` | `flushed, saved_updates, per_draw=0` | par fenêtre (5000 draws) | Actif ≠ gain : 15 M updates épargnées, Δ nul mesuré. |
| `drawbatch:` (5000 draws) | `merged, emitted, refused, saved_calls` (≈`merged−emitted`) + ruptures `state/size/other` fenêtre | cumulatif + fenêtre | `merged=0` sous 5000 draws ou refus `other` « BG cache off » ≠ levier mort : vérifier le monde atteint. Refus journalisés bornés à 20/classe. |
| `counters:` (log) | `draws N … pipelines M (created C) … frame F` | **cumulatif depuis boot**, émis par fenêtre de draws (≈5000) | Voir piège ci-dessous. |
| `rsx: flip N` (log) | `worst ms, >50ms n, >100ms n` | **par bloc de 60 flips, jamais cumulatifs** ; ligne d'arrivée = bloc courant | Voir piège ci-dessous. |

## Le piège qui a coûté deux analyses : `counters:` / `rsx: flip`

- `counters:` est **cumulatif** (`draws` croît monotone) ; `rsx: flip`
  est **par bloc de 60 flips remis à zéro** (`worst/>50/>100` du seul bloc).
  Additionner deux lignes `rsx: flip` en les croyant cumulatives double
  compte ; lire la dernière comme un total sous-estime tout le run.
- Spikes/min exact = Σ des `>50ms` des blocs **dans la fenêtre** ÷ durée ;
  max exact = max des `worst` par bloc ; p99/quantiles par image = `n/a`
  (distribution par bloc ≠ distribution par image). Un bloc sans compteur
  ⇒ spikes/max `n/a`, jamais une somme partielle présentée comme exacte.
- `pipelines (created C)` : sauts positifs de C = créations dans l'intervalle
  (« 23→0 » prouve le cache) ; `SLOWCREATE … ms` = créations lentes seules
  (borne basse). Lire les familles, pas le total.

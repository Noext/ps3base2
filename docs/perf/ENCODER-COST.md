# Coût Finish — encodeur partagé par segment (rejeté)

## Cycle actuel

Une passe vivante par `(color,depth)` (`LivePass`, `wgpu_backend.cpp`),
chacune avec son `WGPUCommandEncoder` paresseux, réutilisé tant
qu'elle n'est pas flushée. Au flush (chunk / present / readback /
forcé) : `live_flush_pass` fait `End`, `stageu_flush`, 1 `Finish` +
Release + 1 `Submit` + `ring_note_submit` **par passe**. Mesure
`PASSES.md` : Finish ≈ 76 % du flush, 412–492 µs/passe.

## Variante (`perf/encoderreuse`, `26e8461f`)

Un `WGPUCommandEncoder` partagé par segment ; les passes s-y
enchaînent en `End`/`Begin` séquentiels, les flushs forcés deviennent
des bascules internes, un seul `Finish`+`Submit` aux vraies
frontières (chunk, present, readback, copie scratch).
Kill-switch `PS3BASE_ENCODER_REUSE=0` ; compteurs `enc_*` au CSV.

## Mesure (rejeu Linux `capture-cutscene.gta`, RADV)

A/B entrelacé, même binaire, cache ON, ledger ON, 12 reps chaudes/côté :

| | base | reuse |
|---|---:|---:|
| Finish/rep | 45 | 3 |
| `finish_us`/draw (méd.) | 6,23 | 8,45 |
| `present`/draw | 0,36 | 17,70 |
| p50 µs/draw | 8,29 | 8,33 |
| p95 µs/draw | 19,83 | 18,05 |

**Gain net ≈ 0 µs/draw** (< seuil 0,3) : `Finish` rejoue tout
l-encodeur (commandes différées wgpu-core) ; fusionner ne supprime
que le surcoût fixe par encodeur, le reste se déplace dans `present`.

## Preuve et risque

PPM sha256 `8917d025…` identique, 0 erreur wgpu. Le différé retarderait
la rotation du ring — sans gain, variante rejetée, **non mergée**.

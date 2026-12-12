# Sonde compteurs d'appels — conception (non déployée)

## Constat (perf-final, descendant de 76ae9448 = contenu c36ba73b)

- `PS3BASE_CALL_COUNTERS` (`wgpu_backend.cpp:119`) compte wbuf, wtex, bgcrea,
  texcrea, sampcrea (l.3349, non gaté), submit, poll. viewcrea/bufcrea/enccrea/
  passcrea (l.113) sont lus par `appels/trame` (l.4667) mais jamais incrémentés :
  zéro même armé.
- set_bind/set_vb/set_ib/set_pipe/draw_indexed par draw existent déjà en
  perf-final (`PS3BASE_CALL_PERF`, l.121–149 : CSV par trame + deltas par draw),
  absents de 76ae9448 brut. En UWP rien ne pose l'env : d'où les zéros.

## Armement

Sentinelle `LocalState\call_counters`, même règle que `ledger` (e90c75af) /
`probe_gpu` (`uwp_entry` l.476) : présence → `_putenv_s(PS3BASE_CALL_PERF,1)`,
CSV forcé dans LocalState. Piège : `call_perf_on` `static const` s'initialise
avant l'entry ; le passer en accesseur paresseux caché (`ledger_probe_cached`,
l.515). Câbler enccrea/passcrea aux sites `begin_pass` déjà comptés.

## Overhead

`fetch_add` relaxed ≈ qq ns ; par draw ~5 incréments + garde ≈ 0,1–0,3 µs
(1–2 % du mirror 17 µs) ; 1 ligne CSV/trame. Comptages insensibles au pacing
(chunk 400 fixe) ; fps de session légèrement sous-estimés, lire les ratios/draw.

## Session prévue (non exécutée)

Build sonde → déploiement gta-unif → sentinelle → 60 s de marche → récupération
`callperf.csv`+log → suppression sentinelle → restauration `c36ba73b`, md5 relu
(`c36ba73bee…`, 69 076 418 o).

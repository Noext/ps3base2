# Point de situation — 03:00

## Établi depuis la nuit précédente

- La trame est **invitée-bornée** : grille exacte à 0,24–0,42 ms,
  `k_resync` structurel.
- Répartition (draw) : 37 % à 2 vb / 29,2 % à 3 vb / 26,8 % à ≥4 vb.
- Il manque **16 à 45 ms de travail invité hors `draw()`** par trame.

## Prouvé / rejeté / écarté / réfuté

- **Prouvé** : `pipecache` (max 581→180, p99.9 172→139, Δgap −1,83 ms).
- **Rejeté** : `finishgate` (+4,06 ms, +81 % spikes) ;
  `pollless` (226 vs 48 spikes/min).
- **Écarté** : `gridanchor` (grille déjà précise) ; `fifospin`
  (`spins=0`, mécanisme jamais déclenché — analyse en cours).
- **Réfuté** : les uploads.

## Hypothèses ouvertes (temps invité manquant)

Backpressure GPU, travail PPU hors draw, blocage. Les sondes qui
les départagent : `backpressure`, `guestprobe`, `timers`, `gpustamp`.

## Prêt à lancer

`spikestack2-0157`, `nopace-hist-0124`, `timeres-hist-0205`,
`fifoprio-hist` (en build), `fifospin-hist-0214` (à retirer si
no-op), `finishgate-nth-0211`.

## Questions pour Maxime

1. Objectif mesurable : viser `0 image ≥3 vb` plutôt que
   `100 % ≤33,4 ms` (impossible à 2 vb) — confirmé ?
2. Quel budget visuel est acceptable (qualité/résolution/effets) ?

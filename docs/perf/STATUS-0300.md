⚠ SNAPSHOT DATÉ — ne pas utiliser comme état courant ; voir STATE-0800.md / DELIVERABLE-V2.md
# Point de situation — 03:00

**Objectif (Maxime, non reformulé)** : 30 fps sans spike — **≥3 vb ≈ 0 en marche** (aujourd'hui 56,0 %). **Jalon intermédiaire autorisé** : 0 image ≥4 vb (aujourd'hui 26,8 %), jamais objectif atteint. Reporting : chaque verdict donne `% ≥3 vb` et `% ≥4 vb`, avec la fenêtre et le n.

## Établi depuis la nuit précédente

- La trame est **invitée-bornée** : grille exacte à 0,24–0,42 ms,
  `k_resync` structurel.
- Répartition (draw) : 37 % à 2 vb / 29,2 % à 3 vb / 26,8 % à ≥4 vb.
- Il manque **16 à 45 ms de travail invité hors `draw()`** par trame.

## Prouvé / rejeté / écarté / réfuté

- **Prouvé** : `pipecache` (max 581→180, p99.9 172→139, Δgap −1,83 ms) — chiffre rétracté le 13/12 — voir PIPECACHE-REVISED.md.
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

1. Quel budget visuel est acceptable (qualité/résolution/effets) ?
2. Priorité : couper le corps du `draw` (24,6 ms dont 17,7 de `record`) — **`RECORD-BREAKDOWN` est la priorité** pour l'objectif final ≥3 vb ≈ 0.

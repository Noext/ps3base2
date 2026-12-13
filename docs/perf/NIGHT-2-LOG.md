⚠ SNAPSHOT DATÉ — ne pas utiliser comme état courant ; voir STATE-0800.md / DELIVERABLE-V2.md
# NIGHT-2-LOG — nuit 04:00–07:00 (13 déc.), aucun run.

## Sessions

- **04:08 A/A ABBA** : interrompue avant A2 (shell tué).
- **04:31 drawgroups BA** : mesure seule, sans `frames.bin`.
- **04:41 counterbatch BA** : actif (~15 M épargnées), neutre à charge fixée.
- **05:00 drawbatch BA** : crash nav B×2, monde non atteint.
- **06:21 mirror-lite ABBA** : prouvé, −4,6 µs/draw ≈ −4,5 ms/img.

## Découvertes

- **Charge explique tout** : ≥3 vb ∝ draws/img, **r=0,97** (~0,15–0,20 pt/draw) ; bruit 24–59 % → résidus ≤6 pts à charge fixée.
- **Biais d'ordre** BA (+9,5 % fps à code égal) : IC insuffisants → ABBA, |A1−A2|≤5 pts.
- **Fenêtre 20 s** seule stable (±10 %) ; l'équité sur durée totale invalide `counterbatch`/`pipecache` à tort.
- **Pièges compteurs** : `p50` = médiane des 64 derniers draws ; cumul contaminé par l'init ; `draws=` = total µs ; `d_unk`=100 %.
- **Mirror-lite prouvé** après correction : cumul 15 vs 14,3 = cumul init ; taux fenêtré post-init : Δdraw −4,37 ms, vb apparié −13,3 pts.

## Builds livrés

`drawgroups-fix`, `frustumcull` (+sentinel), `stageu-lite`, `ringmap-fix`, `drawbatch-fix`, `winlite`, `residprobes` ; `spikestack3` en cours.

## Incidents

Shell tué 04:08 ; navigation bloquée 2× (drawbatch) ; crash drawbatch ; md5 contradictoires (JSON périmé, autorité=flux relu) ; journaux tronqués (`console.lock` 0 octet, reconstruction append-only).

## Leçons, état final

Verdict : charge appariée/ajustée @1000, ABBA, fenêtre 20 s ≥300 img, compteur DLL vérifié. Prouvé : −6,2 ms cumulés (`pipecache` −1,83, `mirror-lite` −4,37) — chiffre rétracté le 13/12 — voir PIPECACHE-REVISED.md ; besoin 9–16 ms pour ≤5 % ≥3 vb. À suivre : `spikestack3`, `stageu-lite`, `frustumcull`.

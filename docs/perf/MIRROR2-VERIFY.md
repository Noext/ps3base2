# Vérification `perf/mirror2` (`e26bc13b` vs base76)

**Diff** : 1 fichier, 27 lignes. Seul `uniform_reuse_on()` bascule
(défaut OFF→ON, kill-switch `=0`) + commentaires. Aucune garde supprimée,
condition par jeu ou draw supprimé : hit si `valid`, buffer, taille égale,
`memcmp==0` ; invalidation trame+ring.

**Banc** : `perf-alloc` RADV (charge 23–63), binaire isolé `a9b36280…`,
`capture-cutscene.gta` (3 470 draws), `WGPU/BG_CACHE/LEDGER=1`, même
binaire `REUSE=1/0` alterné, 8×3 reps (rep 0 froide + pics `bind≈20` exclus).

| µs/draw | `=1` | `=0` | Δ apparié |
|---|---|---|---|
| bind / uniform / units | 2,96 / 1,14 / 2,10 | 3,94 / 1,94 / 3,03 | −0,88 / −0,84 / −0,90 |
| p50 / p95 | 6,07 / 14,65 | 7,49 / 17,70 | −1,19 / −2,25 |

`bind cost`/`detail` inchangés (`create`/`set`, hits bg).
`perf_mirror_bench` : FNV `17d43141b0f30619` identique, audits OK, 0 erreur
(banc varié : 8 hits seulement).

**Verdict** : gain **reproduit, supérieur à l'annoncé** (−0,34) :
`bind` −0,88, `uniform` seul −0,84 µs/draw. Sûr sur RADV/rejeu (borné
trame+ring, `memcmp` complet, jamais de réécriture d'offset soumis —
recyclage après fence). Défaut ON à prouver monde chargé/D3D12 avant
fusion (écran noir 0.8.134/0.8.142). 0 erreur (8 rejeus + 2 bancs).

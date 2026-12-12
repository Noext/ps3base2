> **PÉRIMÉ / REJETÉ.** Chiffres ci-dessous **à ne pas citer** : campagne
> charge 53–76 sans sha256 ni paires ABBA, gonfle A (`stage_bind`
> 12,62→3,20, p50 −2,83, `stage_draw` −12,41). Référence :
> `BINDLAYOUT-REFERENCE.md` (§1) et `BINDLAYOUT-ARBITRAGE.md`
> (Δ retenu p50 −1,3 [−2,4 ; −0,6], total −3,3 ; « BASE76 tient ;
> MEASURE rejetée »). Contexte paquet `4ac42364` : voir `REFERENCE` §2.

# bindlayout — mesure Linux (rejeu cutscene, ledger)

Bac `perf-alloc` (RADV), `capture-cutscene.gta` (3 470 draws),
`WGPU=1 BG_CACHE=1 LEDGER_PROBE=1`, reps 3, tourniquet A B même minute.
A = base76 `0db9c388` ; B = A + delta `adcdfdcb` sur `b410ec28`
(`perf/bl76-bindlayout` 4ac42364 ; cherry-pick direct impossible, feature
absente). Charge 53–76 : seuls les Δ appariés comptent. rep 0 jetée.

| métrique (µs/draw, méd. chaudes) | A | B | Δ | Δ% |
|---|---|---|---|---|
| p50 | 10,14 | 7,32 | −2,83 | −27,9 |
| p95 | 49,85 | 18,18 | −31,67 | −63,5 |
| `stage_draw` (mirror) | 30,13 | 17,72 | −12,41 | −41,2 |
| `stage_bind` (`bind_for`) | 12,62 | 3,20 | −9,41 | −74,6 |
| `uniform` / `units` / `upload` | 1,82 / 3,25 / 0,030 | 1,45 / 2,33 / 0,011 | −0,37 / −0,92 / −0,019 | −21 / −28 / −63 |
| `key` / `set` | 0,025 / 0,026 | 0,010 / 0,018 | −0,015 / −0,009 | −57 / −33 |
| `present` | 1,39 | 0,27 | −1,13 | −80,8 |

Ledger (9 999 draws) : entrées 44,00 → 14,80 (−66,4 %) ; création/draw
8,64–6,70 → 1,04 µs ; coût/create 30,8 → 10,8 µs ; miss 28,1 % → 9,6 %.
`drawprof` : 0 impression (fenêtre 3 s non atteinte). `bind_for` = 41,9 % du
mirror en A, 18,1 % en B ; 76 % du gain mirror vient du bind.

Xbox (réf. `c36ba73b` : mirror 17 µs/draw, ~1 041 draws, 37,9 ms) : borne
haute Δ bind 9,8 ms/image ; créations seules 7,9 ms ; prudente (Δ p50)
**2,9 ms/image**. D3D12 ≠ RADV : retenir la basse.

Overhead sonde : sans `LEDGER_PROBE`, p50 A 7,47–7,82, B 6,19–7,04 (vs 10,14 /
7,32 avec) : inflation ~0,3–2,7 µs/draw sous charge ; Δ apparié inchangé.

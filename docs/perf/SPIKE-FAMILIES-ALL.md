# SPIKE-FAMILIES-ALL — familles ≥50 ms (analyse, aucun run)

11 `ps3base.log` (`xbox-proof/sessions/**`) ; timeline (33 ms) et
`flipdecouple-B` exclues : **9 journaux, 1 313 ≥50 ms**, **880 en marche**
(560 s, 94/min ; 42–211/min/fichier).

| # | Famille | ≥50 ms (total/marche) | Preuve | Variante | Gain marche |
|---|---|---|---|---|---|
| 1 | Mixte draw+flip | 611/588 | draw méd. 28 ms (>26,5, 2→3 vb) + attente 15–39 ms | draw <26,5 (`statememo`…) + sondes flip | ≤63/min |
| 2 | Attente pure | 419/137 | wait ≥40, draw <50 ; uploads 0 | `putspin`/`fifoaffinity` | ≤14,7/min |
| 3 | Pipelines (F1) | 244/117 | `SLOWCREATE` ≈139 ms ; marche : sauts `created` (A 97 %) | `precreate`/`asyncpipe` | ≤12,5/min |
| 4 | Résiduel | 39/38 | draw <50, wait <15, sans marqueur | — | ≤4,1/min |

(i) 0 `SLOWCREATE` en marche (16/16 ≤46 s), mais 12–18 sauts `created`/fichier
en marche, sous le seuil de log (≈41 ms). (ii) Uploads : 101/1 313 (marche 26),
`tex` méd. 0,3 ms — rejetés. (iii) I/O : `fs: open` <10 s (aa2-A 1 231/1 270),
marche ≈5/fichier ; intervalles en rafales, pas de période — rejetée.
(iv) Chunk : ≥50 ms rares (32/9 497 marche), 0,1 % des D dans le gap — suit le draw.
(v) W/E : `device_lost`/`GC`/`unmap` = 0.

**Verdict** : pas de famille nouvelle ; #1 = recouvrement compilation+flip à la
falaise vblank. Ordre : `precreate`, sondes flip, puis draw médian.

## Réfutations (nuit du 12/13-12)

- **Uploads de textures : écartés.** `WTEX-CORRELATION.md` (`4feed025`,
  session `20261213-0016`) : **83–95 % des spikes ≥50 ms ont zéro upload**
  (113/119 A1, 55/66 B1, 141/170 B2) ; r poolé `wtex`↔spikes **+0,01**,
  aucun pic de lag (±5 s, ±1 image ≤0,07). Contredit (ii) : uploads rejetés,
  pas seulement minoritaires.
- **GC / alloc / I/O : déjà écartés.** GC 0 occurrence journaux ; `alloc`
  à 0 sur le chemin chaud (`perf/alloc`) ; I/O `fs: open` <10 s, rafales sans
  période (voir (iii)/(v)).
- **Chunk : écarté.** ≥50 ms rares (32/9 497 marche), 0,1 % du gap, suit le
  draw (voir (iv)) ; `chunk*` gelé.
- **Famille 1 (draw > 26,5 ms) reste majoritaire** : 611/588 marche (67 %),
  draw méd. 28 ms + attente 15–39 ms. C'est elle que `pipecache`/
  `precreate-walk` attaquent (`MECHANISM-VERDICT.md`, `PIPECACHE-MISSES.md`).

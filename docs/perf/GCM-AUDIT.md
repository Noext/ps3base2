# GCM-AUDIT — les arguments que le runtime jette

**Portée.** `hle/cellGcmSys.cpp` n'implémente que 8 fonctions ; les 21 à 25
imports `cellGcmSys` du titre sont tous servis par la libgcm **LLE** (chargée,
log `prx: load libgcm_sys.sprx -> LLE`), donc ces 8 HLE sont du code mort ici. La
fidélité des arguments se joue dans `lv2/rsx.cpp` (méthodes FIFO, attributs de
contexte) et `gpu/rsx_renderer.cpp`.

**Bilan : 7 cas ignorés, 7 partiels.** Le plus grave est `GCM_FLIP_COMMAND`
(0xFEAC) : son argument est l'id du buffer d'affichage et `execute()` le laisse
tomber dans son `default`. Le runtime ne présente que la surface désignée par
`GCM_QUEUE` (0xE944 → head+0x14), sinon 0. Les 7 runs de `FLIPID-IMPACT.md`
montrent les deux surfaces quand même : le titre émet la queue. Sans elle, l'id
est perdu et une trame sur deux n'est jamais montrée.

**Tests.** Séquence d'ids (`flip: id0/id1/mismatch/cmd`, `tests/flip_id.cpp` de
`perf/flipid`), deux captures consécutives différentes au pixel, et
`presentdiag match off=` citant les deux offsets. Tile : capture d'une cible
tuilée. Sync : temps d'attente du FIFO et hash du readback.

| Commande / registre | État | Argument jeté | Effet observable | Classe |
|---|---|---|---|---|
| `0xFEAC` GCM_FLIP_COMMAND | **ignorée** | id du buffer | mauvaise surface ; une trame sur deux non montrée | **a** |
| `0xE920/0xE924` GCM_FLIP_HEAD | partielle | pas d'id dans le mot ; repli head+0x14 puis 0 | idem si 0xE944 absent | **a** |
| `0xE940–0xE95C` GCM_QUEUE | traitée | — | — | — |
| `cellGcmSetDisplayBuffer` → 0x104 | traitée ; partielle en no-display | id (un seul buffer gardé) | requête d'affichage headless fausse | c |
| `cellGcmSetTile/SetTileInfo/BindTile/UnbindTile/InvalidateTile` | **ignorée** | offset, pitch, format, compression | cible tuilée lue linéaire → pixels faux | **a** |
| `cellGcmSetZcull/BindZcull/UnbindZcull` | **ignorée** | adresse, taille | aucun pixel ; occlusion non optimisée | c |
| `cellGcmSetSurface` | partielle | origine clip 0x0200/04 (bas 16), bits MSAA 8+ | cadrage si origine ≠ 0 ; pas d'AA | a faible |
| `cellGcmSetScissor` | traitée | — | — | — |
| `cellGcmSetViewport` | traitée | — | — | — |
| `cellGcmSetBlendColor` | traitée | — | — | — |
| `0x0050` SetReferenceCommand | partielle | valeur stockée, jamais opposée au FIFO | fence inopérante | c |
| `0x0064+0x68` SetWaitLabel | traitée, bloquante | — | FIFO bloqué jusqu'à 1 s si label absent | **b** |
| `0x0064+0x6C` SetWriteCommandLabel | traitée | — | — | — |
| `0x1D70` SetWriteBackEndLabel | partielle | release au décodage, pas en fin GPU | readback peut voir du non rendu | **a/b** |
| `0x1D74` SetWriteTextureLabel | traitée | — | — | — |
| `cellGcmSetFlipMode` / `SetVBlankFrequency` / `SetSecondVFrequency` | **ignorée** (LLE stocke, personne ne lit) | mode, fréquence | pas de vsync/field ; cadence fixe 60 | c |
| `0x1800` report | partielle | type ≠ 1 | `GetReport` faux hors zpass | c |
| SetFlipHandler / SetVBlankHandler / SetSecondVHandler | partielle | adresse du callback ? | à prouver par compteur | c |
| `cellGcmSetCursor*` | **ignorée** | image, position | pas de curseur matériel | c |
| attributs 0x100/101/105/106/108/10B–D | **ignorée** | tous | inconnu | c |
| attributs 0x300–302/0x600–603 | **ignorée** | tous | inconnu | c |

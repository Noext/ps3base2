# BILAN 00 h 30 — 14/12 : ce qui est comparable

> **Correction (14/12, 01 h) — le tableau initial était calculé avec une
> sélection par moyenne de 8 intervalles, invalide ; voir V2**
> (`docs/perf/CONTENT-NORMALIZED-V2.md`, sélection par image, 39 cas de test).
> Les p50 en bande y baissent de 0,1 à 1,0 ms, les % gardés changent, l'ordre des
> bras tient à 0,1 ms près. Ce qui suit est conservé pour l'historique.

**Le seul tableau comparable de la nuit.** 180 s, bande `draws/image` 950–1 150,
`scripts/xbox-verdict.py --content-band`, commit `2721daa6` : même fenêtre,
contenu apparié, coût par draw.

| run | draws/img | % gardé | p50 brut → bande | ms/400 draws (µs/draw) |
|---|---:|---:|---:|---:|
| base A (`gta-76ae94483762`) | 1 124 | 58 | 41,4 → **40,8** | 8,0 (20,0) |
| base B (`gta-f882bc03603b`) | 1 512 | 11 | 48,9 → **43,1** | 7,0 (17,5) |
| `stackop-2600` | 1 146 | 52 | 38,3 → **37,0** | 7,5 (18,8) |
| `drawfast` | 1 192 | 20 | 42,6 → **41,7** | 8,0 (20,0) |
| `ffifast` | 1 289 | 21 | 44,9 → **38,5** | 7,3 (18,2) |
| `audiooff` | 1 060 | 91 | 40,6 → **40,5** | 8,6 (21,5) |

**Non comparable :** les p50 bruts. `gta_walk` démarre la marche entre 83,3 et
98,9 s selon les runs (15,6 s d'écart) : c'est le contenu qui bouge, pas le fps.
L'hypothèse « le build rapide va plus loin » n'est pas confirmée — le timestep du
jeu est borné, les draws cumulés sont à ±2,2 %.

**Deux candidats :** `stackop` 37,0 et `ffifast` 38,5 dans la bande, contre
base A 40,8. Écarts **non prouvés**, un run chacun. `stackop` répliqué donne
p50 43,4 / ≥50 123,3 / ≥60 13,3, soit 5,1 ms d'écart avec la première session
(38,3) : un run unique ne prouve rien.

**Méthode à tenir :** bande `draws/image` + coût par draw ; ≥3 runs par bras ;
`boot_menu` (240 s) pour le contenu fixe — seul scénario stationnaire, le worker
n'y pousse aucun vpad — et y vérifier le coût par draw à contenu constant.

**Prêts, identité prouvée :** `memmove` HLE (6,7 % du PPU, 200 000/200 000),
`ringfast` (10 000 cas, 0 divergence), `drawfast` et `ffifast` (sha256), piles
`stackppu` et `stackfull`. En file : `memmove` et `stackppu` ; le reste attend.

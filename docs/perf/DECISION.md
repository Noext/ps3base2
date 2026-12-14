# DECISION — le quantum FIFO d'abord (14/12, 03 h 30)

> Lecture des chiffres : `CANON.md`. Modèle : `MODELE-V2.md`. Preuve `F` : `FLOOR-F.md`, `SPIKES-SLEEP.md`.

**Le modèle validé.** `T = max(T_PPU, B_FIFO + F)`,
`T_PPU = C_PPU + émis·µs_PPU`, `B_FIFO = C_FIFO + consommés·µs_FIFO`. Le plus lent
impose ; tout gain monolatéral est absorbé (six faits reproduits).

**`F` n'est pas un plancher, c'est un compte de sommeils.**
`F = 0,9 ms + 0,99 × sommeils/trame` (r = 1,00 sur 302 fenêtres), quantum
`GOWA_FIFO_IDLE_US = 1 000 µs`. Les trames ≥ 60 ms portent **30–39 ms de famine,
soit ≈ 36 sommeils** : le quantum explique **la médiane et les pics**. C'est le
seul levier identifié qui agit sur les deux, sans toucher à l'image.

**Ce qui est mort.**
- **Cull aval** : +3,9 ms (41,4 contre `stackop`), 266 draws retirés sur 1 062 mais
  le PPU en émet toujours 1 060 et le renderer n'en consomme que 790 ; famine
  +7,1 ms. Il aggrave — **retiré des options**.
- **Cull invité** : impossible, 0 import `cellGcmSetDraw*` sur 116, libgcm inliné,
  l'invité écrit l'anneau lui-même.
- **Appels / copies** : `SSBO2` (3,016 appels/draw contre 5,013) rend 20,2 µs/draw,
  exactement la base. Le coût par draw est **interne au backend** ; rien à gagner
  côté FFI.
- **`ringmap`** : rejeté (`NAVIGATION_KO`, 5 245 erreurs wgpu).
- Restent mesurés, insuffisants : `-O3`+GPR (−3,5 ms), `memmove` (0), `drawfast`,
  `ffifast` (0), audio (non fidèle ou nul), `hostprio` (négatif), `SSBO` (bug),
  bindless seul (plafond ≈ 4 ms, FIFO seulement).

| option | nombre | à l'écran | risque |
|---|---|---|---|
| **(i) levier FIFO** — quantum 200 µs / spin borné / événement | `stackop` 38,7 → **34,4 prédit** ; pics 76 → 47 ms | **rien**, image identique | CPU FIFO ×5 (sommeils) ; si le PPU reprend le temps, neutralisation |
| (ii) bindless seul | plafond −4 ms | image identique | insuffisant ; le cull est rejeté |
| (iii) réviser la cible | 0 ms | rien | renonce à 30 fps |

**Recommandation : (i).** C'est le seul levier à la fois fidèle, mesurable seul
(`GOWA_FIFO_IDLE_US=200` cuit, `fifo: idle_us=200` au démarrage) et capable de
viser la médiane **et** les pics. Critère pré-enregistré `FIFO-VERDICT` : famine
6,4–7 → ≈ 1,5 ms **et** p50 → 34,4 **et** ≥60/min ≤ 3 ; si la famine baisse sans
la trame, c'est encore la neutralisation et le levier est mort. Deux sessions.
Le cull ne redevient une option que si `F` est d'abord réduit.

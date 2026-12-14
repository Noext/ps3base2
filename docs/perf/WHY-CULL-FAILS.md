# WHY-CULL-FAILS — 25 % de draws en moins, trame plus longue

#342 vs #310 `stackop-2600`, 60–380 s, compteurs du journal.

**Ni par draw ni par chunk : équilibre PPU/FIFO.** Le cull est dans le renderer, **en aval du PPU** :
le PPU écrit 1 060 draws/image, le renderer en consomme 790. Le RSX gagne 5,0 ms ; le FIFO passe de
18 à 35 % de vide : **le gain part en famine**, la trame reste réglée par le PPU.

- Pas par draw : le paquet draw *coûte plus cher* (23,2 → 26,1 µs) une fois les petits retirés.
- Pas par chunk : p10 inchangé (6,0 → 7,2 ms/400 draws), p50 doublé (7,6 → 14,5) : chunk *étiré par
  l'attente* (EndPass+Finish+Submit ≈ 0,2 ms).
- État non gagné : binds 1 205 → 1 125 (−7 %) pour −28 % de draws ⇒ 1,44 bind/draw (+32 %).
- `drawprof2` 23 → 19 µs/draw : le renderer travaille moins, la trame monte.

**Gagner** : culler **côté invité, avant émission** ; côté RSX il ne reste que 6,0 ms.

| par image | `stackop-2600` | cull 25 % |
|---|---:|---:|
| draws | 1 103 | 790 (−28 %) |
| chunks (400 draws) | 2,76 | 1,97 |
| chunk p50 / p10 (ms) | 7,6 / 6,0 | 14,5 / 7,2 |
| chunks > 25 ms | 2,8 % | 34,8 % |
| paquets **draw** (ms) | 25,6 | 20,6 |
| paquets non-draw (ms) | 5,9 | 6,0 |
| FIFO **idle** (ms) | 7,0 (18 %) | 14,1 (35 %) |
| binds / image | 1 205 | 1 125 |
| **trame** (ms, journal) | **38,5** | **40,7** |

Somme 38,5 puis 40,7 : le budget boucle ; témoin #302, 42,4 ms et 27,7 ms de draws.

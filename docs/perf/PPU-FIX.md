# PPU-FIX — si `stallprobe3` tranche **A** (13/12)

**A.** `rM ≥ 0,8` : MainThread ≈ 0,8 × 43,5 = **35 ms/image** de CPU PPU. Cible
2 vb = 33,4 ms : il manque ~10 ms (~25 %).

**Où part le temps.** Le PPU est AOT (`codegen.py` : une fonction C par fonction
invitée, une expression par instruction) ; pas de cache de blocs. Les `ld*`
sont inline (~4 cy), mais **chaque store traverse `rsv::store_range`** (autre
TU) : 97 cy (verrou 35, memcmp 18, version 8). À 8–12 M stores/s : 10–16
ms/image, **30–45 % du CPU PPU**. Puis les appels : wrapper `f_x`, test de hook
(2 chargements dépendants), `ctx.lr` : 8–10 cy ; `call_indirect` paie un
`std::call_once` et un balayage linéaire des images.

**Écartés.** JIT : déjà AOT. `bclr` : déjà `return`
(5 889 sites indirects / 100 k appels). Fusion : 2,5 % des instructions
statiques. `vm::read/write` : hors du chemin lifté. Import : ~10 k appels/s →
<0,2 ms.

| Levier | Gain gap (ms) | Base chiffrée | Risque | Jours |
|---|---|---|---|---|
| `storefast` : pas de verrou de groupe ni memcmp si la page n'a ni réservation ni waiter | **−5 à −8** | 8–12 M stores/s (R&C2) × 61 cy supprimés = 130–195 ms/s ≈ 6–9 ms/img ; 60–80 % des stores | moyen (course store/`commit_if` ; 4 points f-rc2) | 3–5 |
| Même chemin rapide **inline** dans `ops.h` | −1 à −3 | 5 cy d'appel + GPR promus sur les blocs sans appel | faible-moyen | 2–3 |
| Wrapper d'entrée réservé aux ~30 sites hookables (22 700 entrées) | −0,8 à −1,5 | 8–10 cy × ~7 M appels/s | faible (liste figée au lift) | 1–2 |
| `Context` : lr/ctr/cr collés aux gpr (au lieu de +1 Ko) | −0,4 à −0,9 | 3–4 lignes/appel au lieu de 4–5 | très faible | 0,5 |
| CR packé 32 bits + fusion cmp/branche | −0,3 à −0,8 | 5,8 % d'instructions `cmp*` | faible | 2 |
| Peephole `lis+ori/addi`, `addi+load`, `load+store` | −0,3 à −0,7 | 2,5 % statique | moyen (liveness) | 2–3 |
| Indirect : ring atomique global + `call_once` + lookup linéaire | −0,3 à −0,8 | 5 889 sites, 20–40 cy | très faible | 1 |
| `-O3`/PGO sur le code généré | −0,3 à −1,0 | non mesuré (PPU ; `-O3` SPU avait régressé) | faible | 1 |

Total des huit : **8–15 ms**, 2 vb atteignables.

**Première DLL, un seul changement : `storefast-<hhmm>`.** Chemin rapide de
`rsv::store_range` (ni verrou de groupe, ni memcmp) si la page n'a ni
réservation armée ni waiter ; `GOWA_RSV_FAST=0` coupe, compteurs `fast/total`.
Attendu : gap médian 43,5 → **37–38,5 ms** ; **240 spikes → ~70** (bande
55–110 ; 164 des 240, log sp2, sont à 50–55 ms, −6 ms en laisse 71 >50) ; ≥3 vb 29,2 →
23–26 % ; `rM` −0,10. Abandon si Δgap < 4,6 ms, `rM` inchangé, ou
lwarx/stwcx rouge.

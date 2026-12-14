# POSTES RESTANTS — > 1 ms/image

**Méthode.** 42 runs GTA (≥600 draws/image, 180 s) ; `rsx: phases`, `renderer per frame`,
`texture hash`, `appels/trame`, `frame timing`, `slowframe`. Les sept phases font
**26,09 ms sur 26,32 ms de `draw` (99,5 %)** : rien de gros n'est caché.

**Constat.** Aucun poste >1 ms hors `draw`/flip. La liste des postes >1 ms **non essayés est vide** :

- `record` 19,2 ms (72 % du draw) : FFI + submit + état, attaqué, bundles clos.
- `bind` 3,5 et `vertices` 2,0 ms : `bindmemo`, `unifone`, `texmemo2`, `vslots2` nuls,
  rejetés ou sous seuil.
- présent/finish 2,2–3,3 ms (7 runs) : dans `a` = 5,4 / flip 4,5, sans levier.
- Reste ≤0,35 ms : textures 0,27 ; hash/upload/copies/read_frame 0 ; pipelines 0,02 ;
  VFS 14 opens/180 s ; audio 0,1–0,2 ; 2048 bindgroups = fuite mémoire, 0 ms.

| poste | ms/img | images | chemin | gain max | risque |
|---|---:|---|---|---:|---|
| `record` | 19,2 | toutes (~4 200/run) | synchrone | −19,2 théorique, **≈−4 réel** | refonte backend, bundles clos |
| `bind` | 3,5 | toutes | synchrone | −3,5 | cache clé/sampler |
| `vertices` | 2,0 | toutes | synchrone | −2,0 | nul (`vslots2` rejeté) |
| présent/finish | 2,2–3,3 | toutes (7 runs) | synchrone | −2 à −3 | driver, hors modèle |
| pipelines | 0,02 | 0 | synchrone | 0 | — |
| textures/hash | 0,27 / 0,00 | 6/42 | synchrone | ≤ 0,3 | uploads réfutés |
| copies/read_frame | 0 | 0 | — | 0 | — |

**Conclusion.** Le draw est le seul poste >1 ms, couvert par `b·draws` ; ses leviers sont
clos, nuls ou sous seuil. −6,6 ms impose **−28 % de draws** ou un **bindless profond**
(plafond ≈ −4 ms tant que le PPU n'est pas allégé) : la voie restante est **structurelle**.

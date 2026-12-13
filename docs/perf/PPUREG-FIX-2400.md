# PPUREG2-2400 — les trois défauts de frontière, corrigés

`perf/ppureg` branche sur `e8deb691` (audit) + ce commit. Le levier est le même
que `ppureg-2300` : les GPR invités vivent dans des locales. Ce qui change, ce
sont les trois formes de frontière que l'audit avait trouvées fausses.

| | |
|---|---|
| build id | `ppureg2-2400` |
| DLL | `ps3base_uwp-ppureg2-2400.dll` |
| md5 | `13fa13365c3258ce5be34e77f40a87f6` |
| taille | 71 956 480 octets (68,6 Mio), strippée |
| `strings` | `ppureg2-2400` (une occurrence, aucune trace de `ppureg-2300`) |

## Ce qui a changé dans `recomp/ppu/ppureg.py`

1. **Appel terminal.** `f_x(ctx, base); goto ppu_epi;` passait par l'épilogue,
   qui réécrivait les locales d'avant l'appel par-dessus le fichier de registres
   que le callee venait d'y laisser — r3 compris. Il retourne maintenant
   directement : `f_x(ctx, base); return;`. Aucun rechargement n'est utile,
   rien après le `return` ne lit les locales, et `ctx.gpr[]` est déjà cohérent
   (l'écriture a eu lieu avant l'appel). 270 sites, dont 174 avec r3 local.
2. **Trap conditionnel.** L'écriture était soudée sans accolade devant
   `ppu::trap` : `if (c) ctx.gpr[0] = g0; ppu::trap(…)` ne gardait que le
   premier store, le trap devenait inconditionnel → `std::abort()`. Désormais
   `if (c) { ctx.gpr[…] = g…; ppu::trap(…); g… = ctx.gpr[…]; }`. 14 sites.
3. **Appel finissant un bloc.** L'accord `}` était traité comme `return` : le
   rechargement après l'appel était sauté et le code suivant le bloc lisait des
   locales périmées. `}` n'exempte plus de rien : le rechargement est émis avant
   l'accolade, donc dans le bloc. 10 sites.

Deux garde-fous ajoutés :

* `tools/check-ppureg-tree.py <dir>` relit l'arbre généré et sort 1 si une des
  trois formes subsiste. Sur l'arbre `6fc13e9c` il retrouve exactement les
  chiffres de l'audit ; sur l'arbre corrigé, zéro.
* `tests/test_ppureg_boundaries.py` (8 vérifications) couvre les trois formes
  sur des corps synthétiques — le contrat de l'outil, pas un arbre particulier.

## Régénération

`PS3BASE_PPUREG=1 python3 recomp/ppu/ppureg.py out-gta/ppu` sur l'arbre
pristine (`/workspace/ao1/out-gta/ppu`, même `funcs.h` md5 que `pr1`) :

```
files=83 changed=22703
bodies=22703 rewritten=20646 (loop=43 gate=1141) refs=2636410 rewritten_refs=2149571 (81.5%)
regs=160164 boundary_sites=67771
```

Identique à l'audit : le budget du second niveau (`PS3BASE_PPUREG_RATIO`) n'a
pas bougé, donc le gain CPU est inchangé et les trois corrections ne coûtent
rien en couverture. 20 646 corps réécrits, 161 n'ont plus d'étiquette
`ppu_epi:` (tous leurs retours étaient des appels terminaux) ; 20 485 corps
gardent 21 296 `goto ppu_epi;` pour les retours en milieu de corps.

## Vérification avant / après

`tools/check-ppureg-tree.py`, corps réécrits seulement (les corps non réécrits
gardent leurs registres dans `ctx`, les trois formes y sont correctes) :

| | arbre `6fc13e9c` | arbre `ppureg2-2400` |
|---|---|---|
| appels terminaux / dont r3 local | 0 / 0 | **270 / 174** |
| appels encore suivis de `goto ppu_epi;` | **270** | **0** |
| traps gardés par un bloc | 0 | **14** |
| traps nus sous un `if` | **14** | **0** |
| appels en fin de bloc / sans reload | 10 / **10** | 10 / **0** |
| accolades déséquilibrées | 0 | 0 |
| code de sortie | 1 | **0** |

## Test de sanité au run

À faire avec cette DLL (aucun run n'a été fait pour ce build : pas de console,
pas de forge). Trois signaux, tous dans la sortie standard :

1. **Monde atteint.** Le jeu passe le chargement et la caméra bouge dans la rue,
   comme avec `ao/audiooff-2000` ; pas de gel au premier appui sur une touche.
2. **`device_lost=0`.** Aucune ligne `wgpu: DEVICE LOST callback`.
3. **Aucune ligne `[ppu] trap`.** En particulier pas
   `[ppu] trap at 0x3501a5ac` (libvdec) ni `0x36033c88` (libsmvd2) : c'étaient
   les traps que le write-back soudé rendait inconditionnels. Si l'une apparaît,
   le défaut 2 est revenu.

Ce que l'on verrait si le défaut 1 était revenu : pas de crash net — des
pointeurs, tailles et identifiants faux qui se propagent, une image corrompue,
une mort loin de la cause. Un run qui va au monde et s'y tient est le seul
signal qui distingue les deux arbres à l'exécution.

```bash
# après le run
grep -c 'DEVICE LOST' run.log        # attendu : 0
grep -n '\[ppu\] trap' run.log      # attendu : aucune ligne
```

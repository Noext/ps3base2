# Pile opt3 + ppureg (stackop-2600)

Assemblée de deux leviers **déjà mesurés séparément**, sur la base `76ae9448` :

- **opt3** — `-O3` sur le code généré et sur `RELWITHDEBINFO`, plus
  `-fno-plt` et `-fno-semantic-interposition` (`CMakeLists.txt`, commit
  `2c2763f0`).
- **ppureg** — les GPR invités vivent dans des locales au lieu de
  `ctx.gpr[]`, avec les trois correctifs de frontière d'`a24b18c2`
  (`recomp/ppu/ppureg.py` + `codegen.py`).

## Build

| | |
|---|---|
| build id | `stackop-2600` |
| DLL | `ps3base_uwp-stackop-2600.dll` |
| md5 | `c931f57307cd1202a2cad0c53a43d24f` |
| taille | 74 669 568 octets (71,2 Mio), strippée |
| `strings` | `stackop-2600` (une occurrence) ; zéro `ppureg-2300` |

## Régénération

`PS3BASE_PPUREG=1 python3 recomp/ppu/ppureg.py out/ppu` sur l'arbre pristine
(même `funcs.h` md5 `5bd48c8429a842acef3c8fcf75f39e93` que `pr1`) :

```
files=83 changed=22703
bodies=22703 rewritten=20646 (loop=43 gate=1141) refs=2636410 rewritten_refs=2149571 (81.5%)
regs=160164 boundary_sites=67771
```

`check-ppureg-tree.py out/ppu` (outil de la branche `perf/ppureg`) → `RC=0`, `tail_calls=270 (r3 local:
174) guarded_traps=14 block_ending_calls=10` ; `goto ppu_epi;` = 21 296,
identique au contrat de `PPUREG-FIX-2400.md`.

## Contrôle au run

1. **Monde atteint** — chargement passé, caméra libre, `flips > 2000`.
2. **`device_lost=0`** — aucune ligne `wgpu: DEVICE LOST callback`.
3. **Aucune ligne `[ppu] trap`** — surtout pas `0x3501a5ac` (libvdec) ni
   `0x36033c88` (libsmvd2) : c'étaient les traps rendus inconditionnels par
   le write-back soudé.

Puis p50 et pics. Un crash immédiat ou une image fausse condamne la pile même
si opt3 et ppureg sont bons séparément.

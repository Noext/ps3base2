# units-mirror2 (`2b46b82e`) vs base76 (`0db9c388`)

Base vierge `9b0aa880…` (worktree contaminé écarté), candidat `e6e9a737…` ;
capture `4340cf76…`, `WGPU=1 BG_CACHE=1 LEDGER_PROBE=1`.

## Linux Vulkan calme — charge 3,9→3,8, verrou, 0 `ps3base`

AB apparié chaud hors cycle froid c0, n=12, µs/draw :

|p50|base 2,380|cand 2,284|Δ −0,060|IC95 [−0,186;−0,008]|10/12 nég.|
|draw|5,128|4,469|−0,642|[−0,712;−0,485]|12/12|
|bind|0,743|0,703|−0,038|[−0,139;+0,011]|8/12|
|units|0,245|0,301|+0,060|[−0,036;+0,084]|4/12|
|p95|4,981|4,784|−0,051|inclut 0|7/12|

Uniform Δ +0,001 µs (nul). A/A même binaire : bind Δ −0,046, draw Δ −0,185
(IC incluent 0). Bind A/B au plancher de bruit : le −0,58 annoncé sous
charge Harbor ne se reproduit pas. Draw −0,64 (12/12) dépasse A/A.

## Monde (candidat navigué)

Confirmé visuellement (CJ/minimap/HUD ×3) ; `ly-` tenu 60 s, relâche ;
0 crash/erreur wgpu, 7 210 000 draws, captures non noires (moyennes 60–80) ;
diff marche 48/16 % vs ~15 % sans input. `sys_vm_memory_map` absent
(critère Minecraft) : preuve visuelle + compteurs.

## D3D12 Windows (VM, ABBA même minute)

Greffe harnais `perf/winreplay` MinGW local, exes copiés (sha vérifiés VM),
chauds n=6 : p50 plat 6,00/6,00 ; bind −0,14 µs (IC inclut 0) ; draw −1,42 µs
(IC [−3,09;−0,27], 5/6) ; `set_bind`/trame −157, `wbuf` −9, `create_bind`
chaud 0 partout, 0 erreur wgpu. Signature mirror2, bind non démontré.

## Verdict

Non rejeté (draw systématique Linux+D3D12, monde sain), mais **non prêt
pour A/B Xbox sur la promesse bind** : −0,58 non démontré à hôte calme.
Prêt seulement pour un A/B Xbox porté par le draw, nommé comme tel.

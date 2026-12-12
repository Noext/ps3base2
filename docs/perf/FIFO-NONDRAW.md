# FIFO-NONDRAW — 5,7 ms busy hors draw

Sources : `bindlayout-session/A|B/ps3base.log`, fenêtres `fifo 5s` marche 94–151 s (A 12, B 11) ; code `runtime/src/lv2/rsx.cpp` (perf-final).

## 1. Répartition (médianes A/B, % fenêtre)

busy 72,0/67,5 · draw 57,6/57,2 · flip 11,2/7,2 · clear 0,2/0,1 · bulk 0,4/0,4 · other 0,5/0,5 · horspaquets 2,1/2,2 · methods 70,0/65,4.
Comptages/s A : draw 50,5 k args, bulk 391,5 k, other 355 k, boucles 374,5 k, vides 13 k.

Image A (39,78 ms) : busy 28,6 = draw 22,9 + **5,7 non-draw** = **flip 4,46** + horspaquets 0,84 + clear 0,08 + bulk 0,16 + other 0,20. B : 4,1 (flip 2,87). **bulk/other : 0,36 ms.**

## 2. Code

- Classement par paquet (`rsx.cpp:844-847`) : draw contient `0x1808`, flip `0xE920-24`, clear `0x1D94`, bulk constantes/programme VP (`0x0100`, `0xB80-C00`, `0x1EFC-2000` → `method_run`, `rsx_renderer.cpp:5691`), other reste.
- Flip : `execute`→`context_attribute 0x102` (`rsx.cpp:468,210`) : `present` CPU ≈0,00 ms, puis attente `pending_flip` jusqu'au vblank (`265-266`, levée `935`) **incluse dans dx du paquet → comptée busy, pas idle**. Horspaquets = `100−methods−idle−sema` (`586`) : boucle `put/get`, lectures, classement (~56 ns/itération).
- Décodage vertex/textures/surfaces : au draw, dans draw/phases.

## 3. Récupérabilité

Thread FIFO unique (`494,566`) : le flip bloque l'image suivante — sérialisation, sans CPU.

## 4. Leviers

1. Attente flip hors FIFO : borne ≤4,5 ms ; `frametimeline` : `overlap↑, serialisation↓`.
2. Boucle coupée + dédup registres (`5698`) : borne ≤1,2 ms ; `fifo 5s` ↓ à draw constant — nul si producteur-bound.

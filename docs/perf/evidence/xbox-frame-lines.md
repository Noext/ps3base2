# Preuves horodatées — découpage de la trame Xbox

Logs : `run2-ref/ps3base.log` (réf. `c36ba73b`) et `run-base76/ps3base.log`
(combinaison). Fenêtres : **112,8–169,8 s** (réf.) et **86,5–148,5 s**
(base76). Lignes ≤120 car., `…` = suite omise ; agrégats signalés.
`usleep` est échantillonné 1/500.

## Référence `c36ba73b`

| chiffre | t (s) | ligne (extrait) |
|---|---|---|
| draw **23,x ms** | 122.841615 | `rsx: renderer per frame: draw 23.68 ms (textures 0.29 ms), present 0.00…` |
| | 125.285251 | `rsx: renderer per frame: draw 23.46 ms (textures 0.28 ms), present 0.00…` |
| before mirror **6 µs** | 132.093029 | `drawprof2: renderer draw: before mirror 6 us, mirror 17 us (per draw…` |
| mirror **16 µs** | 164.339804 | `drawprof2: renderer draw: before mirror 6 us, mirror 16 us (per draw…` |
| **1 041** draws | 113.196065 | `slowframe: present gap 50.6 ms: draw 23.5 …, draws 1041, pipelines 0…` |
| FIFO busy **79,5 %** * | 145.465789 | `rsx: fifo 5s: busy 79.3%, idle 20.7%, semaphore wait 0.0% (0/s), 182…` |
| vblanks/flip **2,3** | 118.147401 | `rsx: vblank sonde 5s: n=300 flips=131 vblanks/flip=2.29 intervalle ms…` |
| | 143.172450 | `rsx: vblank sonde 5s: n=300 flips=129 vblanks/flip=2.33 intervalle ms…` |
| usleep lr `0x57268`, **130 µs** | 112.826535 | `lv2: usleep caller lr 0x00057268 us 130` |

\* Agrégat : aucune ligne à 79,5 % dans les deux logs entiers ; encadrée par
79,3 % (145.465789, ci-dessus) et 79,7 % (150.466641).

## `base76`

| chiffre | t (s) | ligne (extrait) |
|---|---|---|
| draw **26,x ms** | 145.113389 | `rsx: renderer per frame: draw 26.22 ms (textures 0.26 ms), present 0.00…` |
| before mirror **9 µs** | 138.024891 | `drawprof2: renderer draw: before mirror 9 us, mirror 14 us (per draw…` |
| mirror **14-16 µs** | 111.027576 | `drawprof2: renderer draw: before mirror 9 us, mirror 16 us (per draw…` |
| **1 500** draws | 116.362564 | `slowframe: present gap 53.1 ms: draw 31.0 …, draws 1500, pipelines 0…` |
| vblanks/flip **2,7** | 142.698093 | `rsx: vblank sonde 5s: n=300 flips=111 vblanks/flip=2.70 intervalle ms…` |
| usleep lr `0x57268`, **130 µs** | 86.530528 | `lv2: usleep caller lr 0x00057268 us 130` |

## Vérification des fenêtres

- Tous les t cités ∈ [112,8 ; 169,8] (réf.) et [86,5 ; 148,5] (base76), y
  compris 112.826535 et 86.530528, à ~0,03 s des bords gauches.
- Agrégats `draw` : réf. n=25, médiane 23,68, moy. 23,63, min 20,93,
  max 25,66 ; base76 n=23, médiane 26,22, min 20,82, max 35,01.
- `drawprof2` : réf. before=6 sur 1 302 lignes (mirror 16×124, 17×751,
  18×427) ; base76 before=9 sur 1 398 (mirror 14–19). `draws 1500` : 10×
  base76 dans la fenêtre. FIFO busy réf. : médiane 79,7 % (n=11, 70,8–81,5).
- Vblank : réf. médiane 2,29 (n=12, 2,17–2,54) ; base76 médiane 2,70 (n=13).
- `usleep` : seule valeur au site `0x57268` = 130 µs partout (1 794 réf.,
  1 561 base76 sur le log entier) ; fenêtres : 723 éch. (112.826535–
  169.768407) et 814 (86.530528–148.473087).

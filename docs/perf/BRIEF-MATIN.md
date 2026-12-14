# Brief du matin — 14/12

## Prouvé

Neutralisation des étages : toute milliseconde libérée est reprise par l'autre (±2 ms) ; le gain réapparaît en famine. Double lecture FIFO, disponible dans tous les journaux (`rsx: fifo 5s: busy X%`, `flame = idle% × intervalle`) : base 79,6 % / 8,49 ms, `stackop` 84,1 / 6,10, `stackppu` 77,5 / 9,18.

Modèle : un draw coûte **20,2 µs**, **insensible au nombre d'appels** (`SSBO2` : 5,013 → 3,016 appels/draw, coût identique) ; bande 950–1 150 draws/image. **Le coût par draw est interne au backend, pas dans nos appels FFI ni dans les copies.**

`F = 0,9 ms + 0,99 × sommeils/trame` (r = 1,00, 302 fenêtres), quantum `GOWA_FIFO_IDLE_US = 1 000 µs`. Les trames ≥ 60 ms portent **30–39 ms de famine ≈ 36 sommeils** : le quantum explique **la médiane et les pics**.

Audit des 20 runs : 0 à jeter pour levier inactif, 12 valides, 5 inexploitables — 331/334/335 activent memmove **et** ringfast ; 321 non prouvé ; 317 avorté. `ringfast` n'a jamais tourné seul.

Console : aucune variable d'environnement, tout réglage doit être cuit. La ligne `features:` au démarrage (`gta-f5022e29976e`, `gta-4c2f08dee49c`, `gta-26f90a2975aa`, `.text` identiques) déclare ce que le binaire fait réellement.

## Tombé

`SSBO` : `gta-9ee67092f597` → p50 224,6 ms, 4 fps, 103 µs/draw. La cause n'était pas le volume : une **seconde écriture par draw** (fenêtre d'arène non tamponnée). **`SSBO2` corrige** (`gta-fee718836a35`) : p50 **40,9 brut / 39,8 en bande**, **20,2 µs/draw**, sain, sha256 identiques, `write_bytes` −49 %. Le levier est **nul** : 3,016 appels/draw au lieu de 5,013, même coût. Le mock prédit les octets, pas la performance — deuxième preuve après le « cull 25 % » à `fraction=0`.

`ringmap` (`gta-32b4cd731ec9`) : **échec** `NAVIGATION_KO`, **5 245 erreurs de validation wgpu**, vblank max 2 368 ms, application arrêtée à 1 021 flips. Écrire le ring mappé pendant que le GPU l'utilise : **rejeté**.

`cull 25 %` : **+3,9 ms** contre `stackop` (41,4 vs 37,5 ± 1,2), bien que 266 draws sur 1 062 fussent retirés. Le PPU émet toujours 1 060 draws, le renderer n'en consomme que 790 : la famine monte de 7,1 ms. **Le cull aval aggrave.** Côté invité : **impossible** — 0 import `cellGcmSetDraw*` sur 116, libgcm inliné, l'invité écrit l'anneau lui-même.

audio, hostprio, mirrorlite : monolatéraux, ou preuve hors console insuffisante.

`bindless3` partageait l'arène de `SSBO` : `bindless3b` (sur l'arène corrigée) est en build, preuves mock seules (900/900 draws, 3,00 appels/draw).

## Attend

`chunk200`/`chunk800` (`gta-cf17638d7ce6` / `gta-3d0d201b820f`), `bindless3b`, et les trois bras FIFO : `fifofast` (quantum 200 µs), `fifospin` (`gta-d0a2f66a76b2`, spin borné 120 µs + sommeil 200 µs), `fifoevent` (futex sur le `put` invité). Aucun run.

**Règle :** identité ≠ performance ; un levier ne se propose qu'avec un mécanisme qui ne peut pas alourdir le chemin chaud.

**Décision :** mesurer le levier FIFO (fidèle, vise médiane **et** pics) **avant** toute autre voie. Le cull n'est plus une option : +3,9 ms en aval, impossible en invité.

**À lire :** REGISTRE, FLOOR-F, SPIKES-SLEEP, FIFO-VERDICT, DECISION, LIMITER, AUDIT-RUNS, MODELE-TRAME, FEATURES-LINE, METHODE-MESURE.

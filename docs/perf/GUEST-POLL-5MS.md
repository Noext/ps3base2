# GUEST-POLL-5MS — `main_thread` en `usleep(5100)` @ `0x6297b0`

Méthode : `llvm-objdump-18` sur `EBOOT.elf` (`.dis` durable
`/root/Dev/ps3/xbox-proof/data/eboot.dis`) ; logs A/B
`bindlayout-session/{A,B}/ps3base.log`. Aucun run.

## Fonction

`LR 0x6297b0` = retour du `bl 0x1a6f4` @ `0x6297ac` (`li r3,5000`) dans
`0x6296f0`. Wrapper `0x1a6f4` : `sc 43` puis `sc 141` usleep(r3+100) →
5100 µs loggés. Deux appelants, dans `0x18490` : `@0x185b8` et `@0x18604`.

`0x6296f0` : si `[0x7ca304]==0`, crée un thread (`bl 0x1a90c`, r6=`0x731d8c`)
et passe le flag à 1 ; puis boucle sur `bl 0x1ad78` (= `lbz 49(r3)`, octet
+49 du descripteur). ≠0 → `usleep(5000)` → retour 1 ; ==0 → `usleep(1000)`
en boucle. Attente d'un **fanion de thread/sémaphore**, sans registre RSX
ni compteur FIFO/vblank/flip.

`0x18490` (seul appelant `bl @0x62ba98`) = tick court de `main_thread` :
init, garde `0x6294e4`, attente `0x6296f0`, Δt (`0x1b288`), boucle interne
`0x185dc*` ré-attendant `0x6296f0`, `0x125a4`, `0x6297cc(0,0)`. Le kick
`0x629220` est séparé : fanion `[0xb79630]` en `usleep(1000)` @ `0x629444`
après `0x57a70`/`0x57d34`. Autres LR : `0x345e34`=`usleep(16000)` hors
marche ; `0x62888c`=`usleep(100)` gate pacing `0x628830` ; `0x57268`
RenderQueue = ring vide.

## Fréquence, bornage

`status: ppu` marche A+B : `main_thread` 37/37 bloqué 141, r3=5100 µs,
Δsyscalls médian 1196/3,05 s = 392 sc/s → **196 wrappers/s** (A et B).
Les lignes `usleep caller …6297b0` (56/57) sont throttlées : aucun
spacing lisible. `flips` ~26/s : le poll tourne ~7,5×/frame, il ne
cadence pas le départ seul ; quantification ≤5,1 ms au plus.

Verdict : jointure thread, pas limiteur de trame ni vsync. Trancher par
image (`frames-timeline`) : phase réveil `0x6297b0` vs `put` FIFO —
groupement après réveil = wait-bound, `put`s espacés par `MainThread` =
compute-bound. Y toucher modifierait le jeu, pas l'émulateur : exclure.

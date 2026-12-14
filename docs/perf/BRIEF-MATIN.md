# Brief du matin — 14/12

## Prouvé

Neutralisation des étages : toute milliseconde libérée est reprise par l'autre (±2 ms) ; le gain réapparaît en famine. Double lecture FIFO, disponible dans tous les journaux (`rsx: fifo 5s: busy X%`, `flame = idle% × intervalle`) : base 79,6 % / 8,49 ms, `stackop` 84,1 / 6,10, `stackppu` 77,5 / 9,18.

Modèle : un draw coûte 18,8–20 µs ; bande 950–1 150 draws/image.

Audit des 20 runs : 0 à jeter pour levier inactif, 12 valides, 5 inexploitables — 331/334/335 activent memmove **et** ringfast ; 321 non prouvé ; 317 avorté. `ringfast` n'a jamais tourné seul.

Console : aucune variable d'environnement, tout réglage doit être cuit. La ligne `features:` au démarrage (`gta-f5022e29976e`, `gta-4c2f08dee49c`, `gta-26f90a2975aa`, `.text` identiques) déclare ce que le binaire fait réellement.

## Tombé

`SSBO` : `gta-9ee67092f597` → p50 224,6 ms, 4 fps, 103 µs/draw contre 41,4 ms et 20 µs (5×), alors que le rejeu hors console donnait sha256 identiques et −49 % d'octets. Le mock ne prédit pas la performance — deuxième preuve après le build « cull 25 % » à `fraction=0`.

audio, hostprio, mirrorlite : monolatéraux, ou preuve hors console insuffisante.

`bindless3` (`gta-5d9996958aab`, SetBindGroup 900 → 1/image) partage l'arène : ne pas lancer avant l'autopsie de `SSBO`.

## Attend

`cull 25 %` figé (`gta-2118a1502fdd`, valeur cuite vérifiée, −5,7 ms prédits) → arbitrage visuel. `ringfast` seul (`gta-a0af9756876e`) → preuve du modèle. `ringmap` à corriger (transport FIFO 1,5–2,5 ms, bug de liaison de l'ancien ring).

**Règle :** identité ≠ performance ; un levier ne se propose qu'avec un mécanisme qui ne peut pas alourdir le chemin chaud.

**Décision :** retirer 20–25 % des draws les plus petits pour ~5,7 ms, ou garder l'image et réviser la cible ?

**À lire :** REGISTRE, LIMITER, AUDIT-RUNS, CULL25-CHECK, MODELE-TRAME, FEATURES-LINE, METHODE-MESURE.

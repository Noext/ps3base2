# Où le chantier s'arrête, et par quoi reprendre

Arrêt demandé par Maxime le 2026-12-11. Rien n'est en cours d'exécution : les
builds de `unif-xl` et `unif-gpu` sont arrêtés, les quatre forks de sandbox
(`unif-rc2-fork`, `unif-lego-fork`, `unif-ssx-fork`, `unif-gta-fork`) sont
supprimés, `unif-xl` et `unif-gpu` s'arrêteront d'elles-mêmes.

Tête de `unifie` : `7ac8ad1b`. Dix fusions, build vert, `99 %` des tests
(`reservation_race` instable, `start_gate` a flaqué une fois).

## 1. GTA San Andreas PC — à faire en premier

C'est la validation que Maxime assigne à ce chantier, et la plus stable.

**État** : le disque est dans `unif-gpu` (`/workspace/games/gta/disc`, 2,49 Go,
BLES02219), le lift dans `/workspace/gta-src/out-gta` (85 fichiers `ppu`,
`table.cpp` qui nomme `bin/gta/EBOOT.elf` et `out-gta/gen/reloc/*.elf`), et le
build `/workspace/gta-build` était à **64 objets sur 287** quand tout a été
arrêté. `strip` n'a pas eu lieu, donc `/workspace/bin/ps3base-gta` n'existe pas.

**Le binaire de `unifie` existe maintenant** : `/workspace/bin/ps3base-gta`,
63,8 Mio, `strip`é, `ldd` propre (47 bibliothèques, aucune manquante), lié à
`[62/63]` avec `BUILD_RC=0` après l'installation de `libsdl3-dev` dans
`unif-gpu`. Le build était donc plus avancé que les 64/287 objets comptés : il a
fini avant l'arrêt. **La comparaison GTA tient en une commande** — la même que
celle de la référence, avec ce binaire.

**Reprise** :
1. (le build est fait ; sinon `ninja -C /workspace/gta-build -j20 ps3base` puis
   `strip -o /workspace/bin/ps3base-gta /workspace/gta-build/ps3base`).
2. Build de référence : `git archive gta-sa-runtime` est déjà dans
   `unif-xl:/workspace/tars/gtasa-ref.tar.gz` (188 Mo). Le sortir, configurer
   contre le même lift GTA et lancer `ps3base`, pour l'A/B.
3. Run, 180 s, avec `GOWA_ROOT=/workspace/gta-src`,
   `PS3BASE_DISC_DIR=/workspace/games/gta/disc`, `GOWA_SNAP_DIR` et
   `GOWA_SNAP_EVERY=3`.
4. Critère de référence : `docs/dev/vblank-hz-knob.md` — en jeu à
   `t=131,45 s`, `rsx: flip 2821`, 24,90 img/s. « En jeu » = une capture qui
   montre CJ et le HUD, pas seulement un flip qui monte.
5. Décrire chaque capture avec
   `/tmp/unif/analyses4/ppm-describe.py` (verdict FLAT / LOGO / CONTENT,
   palette, non-black %) et le gabarit `DESCRIPTION-TEMPLATE.md`.

## 2. La divergence de R&C 2 — la cause est trouvée, pas appliquée

L'A/B entre les deux binaires, même lift, même donnée, même affinité :

```
spurs-rc2 : BootCheck (lr 0x010c35b8, r3=0) -> GetParamString x3 -> GetParamInt -> ContentPermit -> 1141 flips
unifie    : BootCheck (même lr) -> sys_ppu_thread_get_id -> rien
```

Le code invité a été lu (`f_010c3568`, lift du port, `rc2_171.cpp`) : entre
`BootCheck` et l'appel de `f_010c3430` (GetParamString), **le titre ne teste
rien d'autre que `r3 == 0`**. Il ne regarde ni `type`, ni `attributes`, ni
`CellGameContentSize`, ni `dirName`. Donc si `unifie` ne prend pas la branche,
c'est que `r3` n'est pas 0 au retour.

Or `cellGameBootCheck` contient ce chemin :

```cpp
if (!vm::range_mapped(type_ea, 4) || !vm::range_mapped(attr_ea, 4)) return;   // <-- pas ret()
```

un `return` nu, sans `ret(ctx, ...)` : `r3` garde alors l'argument 0 du handler
(`sp+112`), c'est-à-dire une adresse, pas `CELL_OK`. Le census lit `ret 0` parce
qu'il échantillonne `gpr[3]` à l'entrée de l'import suivant, après que d'autres
instructions l'ont écrasé.

**Le correctif est d'une ligne** — remplacer ce `return;` par
`return ret(ctx, ERR_PARAM);`, ou mieux, écrire les quatre sorties comme le fait
la console et ne garder que le test de pointeur nul. Il n'est **pas appliqué** :
il n'a pas été compilé ni exécuté, et le commit `7ac8ad1b`, lui, est appliqué et
non validé (il change `write_size` pour écrire comme la console, ce qui reste la
bonne direction mais ne suffit probablement pas).

Le premier geste de la reprise est donc : compiler ce `ret()` , rejouer R&C 2,
et vérifier que `deliveries` puis `rsx: flip` bougent.

## 3. Les forks de sandbox — la méthode n'a pas été exécutée

La méthode demandée (fork de la sandbox où l'agent du port atteint le menu, y
lancer le binaire de référence puis celui de `unifie`) a été lancée mais aucun
fork n'a eu le temps d'exécuter quoi que ce soit : ils étaient encore en
`creating` à l'arrêt. Les quatre ont été supprimés.

Ce que les agents ont trouvé avant l'arrêt, et qui sert à la reprise :
- `ps3-port-rc2-gpufilm` (GPU) est la sandbox du port R&C 2 ; `lego-gpu` celle
  de LEGO. Les noms pour SSX et GTA PC restent à lire dans
  `ports/ps3-port-ssx/docs/JOURNAL.md` et `ports/gta-sa-port/docs/`.
- Le binôme « affinité CPU / placement » change le résultat : le même binaire
  `spurs-rc2` fait **1141 flips** avec `taskset -c 8,9,10,14,16,18,22` et **0**
  avec l'affinité par défaut de 40 cœurs. Toute mesure de boot doit être prise
  avec l'affinité du port et la ligne `place: thread placement` citée.

## 4. Ce qui est prouvé, et ce qui ne l'est pas

Prouvé : les dix fusions, le build (`0 erreur`), `99 %` des tests, les sept
documents, l'absence de modification d'une autre branche (`git for-each-ref` +
reflogs), et les données des quatre jeux en place et vérifiées par empreinte
(R&C 2 3,9 G, SSX 3,7 G/64 fichiers, LEGO 7,7 G/16 fichiers, GTA 2,49 G).

Pas prouvé : **aucun jeu n'a atteint son menu avec `unifie`**, donc aucune image
présentée n'existe. Les builds SSX, LEGO et GTA n'ont pas lié. R&C 2 s'arrête
avant `ContentPermit` pour la raison ci-dessus.

## 5. GTA : la référence a tourné, et elle va jusqu'en jeu

Un agent a produit, juste avant l'arrêt, une mesure qui change le point de
départ de la reprise : dans `unif-gpu`, le binaire de référence du port
(`/workspace/ref-gta/ps3base`, md5 `eb08f913…`, 277 623 080 B, identique à celui
de la sandbox du port) atteint **le jeu** sur ce disque et ce lift :

```
gpu: Vulkan presenter on AMD Radeon RX 6600 (RADV NAVI23), swapchain 1208x680
flip 1381 @44.82 -> 1441 @47.22   = 60 flips / 2.396 s = 25.0 fps
flip 1741 @76.04 -> 1801 @78.51   = 60 flips / 2.467 s = 24.3 fps
2101 flips, dernier a t=98.73 s
```

Les captures sont dans `/workspace/ref-run/window/` : `w92_menu.ppm` montre
**CJ à pied à Grove Street**, HUD 06:40, 350 $, barre de vie, radar, et les
invites « Use … to move Carl. » / « Get on the bike. » ; `w80.ppm` montre un
intérieur (« Los Santos International Airport », sous-titre « Carl, It's
Sweet. »). Le menu pause n'a pas été ouvert : `start 200 1500` n'a pas pris, le
fichier d'entrée étant drainé au chargement.

**Conséquence pour la reprise** : la chaîne « disque + lift + Vulkan + données »
fonctionne dans `unif-gpu` pour GTA. Il ne manque que le binaire de `unifie`,
dont le build était à 64/287 objets. La comparaison sera donc directe : même
sandbox, même commande, même `GOWA_AUTOPAD`, à 2,4 s par 60 flips près.

Note d'environnement à conserver : chaque `ps3base` doit être lancé avec
l'affinité du port et la ligne `place: thread placement` citée ; le même binaire
fait 1141 flips avec `taskset -c 8,9,10,14,16,18,22` et 0 avec le masque par
défaut de 40 cœurs.

## 6. État au moment de la reprise Xbox

**Fait** :
- `unifie` = `048c6dd9`, trois fusions de plus (hle-conformite 3e passe,
  lego-xbox, plus les hunks `9629ead7`/`3c2c1753`), build vert et **129/129
  tests**.
- **GTA PC en jeu** avec `unifie` : 8041 flips, 19-20 img/s, capture
  `snap_00270.1` décrite dans `09-gta-pc-en-jeu.md` (CJ à pied à Grove Street,
  HUD 07:07 / $350 / radar).
- **DLL Xbox UWP construite depuis `unifie`** dans `unif-uwp-xl` :
  `BUILD_EXIT=0`, PE32+ x86-64, profil GTA (`PS3BASE_UWP_PROFILE=gta`,
  `BLES02219`), importe `wgpu_native.dll`, 596 MB avec symboles / 67 MB
  `--strip-debug`. Voir `10-dll-xbox.md`.
- Recette DLL LEGO pour l'agent LEGO Xbox : `08-recette-dll-lego.md`.

**En cours** : le build **Windows exe** (`/workspace/win-build`, mingw, wgpu
réel, `-O1` sur le code généré) dans `unif-xl`, désormais seule machine à
compiler : 55 objets sur ~300. Il a fallu nettoyer la sandbox (huit builds
concurrents, 191 compilateurs, OOM à répétition) et retirer `-j` à 10 parce que
chaque fichier PPU lifté coûte 2,5-3 Go.

**Prêt à partir** : `/tmp/unif/vm/` contient `deploy.sh`, `capture.sh`,
`run-unifie.bat` (CRLF), la séquence `vpad.txt` et un README. Le VM
`192.168.100.13` répond en SSH (`maxime@`, clé `id_winpc`), session 1 active,
ffmpeg + `cap-region.ps1` en place. Tout geste graphique doit passer par
`schtasks /ru maxime /it` : une commande SSH est en session 0 et ne capture rien.

**Piège corrigé** : `WGPU_DIR` pointait sur `third_party/wgpu-native`, absent de
l'arbre de build, donc le CMake prenait la branche `else()`, compilait le stub et
aurait produit un exe qui ne rend rien, sans message. Le drop y a été copié et le
configure définit maintenant `PS3BASE_HAVE_WGPU`.

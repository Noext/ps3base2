# Compteur FPS : masqué par défaut, activable sans recompiler

Le compteur dessiné par le runtime (dans la texture de surface, avant `Present`)
est **éteint par défaut**, exactement comme dans la 0.8.282.

Ce n'est pas un détail de confort : la 0.8.282 posait `PS3BASE_FPS_OVERLAY` dans
`ps3base_uwp_gpu_preinit`, une fonction que la coquille n'appelle jamais
(`if (false && preinit)` dans `our_app.cpp`), donc le compteur restait éteint.
`unifie` la posait dans `ps3base_uwp_main`, ce qui le rallumait — c'est le
compteur que Maxime a vu revenir.

## Trois façons de l'allumer, aucune ne demande de reconstruire

### 1. Un fichier dans `LocalState` (la plus simple, survit aux relances)

Déposer un fichier vide nommé `fps_overlay` dans le `LocalState` du paquet :

```
Q:\Users\UserMgr0\AppData\Local\Packages\local.privategrove.unif_6w2t429x7kbpe\LocalState\fps_overlay
```

Par le portail (même endpoint que `vpad.txt`) :

```sh
printf '1' > /tmp/fps_overlay
PFN=local.privategrove.unif_0.1.0.0_x64__6w2t429x7kbpe
curl -sk -c jar -b jar -H "X-CSRF-Token: $(awk -F'\t' '$6=="CSRF-Token"{print $7}' jar | tail -1)" \
  -H 'Expect:' --http1.1 -F "file=@/tmp/fps_overlay" \
  "https://192.168.100.6:11443/api/filesystem/apps/file?knownfolderid=LocalAppData&packagefullname=$PFN&path=%5CLocalState&filename=fps_overlay"
```

Au démarrage, `uwp_entry.cpp` teste l'existence du fichier et pose
`PS3BASE_FPS_OVERLAY=1` s'il est là ; le journal de la coquille le dit :

```
runtime: LocalState fps_overlay found, FPS counter ON
```

Pour le masquer : supprimer le fichier et relancer (`DELETE` sur le même
endpoint, puis vérifier par la liste du dossier — l'API répond 200 sur un
fichier absent).

### 2. La variable d'environnement

`PS3BASE_FPS_OVERLAY=1` allume le compteur, n'importe quelle valeur non vide.
Utile pour un lancement piloté par un script ; un paquet UWP ne peut pas
recevoir de variable de l'extérieur, d'où le fichier ci-dessus.

### 3. La combinaison de manette (à venir)

`gpu::overlay::fps_toggle()` bascule le compteur à chaud, sur le prochain
présenté. C'est le point d'entrée prévu pour le gestionnaire de combinaisons
(manette lue dans la coquille, `Windows.Gaming.Input`, avant traduction en pad
PS3) ; voir la conception dans `docs/xbox` quand elle sera implémentée.

## Ce que le compteur affiche

Une seule ligne en haut à gauche, police 3x5 doublée, dessinée dans la texture
de surface avant `Present` :

```
<PRES>/s  PRES  <ms>MS
```

- `PRES/s` : présentations réellement acceptées par `wgpuSurfacePresent` ;
- `ms` : intervalle moyen entre présentations.
- Le journal (`gowa.log`) reçoit une ligne par seconde :
  `wgpu: fps_overlay: presentees=…/s flips=…/s ms=… pire=…ms getfail=… mode=Fifo …`.

Coût quand il est éteint : une lecture atomique et un saut par présentation ;
ni passe, ni texture, ni upload. Les objets créés pour l'overlay restent en
mémoire après extinction, pour que le rallumer ne coûte rien.

## Où c'est dans le code

| | |
|---|---|
| interrupteur | `runtime/src/gpu/overlay.h`, implémenté dans `runtime/src/gpu/wgpu_backend.cpp` (`namespace gpu::overlay`) |
| dessin | `present_frame()`, bloc `if (fps_overlay)` : une passe dans l'encodeur de la copie, avant `wgpuSurfacePresent` |
| activation par fichier | `runtime/src/platform/uwp_entry.cpp`, `ps3base_uwp_main` |
| API pour la manette | `gpu::overlay::fps_toggle()` / `fps_set(bool)` |

Attention : il existe un **second** compteur, Vulkan, `osd::enabled()`
(`GOWA_FPS_OSD`, allumé par défaut dans `settings.ini`). Le chemin console ne
l'atteint jamais (`presenter::flip()` sort avant `blit_to_swapchain` quand
`g_enabled` est faux, ce qui est toujours le cas sur console). Ne pas confondre
les deux quand on lit un journal.

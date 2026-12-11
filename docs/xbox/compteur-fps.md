# Compteur FPS : masqué par défaut, activable sans recompiler

Le compteur du runtime est **dessiné sur console**. Le site de dessin n'est plus
`present_frame()` — où il était inatteignable, faute de surface wgpu — mais
`ps3base_uwp_read_frame()` (`runtime/src/platform/uwp_entry.cpp:244`), c'est-à-dire
dans la trame BGRA que la coquille uploade et présente. Ce que la TV affiche est
donc ce buffer, étiré par la coquille, et le compteur s'allume et s'éteint avec
l'interrupteur ci-dessous.

> Réserve de fraîcheur : le déplacement du dessin est dans l'arbre de travail au
> moment de cette rédaction (`git status` montre `runtime/src/gpu/overlay.cpp`,
> `runtime/src/gpu/overlay.h` et `runtime/src/platform/uwp_entry.cpp` modifiés).
> Un paquet construit depuis un commit antérieur ne contient que l'ancien site,
> mort sur console. Le discriminant est l'identité du DLL au lancement, pas le
> compteur : `grove.log` écrit `shell build <id> | runtime build <id>`
> (`our_app.cpp:371`), et ce `runtime build` doit être postérieur au commit qui
> contient ce déplacement.

Il est **éteint par défaut**, exactement comme dans la 0.8.282.

## Afficher : un fichier `fps_overlay` dans `LocalState`

C'est la voie normale : un paquet UWP ne peut pas recevoir de variable
d'environnement de l'extérieur. Le fichier est testé au démarrage par
`ps3base_uwp_main` (`uwp_entry.cpp:399-410`) ; son **contenu n'est pas lu**, seule
son existence compte.

Chemin dans le paquet :

```
Q:\Users\UserMgr0\AppData\Local\Packages\local.privategrove.unif_6w2t429x7kbpe\LocalState\fps_overlay
```

Par le Device Portal, sur `local.privategrove.unif` (jamais sur
`local.privategrove.shell`, cf. `README.md` en tête) :

```sh
BASE=https://192.168.100.6:11443
PFN=local.privategrove.unif_0.1.0.0_x64__6w2t429x7kbpe

# 1) jeton anti-CSRF : ce GET pose le cookie
curl -sk -c /tmp/cj.txt "$BASE/api/app/packagemanager/packages" -o /dev/null
TOK=$(awk '/CSRF-Token/{print $7}' /tmp/cj.txt | tail -1)

# 2) dépôt du fichier (1 octet, la valeur est ignorée)
printf '1' > /tmp/fps_overlay
curl -sk -b /tmp/cj.txt -H "X-CSRF-Token: $TOK" -H 'Expect:' --http1.1 \
  -F 'file=@/tmp/fps_overlay' \
  "$BASE/api/filesystem/apps/file?knownfolderid=LocalAppData&packagefullname=$PFN&path=%5C%5CLocalState&filename=fps_overlay"
```

Le `PFN` ci-dessus est celui mesuré le 2026-12-11 ; le segment de version change
à chaque paquet. Le prendre dans `/api/app/packagemanager/packages`
(`PackageFullName` de la famille `local.privategrove.unif`), ou laisser
`tools/xbox/deploy.sh` le résoudre. Contrôle de dépôt : relire le fichier, le
corps doit être `1` —

```sh
curl -sk -b /tmp/cj.txt -G "$BASE/api/filesystem/apps/file" \
  --data-urlencode knownfolderid=LocalAppData \
  --data-urlencode packagefullname=$PFN \
  --data-urlencode 'path=\LocalState' \
  --data-urlencode filename=fps_overlay | od -c
```

Puis **relancer l'application** : le test a lieu une seule fois, au démarrage.
Preuve dans `grove.log` (journal de la coquille) :

```
runtime: LocalState\fps_overlay found, FPS counter ON
```

Si cette ligne est absente, le fichier n'est pas là où le runtime le cherche et
rien d'autre ne sert de preuve.

## Masquer : supprimer le fichier, relancer

Le même endpoint, en `DELETE`, avec le couple CSRF habituel :

```sh
curl -sk -b /tmp/cj.txt -H "X-CSRF-Token: $TOK" -X DELETE \
  "$BASE/api/filesystem/apps/file?knownfolderid=LocalAppData&packagefullname=$PFN&path=%5C%5CLocalState&filename=fps_overlay"
```

Deux précautions :

- **un 200 ne prouve rien** : l'API répond 200 même sur un fichier absent. La
  preuve est la relecture du paragraphe précédent, qui doit échouer ;
- supprimer le fichier pendant que le jeu tourne **n'éteint pas** le compteur :
  `PS3BASE_FPS_OVERLAY` a déjà été posé dans le processus
  (`uwp_entry.cpp:406-407`). Il faut relancer.

Relance : arrêt par PID (`DELETE /api/taskmanager/process?pid=<pid>`) puis
`tools/xbox/deploy.sh --launch`, ou le lancement par AUMID décrit dans
`docs/xbox/README.md` (§ lancement). Repli si le `DELETE` de fichier est refusé :
l'explorateur de fichiers du portail, `https://<ip>:11443` → *File* →
`LocalState`, puis suppression du fichier.

## La variable d'environnement

`PS3BASE_FPS_OVERLAY` allume le compteur dès qu'elle est présente, **quelle que
soit sa valeur** : `overlay.cpp:31` teste `getenv(...)`, pas le contenu, donc
`PS3BASE_FPS_OVERLAY=0` l'allume aussi. Elle est lue une seule fois, au premier
appel (`overlay.cpp:28-35`), puis l'état atomique prend la main ; une bascule à
chaud n'est donc pas écrasée par l'environnement.

Utile pour un lancement piloté par un script ou sur la VM/PC. Sur console, c'est
le fichier ci-dessus qui joue ce rôle.

## Ce qu'il dessine

Une seule ligne, en haut à gauche, dans la trame 1280x720 avant que la coquille
ne l'uploade et ne l'étire en 1920x1080 :

```
FPS 60 16MS
```

- `FPS` : débit de **flips RSX de l'invité**, `lv2::rsx_flip_count()`
  (`overlay.cpp:113`), sur une fenêtre d'au moins 0,5 s (`:120`) ; il vaut 0
  pendant la première demi-seconde.
- `MS` : `1000 / FPS`, arrondi (`overlay.cpp:128`), c'est-à-dire l'intervalle
  entre deux images du jeu, pas entre deux présentations de la coquille.
- Le nombre ne dépend pas de la fréquence de lecture de la coquille : relire deux
  fois la même trame publiée ne le change pas, il est recalculé sur l'horloge
  murale et le compteur de flips au moment du dessin.
- Rendu : glyphes 3x5 à l'échelle 4 (12x20 px à 720p), blanc sur bandeau noir,
  coin supérieur gauche (`overlay.cpp:106-141`) ; le compteur est donc agrandi
  avec l'image par la coquille.

Éteint, il coûte une lecture atomique et un saut par appel de
`ps3base_uwp_read_frame` (`overlay.cpp:107`) : ni passe, ni texture, ni upload.

**Pas de ligne de journal par seconde sur console.** Les
`wgpu: fps_overlay: presentees=…` de `wgpu_backend.cpp:5125` sont dans
`present_frame()`, après `if (!g.surface) return;` (`:4903`, `:4908`, `:4916`) :
sur console il n'y a pas de surface, donc tout le bloc `fps_overlay` du chemin
wgpu (`:4930`, `:4960`, `:5113`) est inatteignable. L'absence de ces lignes ne
prouve pas que le compteur est éteint ; seule la ligne de démarrage le dit.

## La combinaison de manette (pas encore branchée)

`gpu::overlay::fps_toggle()` (`overlay.h:28`, `overlay.cpp:37-40`) bascule l'état
atomique, sans relance, et le changement s'applique à la trame suivante. C'est le
point d'entrée prévu pour le gestionnaire de combinaisons : manette lue dans la
coquille (`Windows.Gaming.Input`, déjà en place, `our_app.cpp:65-92`), avant
traduction en pad PS3, appel de `fps_toggle()` sur le thread du pad — l'état est
atomique précisément pour ça (`overlay.h:19-20`). `fps_set(bool)` force l'état
pour un fichier de configuration.

## Pourquoi éteint par défaut

La 0.8.282 posait `PS3BASE_FPS_OVERLAY` dans `ps3base_uwp_gpu_preinit`, une
fonction que la coquille n'appelle jamais (`if (false && preinit)` dans
`our_app.cpp:383`), donc le compteur restait éteint. `unifie` la posait dans
`ps3base_uwp_main`, ce qui le rallumait — c'est le compteur que Maxime a vu
revenir. La ligne a été retirée de `preinit` pour qu'il n'existe qu'un seul
endroit capable de l'allumer (`uwp_entry.cpp:204-210`).

## Où c'est dans le code

| | |
|---|---|
| interrupteur (état atomique, amorçage par l'environnement) | `runtime/src/gpu/overlay.cpp:24`, `:28-35` |
| bascule / forçage | `overlay.cpp:37-40`, `:42` ; API `overlay.h:28`, `:31` |
| dessin dans la trame | `overlay.cpp:106-141` (`draw_frame`) |
| appel du dessin, sur console | `runtime/src/platform/uwp_entry.cpp:230` (`ps3base_uwp_read_frame`), `memcpy` `:241`, dessin `:244` |
| activation par fichier | `uwp_entry.cpp:399-410`, journal `:408` |
| ancien site, mort sur console | `runtime/src/gpu/wgpu_backend.cpp:4779` (`present_frame`), sortie `:4903` avant le bloc `:4930` |
| boucle qui lit et présente | `runtime/src/platform/uwp_shell/our_app.cpp:396` → `grove_dx_present_loop` (`panel_dx.cpp:919`) |
| API pour la manette | `gpu::overlay::fps_toggle()` / `fps_set(bool)` |

## Ne pas confondre avec l'OSD Vulkan, ni avec le texte de la coquille

- **OSD Vulkan** : `osd::enabled()` (`runtime/src/gpu/osd.cpp:192`), réglé par
  `GOWA_FPS_OSD`, allumé par défaut dans `settings.ini`
  (`runtime/src/settings.cpp:73`). Le chemin console ne l'atteint jamais :
  `present_image()` sort à `if (!g_enabled) return;`
  (`runtime/src/gpu/presenter.cpp:1295`) avant `blit_to_swapchain()` (`:1247`) et
  donc avant `osd::draw()` ; `flip()` (`:1306`) prend la branche `!g_enabled`
  (`:1326`) qui appelle `wgpu::present_frame()` et sort. Ne pas lire ses lignes
  de journal comme celles du compteur.
- **Texte de la coquille** : `PRES … NOUV … MS` et `DLL … SH …`
  (`panel_dx.cpp:468`, `:528`) ne sont dessinés que dans le chemin GPU
  `GOWA_QUAD=1` (`use_quad`, `panel_dx.cpp:408`). Le chemin par défaut est le
  scaler CPU, qui n'écrit aucun texte. Si l'opérateur voit `PRES/NOUV/MS`,
  `GOWA_QUAD` est posé et deux compteurs se superposent en haut à gauche.
- **Journaux** : `dx: pres=…/s lues=…/s nouv=…/s` est la boucle de présentation
  de la coquille (`panel_dx.cpp:892`) ; `wgpu: fps_overlay: …` est le compteur du
  runtime sur le chemin surface. Sur console, seul le premier peut apparaître.

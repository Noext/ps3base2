# Le fichier `fps_overlay` : choisir le niveau de diagnostic, sans recompiler

Le panneau de diagnostic est dessiné dans la trame que la coquille présente
(`ps3base_uwp_read_frame`, `runtime/src/platform/uwp_entry.cpp`), pas dans le
renderer : une console n'a pas de surface wgpu, donc le bloc de `present_frame()`
n'y est jamais atteint. Ce que la TV affiche est ce buffer étiré, et le panneau
est dessiné dedans.

Les quatre niveaux, ce que chacun montre et la combinaison manette sont décrits
une seule fois dans **`docs/xbox/diagnostic-overlay.md`**. Ce document-ci ne
garde que la partie que rien d'autre ne porte : déposer le fichier par le portail
et vérifier ce qui a été déposé.

## Identité du paquet

Le discriminant est le DLL au lancement, pas le contenu du panneau.
`grove.log` écrit `shell build <id> | runtime build <id>` ; ce `runtime build`
doit être au moins `e06816ea`, le commit qui introduit les niveaux. Un paquet
plus ancien n'a qu'un interrupteur et ignore le chiffre déposé.

## Afficher : déposer le niveau dans `LocalState\fps_overlay`

```sh
BASE=https://192.168.100.6:11443
PFN=local.privategrove.unif_0.1.0.0_x64__6w2t429x7kbpe
CJ=/tmp/cj.txt

# 1) jeton CSRF : le GET pose le cookie, l'en-tete porte le jeton ; les deux
#    formes sont necessaires sur une ecriture (sinon 403 nu).
curl -sk -c "$CJ" -D /tmp/hdr "$BASE/api/app/packagemanager/packages" -o /dev/null
TOK=$(awk '/CSRF-Token/{print $7}' "$CJ" | tail -1)

# 2) depot : le CONTENU est le niveau (un chiffre, 0 a 3)
printf '3' > /tmp/fps_overlay
curl -sk -b "$CJ" -H "Cookie: CSRF-Token=$TOK" -H "X-CSRF-Token: $TOK" \
     -H 'Expect:' --http1.1 \
     -F 'file=@/tmp/fps_overlay;filename=fps_overlay' \
     "$BASE/api/filesystem/apps/file?knownfolderid=LocalAppData&packagefullname=$PFN&path=%5CLocalState&filename=fps_overlay"

# 3) controle de depot : relire, le corps doit etre le chiffre depose
curl -sk -b "$CJ" -G "$BASE/api/filesystem/apps/file" \
     --data-urlencode knownfolderid=LocalAppData \
     --data-urlencode packagefullname="$PFN" \
     --data-urlencode 'path=\LocalState' \
     --data-urlencode filename=fps_overlay | od -c
```

Un `200` ne prouve rien (voir `docs/xbox/README.md` §5.106) ; seule la relecture
prouve. Le conteneur `LocalAppData` n'existe qu'apres un premier lancement : un
`500 « The system cannot find the path specified »` signifie « lancer une fois,
arrêter, redéposer ».

Le niveau est lu **au démarrage** (`uwp_entry.cpp`, bloc `fps_overlay`) et
recopié dans `PS3BASE_FPS_OVERLAY` :

- fichier absent → niveau 0 ;
- fichier présent sans chiffre lisible → niveau 1 (compatibilité avec l'ancien
  interrupteur booléen) ;
- `0`, `1`, `2`, `3` → ce niveau, un chiffre au-delà de 3 étant ramené à 3.

Les deux lignes de journal qui le disent, dans `gowa.log` :

```
runtime: LocalState fps_overlay -> overlay level 3
runtime: LocalState\fps_overlay says 0, overlay off
```

Aucune des deux signifie que le fichier est absent, c'est-à-dire le niveau 0 par
défaut — pas une panne.

## Masquer

Déposer `0`, ou supprimer le fichier, puis relancer. Supprimer le fichier pendant
que le jeu tourne ne change rien : `PS3BASE_FPS_OVERLAY` a déjà été posé dans le
processus et l'overlay ne le relit pas. Pour changer à chaud, c'est la manette
(`select`+L1+R1 tenus une seconde), qui fait aussi 3 → 0.

## La variable d'environnement

Sur PC, au lancement, `PS3BASE_FPS_OVERLAY` porte le même chiffre : absente → 0,
`0` → 0, `1`/`2`/`3` → ce niveau, toute autre valeur → 1. Sur console, le fichier
ci-dessus joue ce rôle.

## Pourquoi éteint par défaut

Le niveau 0 ne collecte rien : chaque compteur du niveau 3 sort sur une charge
atomique relâchée avant de toucher quoi que ce soit. Le panneau coûte alors une
charge et un saut par appel de `read_frame`, et rien au niveau 1 au-delà du texte.

## Ne pas confondre

Trois autres affichages existent et ne sont pas celui-ci :

- `gpu::osd` / `GOWA_FPS_OSD` : l'OSD Vulkan du chemin bureau, inatteignable sur
  console (`presenter.cpp`, `!g_enabled`) ;
- le texte que la coquille dessine elle-même (`GOWA_QUAD=1`) ;
- `wgpu: fps_overlay: ...` dans le journal : une ligne d'information du renderer
  wgpu une fois par seconde, pas le panneau. Son absence ne prouve pas que le
  niveau est 0 ; seules les deux lignes de démarrage le disent.

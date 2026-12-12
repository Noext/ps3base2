# Scénario d'entrée Xbox — marche 60 s puis conduite 60 s

Analyse statique du format `vpad.txt` (aucun run). Objectif : un fichier unique
dépoussiéré après la nav monde (`draws > 1 M`, cf. `gta-run.sh`, bindlayout),
qui marche 60 s puis conduit 60 s sans quitter le monde.

## 1. Syntaxe exacte (code UWP)

Parseur : `runtime/src/host_input.cpp`, `reload_script_file()` (worktrees
`gta-xbox-runtime` / `perf-final`, identiques) ; consommation `apply_script()`.

- Fichier : une ligne, liste séparée par virgules, `nom@début:duree`
  (secondes flottantes) ; sans `:duree`, défaut **0,25 s** ; nom inconnu →
  `WARN vpad file: unknown control` et appui ignoré.
- Horloge : `GetTickCount64()` relative au **1er poll après (re)chargement** ;
  le guest relit le fichier toutes les **250 ms** (mtime+taille) et **chaque
  changement redémarre l'horloge** (`g_script_t0 = 0`). Donc `@2` = 2 s après
  la poussée, pas après le lancement. Log de preuve :
  `vpad file: ly- at 0.20s for 62.00s` (bindlayout A : `t_inj = 88.114628`).
- Boutons (appliqués dans `apply_script`, octets du pad `b[]`) :

  | nom | effet | press() |
  |---|---|---|
  | `cross` | X (sud) | `b[3] |= 0x40, b[14]=0xFF` |
  | `circle` | O | `b[3] |= 0x20, b[13]=0xFF` |
  | `square` | □ | `b[3] |= 0x80, b[15]=0xFF` |
  | `triangle` | △ | `b[3] |= 0x10, b[12]=0xFF` |
  | `start`/`select` | | `b[2] |= 0x08 / 0x01` |
  | `up/down/left/right` | D-pad | `b[2]` 0x10/0x40/0x80/0x20 + pression |
  | `l1/r1` | épaules | `b[3]` 0x04/0x08 |
  | `l2/r2` | gâchettes analogiques | `b[3]` 0x01/0x02, `b[18]/b[19]=255` |
  | `l3/r3` | sticks cliqués | `b[2]` 0x02/0x04 |

- Axes sticks (octets, neutre = **128**) : `lx-`=b[6]=0, `lx+`=255 ;
  `ly-`=b[7]=0, `ly+`=255 ; `rx-`=b[4]=0, `rx+`=255 ; `ry-`=b[5]=0,
  `ry+`=255. **Pas de valeur intermédiaire** : l'axe est tout-ou-rien
  (0/255). Le neutre 128 est posé par `fill()` (`cellPad.cpp:306`,
  `b[4]=b[5]=b[6]=b[7]=0x80`) avant `poll_pad` — un axe non scripté reste
  donc centré, ce qui rend les phases compatibles dans un même fichier.
- Bouton maintenu = durée longue : `cross@2:60` garde `b[3]&0x40` +
  pression 255 pendant 60 s (même mécanique que `ly-@0.20:62`, prouvé en
  session : `bindlayout-session/A/vpad.txt` = `ly-@0.20:62`).

## 2. Sémantique GTA SA déduite du code + captures

- **Marche avant** : `ly-` seul (boutons à 0, sticks au neutre hors b[7]=0).
  Prouvé : `gta-run.sh` (pixdiff > 0,35 % ; réf. 70,11 %), Linux
  (`RAPPORT-marche-CJ.md` : `ly-` = course, bras plié), captures bindlayout
  A t0→t60.
- **Conduite** : dans SA, `cross` maintenu = accélérateur, `circle` maintenu
  = frein/marche arrière, `lx±` = volant gauche/droit, `triangle` (tap)
  = monter/descendre de véhicule, `l2/r2` = freins de véhicule.
  Vérifié dans le code : `cross`→b[3] 0x40 + pression 255 en continu
  (`apply_script` cas 0) ; `r2`/`l2`→gâchettes à 255. **Aucun** document du
  dépôt ne cartographie ces boutons pour GTA (seul `RUN.md` les liste pour
  un autre titre) : la sémantique ci-dessus est la convention SA standard,
  **non prouvée en session** — d'où la variante prudente §3.

## 3. Fichier proposé (une ligne, poussée une fois après la nav monde)

```
ly-@0.20:62,cross@63:62,lx-@63:62
```

- Lecture : t=0,20→62,20 marche avant (stick gauche haut, b[7]=0) — même
  fenêtre que `ly-@0.20:62` du critère (injection +5,2→+62,2 s) ; t=63→125
  conduite : `cross` maintenu (accélération continue) + `lx-` maintenu
  (volant à gauche, b[6]=0). Aucun `triangle` : on vise le BMX déjà au sol
  au spawn (visible bas-droite sur A/t0.png et dans
  `09-gta-pc-en-jeu.md`), pas une entrée en véhicule.

Risque connu, vu dans les captures : après 30 s de `ly-` droit, CJ est
plaqué contre un mur (A/t30, A/t60 : ruelle sombre, dos au mur). La phase
« conduite » à `cross`+`lx-` risque donc de rester **à pied, contre un
mur**, indistinguishable d'une course en boucle.

**Variante prudente (recommandée tant que la conduite n'est pas prouvée)** :
remplacer la 2ᵉ phase par une course continue avec virage, qui reste un
scénario d'entrée marche 60 s + déplacement 60 s sans dépendre de
l'entrée en véhicule :

```
ly-@0.20:62,ly-@63:62,lx-@63:62
```

`t=63→125` : `ly-` maintenu (course avant) + `lx-` (déviation gauche
continue). Si les captures t90/t120 montrent CJ toujours à pied contre le
mur, la variante « conduite » est à abandonner au profit de celle-ci (ou
d'un `triangle@62.5:0.4` inséré avant `cross@63:62`, à tester en session —
piste, pas preuve).

## 4. Incertitudes

1. `cross` maintenu en véhicule = accélérateur : convention SA, **aucune
   preuve** dans le dépôt (ni code guest, ni log, ni capture de conduite).
2. Entrée en véhicule : `triangle` seul, sans preuve de proximité ni de
   véhicule disponible au spawn (le BMX de t0 est un vélo, conduite
   = pédalage, pas `cross`).
3. Position du spawn : ruelle Grove Street **sans issue droite** (t30/t60
   contre le mur) — toute phase « avant » longue finit contre un obstacle ;
   le `lx-` continu peut n'être qu'un frotte-mur.
4. Aucune valeur analogique intermédiaire possible (0/255 seulement) :
   pas de demi-volant, pas d'accélérateur partiel.
5. Deux poussées successives redémarrent l'horloge : le fichier doit être
   poussé **une seule fois** (relecture prouvée `http=200`), sinon les
   temps `@63` repartent à zéro.

## 5. Vérification en session (captures t0/t30/t60/t90/t120)

Même harnais que bindlayout (`shoot()` + `ps3base.log` final) :

1. Nav monde d'abord (`cross@…` jusqu'à `draws > 1 M` et `flips > 2 000`),
   puis **un seul** dépôt du fichier §3, relu (`==` attendu).
2. Captures : `t0` (spawn, repère BMX), `t30`/`t60` (marche, pixdiff
   t0→t30 et t30→t60 attendus élevés), `t90`/`t120` (conduite : vérifier
   à l'œil CJ **en véhicule** ou BMX en mouvement, sinon variante
   prudente). Comparer au critère pixdiff > 0,35 % hors HUD.
3. Log : `grep 'vpad file:' ps3base.log` doit montrer les 3 lignes
   (`ly- at 0.20s for 62.00s`, `cross at 63.00s for 62.00s`,
   `lx- at 63.00s for 62.00s`) et `t_inj` = horodatage de la 1ʳᵉ.
4. Fenêtre fps inchangée : `t_inj+5,20 → t_inj+62,20` (marche), calculée
   par `xbox-metrics.py --auto` — la phase conduite ne fausse pas la
   fenêtre de mesure du critère.

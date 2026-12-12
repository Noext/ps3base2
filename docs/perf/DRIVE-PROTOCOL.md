# DRIVE-PROTOCOL — phase conduite 60 s (complément FAIR-SESSION-PROTOCOL)

## Constat

Toutes les sessions mesurées ne font que marcher : le trajet figé est
`ly-@0.20:62` (`xbox-fair-ab-session.sh`, `WALK_SCHED`), fenêtre
`t_inj+5,20 → t_inj+62,20` ancrée sur la ligne `vpad file: ly-` du log
(`xbox-metrics.py: RE_VPAD_LY`). La phase conduite exigée par l'objectif
(marche 60 s **+ conduite 60 s**) n'a jamais été mesurée. Ce document
définit comment l'ajouter, avec `scripts/xbox-drive-vpad.sh` qui produit
le `vpad.txt` correspondant. `xbox-fair-ab-session.sh` n'est **pas**
modifié.

Références code (vérifiées) :

- `runtime/src/host_input.cpp` : table des contrôles vpad —
  boutons `cross circle square triangle up down left right l1 r1 select
  start l3 r3` ; axes `lx- lx+ ly- ly+ rx- rx+ ry- ry+ l2 r2`
  (`r2`/`l2` = gâchettes analogiques, valeur pleine 32767) ;
  format `<nom>@<at>:<hold>` en secondes, reloggué en
  `input: vpad file: <nom> at <at>s for <hold>s` à chaque rechargement,
  horloge remise à zéro au changement de fichier (250 ms).
- `xbox-fair-ab-session.sh` : navigation pré-mesure par nav `cross@`
  jusqu'au monde (`counters: draws > 1 000 000` ET `rsx: flip > 2 000`,
  `NAV_SECONDS=120`) ; départ identique exigé par sauvegarde restaurée
  (`FAIR_SAVE_DIR`) ou même navigation + `vpad.txt` figé (`FAIR_VPAD_FILE`).
- `pilot8.sh` (LEGO) : après le menu, le **sous-menu « Play Game »
  demande un `cross@1:0.6` supplémentaire** pour entrer — leçon
  transposée ici : aucune entrée n'est censée « passer » ; l'entrée
  véhicule est confirmée sur capture (§3), jamais supposée.

## 1. Point de départ connu

Le personnage doit démarrer **à pied, à portée d'un véhicule conduit**
— jamais au hasard de la navigation. Deux sources acceptées :

1. **Sauvegarde restaurée** (`FAIR_SAVE_DIR` du script fair) plaçant le
   personnage juste à côté d'un véhicule garé, portière accessible,
   devant une ligne droite dégagée ≥ 60 s de route (aucun mur, aucun
   virage imposé : pas de `lx` en phase conduite par défaut).
2. À défaut de sauvegarde : fin de la navigation fair (monde atteint),
   à condition de prouver sur captures t0 qu'un véhicule est à portée
   immédiate — sinon la manche est invalide avant même de commencer.

En mode `--walk-then-drive`, la marche de 60 s précède l'entrée dans le
véhicule : le véhicule doit donc se trouver **au terminus des 62 s de
marche** (`ly-` = stick gauche avant à plein), face à la route. C'est
la configuration à préparer dans la sauvegarde (caméra/heading initiaux
identiques à chaque manche, comme pour la marche seule).

## 2. Enchaînement de boutons (plan par défaut du générateur)

Mappings retenus (GTA, pad PS3 émulé) : entrer/sortir d'un véhicule =
`triangle` ; accélérer = `r2` maintenu (gâchette analogique pleine) ;
direction = `lx`/`lx+` (non utilisé par défaut : ligne droite).

### Mode conduite seule (`scripts/xbox-drive-vpad.sh` défaut)

```
triangle@0.20:0.60,r2@1.20:62
```

| t (s) | entrée | effet attendu |
|---|---|---|
| 0.20 | `triangle` (0.60 s) | monter dans le véhicule |
| 1.20 | `r2` tenu 62 s | accélération maintenue, aucun virage |

### Mode marche puis conduite (`--walk-then-drive`, une seule fenêtre)

```
ly-@0.20:62,triangle@63.00:0.60,r2@64.50:62
```

| t (s) | entrée | effet attendu |
|---|---|---|
| 0.20 | `ly-` tenu 62 s | marche (fenêtre identique à l'existant) |
| 63.00 | `triangle` (0.60 s) | monter dans le véhicule au terminus |
| 64.50 | `r2` tenu 62 s | accélération maintenue, aucun virage |

Options du générateur : `--walk-only` (reproduit `ly-@0.20:62`
historique), `--extra '<entrées>'` (corrections de direction fixes au
plan documenté, ex. `lx-@20.00:1.50` — à figer après validation console,
jamais aléatoires), `--out <fichier>`, `--dry-run` (affiche la séquence
et les fenêtres, n'écrit rien). Le fichier produit est une ligne unique
sans newline final, compatible `FAIR_VPAD_FILE=` et `vpad-push.sh`.

## 3. Fenêtre de mesure conduite

Même convention que la marche, ancrée sur l'injection du fichier
(`t_inj` = horodatage process de la ligne `vpad file: …` du
rechargement) :

- conduite seule : fenêtre = `[t_inj + 6,40 ; t_inj + 63,20]`
  (`r2@1.20` + 5,20 s de garde, comme les 5,20 s de départ de la marche ;
  span 56,8 s) ;
- `--walk-then-drive` : **une seule manche, deux fenêtres** — marche
  `[t_inj + 5,20 ; t_inj + 62,20]`, conduite
  `[t_inj + 69,70 ; t_inj + 126,50]` (`r2@64.50` + 5,20 s, hold 62 s) ;
  captures t0/t30/t60 par fenêtre.

⚠ Les extracteurs actuels (`xbox-metrics.py`, blocs inline du script
fair) ancrent sur `vpad file: ly-` uniquement. Tant qu'ils ne sont pas
étendus à `r2`, une manche conduite déposée via `FAIR_VPAD_FILE`
produit un `fair-extract.txt` de marche seul : la fenêtre conduite se
lit alors à la main dans `ps3base.log` (§4). Extension des extracteurs
= travail de session console, hors périmètre de ce document.

## 4. Critères de validité (tous exigés, sinon manche invalide)

1. **Véhicule réellement conduit** — captures t30 **et** t60 de la
   fenêtre conduite différentes de t0 (décor défilé) et compteur de
   vitesse HUD > 0 sur t60. Le log `ps3base.log` ne contient **aucun**
   champ position/vitesse joueur aujourd'hui (vérifié par recherche) :
   la preuve est donc visuelle (captures) + compteurs, pas un champ log.
2. **Pas de collision bloquante** — vitesse HUD toujours > 0 sur t60 et
   image t60 ≠ t30 : un véhicule wedgé contre un mur invalide la manche
   même si `r2` était tenu.
3. **Fenêtre exacte** — span des `rsx: flip` dans la fenêtre conduite
   = 56,8 s ±10 % (même seuil `FAIR_MAX_WIN` que la marche) ; lignes
   `vpad file: triangle …` puis `vpad file: r2 …` présentes, dans cet
   ordre, build-id de manche correct.
4. **Aucun invalide classique** — `device_lost=0`, `crash=0`,
   `draws/flip` en fenêtre dans ±25 % du bras opposé (alerte, protocole
   fair), A1 vs A2 ≤ 2 %.

Champs de log qui font foi : `input: vpad file: triangle/r2 at …`,
`counters: draws … frame …` (deltas fenêtre), `rsx: flip N`,
`build: id …`, plus les PNG t0/t30/t60 de la fenêtre conduite.

## 5. Non vérifiable sans console (à confirmer en session)

- Que `triangle` monte réellement dans le véhicule depuis le point de
  départ choisi (distance/portière/heading) — dépend de la sauvegarde.
- Que `r2` plein accélère effectivement dans le port GTA (seuil
  gâchette >30/255 dans `poll_pad`; conversion axe virtuel vérifiée au
  code, comportement en jeu non).
- Que la ligne droite reste dégagée 62 s à vitesse réelle (ni mur, ni
  bord de carte, ni véhicule en travers).
- Le délai d'animation d'entrée (1,20 s / 64,50 s sont des valeurs de
  plan, à caler sur capture : si `r2` part avant la fin de
  l'animation, l'avance est perdue et la fenêtre glisse).
- L'ancrage automatique de la fenêtre conduite dans les extracteurs
  (§3) — à implémenter et valider sur une manche réelle.

Procédure de première validation : une seule manche manuelle
(`--dry-run` relu, `vpad.txt` généré déposé, captures toutes les 10 s),
vérifier compteur de vitesse t30/t60 et absence de collision, puis
figer la sauvegarde de départ et, seulement si besoin, les corrections
`--extra`. Aucune mesure A/B conduite avant cette validation.

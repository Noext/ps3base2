# Navigation robuste — déblocage au menu

Piège documenté : l’app reste au menu, dialogue attendant un `cross`
supplémentaire (`draws=20000`, `flips=1561` figés) → `ABORT: monde non atteint`.

Dans `xbox-fair-ab-session.sh` et `xbox-live-ab-session.sh`, si après
3 étapes les compteurs `draws`/`flips` (non vides) stagnent :

1. `nav retry 1: extra cross` — `cross@1:0.8,cross@2:0.8,start@3:0.8`
   (2 cross espacés de 0,8 s, puis `start`), boucle relancée ;
2. `nav retry 2: restart app` — stop + launch une fois, md5 du partage
   et build-id revérifiés avant relance (sinon mauvaise DLL mesurée),
   boucle relancée depuis l’étape 1.

Chaque tentative est journalisée. Échec persistant → abandon propre
`ABORT: monde non atteint`. Tests : `bash -n`, `--dry-run`, simulation
sur log factice figé (`scripts/test_xbox_nav_robust.sh`).

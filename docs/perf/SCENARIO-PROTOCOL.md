# SCENARIO-PROTOCOL — un contenu comparable entre builds

`gta_walk` ne rejoue pas la même scène : le worker pousse `ly-@0.20:62`, 62 s de
marche en secondes réelles. La distance vaut ∫v·dt : un build plus rapide va plus
loin, donc le contenu change (8 lieux à t=120 s sur 12 runs). Rien côté forge ne
fige cette distance. `vpad_plan` est documenté mais absent du code worker
(`/root/Dev/forge`, 607f9cc) et jamais utilisé sur 269 runs ; un plan horodaté en
secondes réelles ne réglerait rien non plus. `watchdog_identical` n'est pas lu
(3 en dur) : un écran vraiment figé avorte en `frozen_screen`.

| scénario | bornes | vpad poussé par le worker | contenu |
|---|---|---|---|
| `boot_menu` | gta, lego ; 5–3600 s | aucun (`""`) | **stationnaire** |
| `gta_walk` | gta ; 5–3600 s | `ly-@0.20:62` | variable |
| `gta_boot_walk` | gta ; 5–3600 s | 5×`cross`, puis `ly-@62:62` | variable |
| `gta_roam` | gta ; 5–3600 s | aucun schedule connu | variable (à vérifier) |
| `gta_drive` | gta ; ≥300 s | `ly-`, `triangle`, `r2` | variable |
| `lego_gestures` | lego ; 5–3600 s | `start@2:0.4` | variable (phase) |

**Retenu : `boot_menu`, 240 s**, `probes {"measure_shots":6,
"measure_interval_ms":30000, "watchdog_identical":0}`. Six captures couvrent
0–150 s ; fenêtre publiée = 60 s finale ; comparaison de contenu par tranches de
30 s de [60;180] sur le journal. Trois runs par bras.

On perd le jeu en mouvement : les draws mesurés sont ceux du menu, pas ceux du
monde. À défaut, on ne compare que le coût par draw.

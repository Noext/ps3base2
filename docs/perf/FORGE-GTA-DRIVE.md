# Forge `gta_drive` — chronologie et fenêtre

Schedule (`spec.rs`, poussé en `vpad.txt` relu) :
`ly-@0.20:62,triangle@63:1,r2@64:62`. `t_inj` = push (après launch, garde-fou build-id).

| t_inj+ | Événement |
|---|---|
| 0 s | push ; shot-0 (début mesure) |
| 0,2–62 s | marche `ly-` ; shots à 30/60 s |
| 63 s | `triangle` (véhicule), 1 s |
| 64–126 s | `r2` conduite ; shots à 90/120 s |
| ~120 s | fin mesure, collecte log, stop |

**Fenêtre métriques** (défaut `last=60`, `explicit=false`) : dernières 60 s
avant le dernier flip du log. Ni fixe, ni ancrée `vpad` (`walk_window` =
simple rapport), ni détection de monde. Bornes stockées :
`forge_metrics.window.requested_start_s/_end_s`. Non déterministe (glisse
avec les flips tardifs) ; sur `gta_drive` elle mélange marche, transition
et début de conduite.

**Comparabilité** : une manche maison de 20 s en conduite pure n'est pas
comparable au verdict par défaut. Recalculer : `forge-metrics ps3base.log
--start S --end E`, fenêtre conduite `[t_r2+5,7 ; t_r2+62,5]` (r2 loggé à
t_inj+64), ou les `requested_*` du résumé pour reproduire le verdict forge.

**Captures** : 5 PNG (0/30/60/90/120 s), `ps3base.log`, `frametimeline.csv`
si présent. `frames.bin` : copié best-effort (`collect_aux_files`) mais
non enregistré par `step_collect` → absent des artefacts téléchargeables.
Sentinelle `sessionframes` : jamais poussée (seul `vpad.txt`) → pas de
miroir `\LocalState\session`.

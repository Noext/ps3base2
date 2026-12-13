# STALLPROBE2-RESULT — les spikes coïncident avec des sommeils du jeu

**Protocole.** DLL `stallprobe2-1530`, md5 `9dda5a84d0f34f477921308a7303d8f8`, run `run-1797170401725380391-368753`, scénario `gta_walk`, 480 s. Dépouillement hors ligne par `scripts/xbox-stall-report.py` : 295 lignes `stall:`, dont **240 dans la fenêtre monde** (le reste au chargement).

| Mesure | Valeur |
|---|---|
| gap p50 / p90 / max | 52,2 / 80,0 / 727,3 ms |
| `term` bloqué `sys_timer_usleep` | **141 spikes / 8 468 ms** |
| `main_thread` bloqué | 60 / 3 438 ms |
| `StreamThread` bloqué | 38 / 2 934 ms |
| `RenderQueue` bloqué | 1 / 58 ms |
| `rsx_wait` | `fifo_empty` sur les 240 lignes |
| `unblocked_by` | `none` — non implémenté dans ce build |

Les quatre causes somment exactement les 240 lignes. **Conclusion : la majorité des spikes coïncide avec des sommeils explicites du jeu (`sys_timer_usleep`), pas avec la compilation de pipelines** — le run 211 avait `pipelines 0` sur 156/156 spikes. `rsx_wait=fifo_empty` partout : le consommateur FIFO n'avait rien à consommer, le producteur invité dormait.

**Ce que ce résultat ne dit pas.**

- La durée demandée est-elle honorée ? Non mesuré : c'est l'objet de `usleepprobe2`, en build.
- Le site d'appel exact : seule l'adresse de retour (`lr`) est capturée, pas la pile.
- Si le sommeil est la cause ou la conséquence d'un besoin de pacing : rien ici ne tranche.

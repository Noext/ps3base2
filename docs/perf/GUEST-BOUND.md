# GUEST-BOUND — cadence dictée par l'invité (analyse, aucun run)

Chaîne réelle : invité → submit → limiteur de flip (grille 59,94 Hz) →
present. L'invité appelle toutes les 33–47 ms (`RESYNC-BURSTS` `bf2704b8`) :
chaque appel arrive ≥1 période après l'échéance, le limiteur resync sans
dormir (`k_resync=60/60` en jeu). Le thread vblank est exact à 0,24–0,42 ms
(`k=0`).

**`wait` est tautologique** : quand l'invité est en retard, le limiteur ne
fait qu'attendre le paquet suivant. L'attente de 20–45 ms n'est pas un défaut
du FIFO — c'est le temps de production de l'invité moins ce qu'on mesure :
`draw` ≈ 24 ms médian, gap 40–70 ms. Reste 16–46 ms invité non attribué,
trois explications :

- **(a) Travail PPU hors draw** : le CPU invité tourne entre deux soumissions,
  hors chemin mesuré.
- **(b) Backpressure** : l'invité attend que le GPU libère (`put_wait`,
  sémaphores) — signe : `put_wait` monté à **9,59 ms** dans `finishgate`,
  pendant que le travail en vol grossissait.
- **(c) Blocages** : verrous, I/O, audio — l'invité dort sur autre chose que le
  GPU.

| Mesure | Tranche | Si (b) domine | Si (a) domine | Si (c) domine |
|---|---|---|---|---|
| `guestprobe` (temps hors draw / trame) | (a) vs (b)+(c) | élevé, corrélé `put_wait` | élevé, sans corrélation | queues sans cause GPU |
| `put_wait` / sémaphores | (b) | ~9,59 ms, croît avec la file | faible | faible |
| `timers` (postes du draw) | (a) | draw stable ~24 ms | draw gonfle, postes cachés | draw stable |
| `gpustamp` (complétion GPU) | (b) | GPU occupe la file, complétion tardive | GPU libre tôt, file vide | GPU libre tôt |

**Conclusion.** Si (b) domine, le levier n'est pas le CPU mais la profondeur de
file GPU : moins de travail en vol pour libérer l'invité plus tôt. Si (a),
profiler le PPU hors draw. Si (c), chercher le blocage.

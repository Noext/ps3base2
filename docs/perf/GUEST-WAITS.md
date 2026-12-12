# GUEST-WAITS — sur quoi les threads guest attendent (Xbox A/B)

Méthode : 49 (A) + 48 (B) dumps `status: ppu` (3,05 s d'intervalle) ; fenêtre de marche 94–151 s = 19+18 dumps. Fichier : `bindlayout-session/A|B/ps3base.log`. « Bloqué N » = thread dans le syscall N au sample (`thread.cpp:253`) ; pour 141 (`sys_timer_usleep`), r3 = µs demandées. `/tmp/opencode/gta-eboot.dis` absent : LR identifiés via les docs du worktree (`RENDERQUEUE-WAIT.md`, `docs/xbox/README.md` §5.62), non revérifiés au désassemblage.

| thread | marche A+B (37 dumps) | LR dominant | lecture |
|---|---|---|---|
| `main_thread` | 37/37 bloqué 141 | `0x6297b0`, r3=5100 µs | poll `yield(43)+usleep(5,1 ms)`, ~196/s |
| `MainThread` | 37/37 running | diffus (36 LR distincts/37) | calcul producteur, aucun site d'attente |
| `RenderQueue` | 25/37 bloqué (24×141 + 1×43), 12 running | 100 % des bloqués à `0x57268`, r3=130 µs | poll ring vide / drain par rafales |
| `audiops3` | 28/37 bloqué 141 | `0x103c8`, r3=350 µs | pacing audio |
| `StreamThread` | 35/37 bloqué 141 (+1 lwmutex 97, +1 running) | `0x2e0ae8`, r3=5100 µs | retry `(5-attempt)×1 ms`, hors frame (§5.62) |
| `file`, `textdb`, `CdStream`, `BankLoader` | 37/37 « running » | `0x1b058` | `pthread_cond_wait` hôte, Δsyscalls≈0 : idle, pas du travail |
| `Movie` | absent (0/97 dumps) | — | créé (`0x100000a`), jamais dumpé |

Chaîne d'attente : `MainThread` (calcul continu) poste au ring → `RenderQueue` draine (running en rafales, LR `0x4dfb0`…) puis poll le ring vide → `put` FIFO → draw hôte 22 ms. `main_thread` boucle à 5,1 ms dans la zone du kick `0x629220` (`RENDERQUEUE-WAIT.md`). Le FIFO attend le `put` 12,1 ms/image (`FRAME-MODEL.md`) : la production précède le draw.

Verdict : pas de wait guest unique qui pace l'image. Le seul thread jamais bloqué est le producteur ; les polls 5,1 ms / 130 µs sont en amont/aval (quantification ≤5,1 ms si `0x6297b0` garde le départ de frame — indémontrable à 3,05 s/sample). Hors marche, `MainThread` se bloque aux sites `0x345e34` (16,1 ms) et `0x62888c` (200 µs, gate `0x6288c4`) ; en marche : jamais.

Trancher par image (`frames-timeline`, `FRAME-MODEL.md` §4) : `gap_prod_to_draw` + temps running de `MainThread` entre `put`s + phase du poll `0x6297b0` vs flip. Puts espacés par le calcul ⇒ compute-bound ; puts groupés après réveil 5,1 ms ⇒ wait-bound.

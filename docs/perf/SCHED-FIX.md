# SCHED-FIX — les réglages si `stallprobe3` conclut (B)

Si le verdict est B (`rM ≤ 0,5`, MainThread `running`), la machine n'est pas
bridée : `cpu.max=max`, 32 cœurs, `throttled_usec=0`. La console expose 8 unités
(2 threads PPE + 6 SPE) ; le runtime les suppose (`placement.cpp:97` exige ≥4
cœurs, `spu/natsched.cpp:31` `kMaxSpus=8`, `jobsys/sched.cpp:161` code `5-(k%6)`).

Deux constats du code : la priorité invitée 0–3071 n'est **jamais** traduite, et
`MainThread` (prio 768) n'a **aucune** règle d'affinité — il flotte, et peut atterrir
sur le cœur 1 où le FIFO est occupé 70–88 %.

| # | Réglage | Levier exact (fichier:ligne) | Effet attendu | Risque |
|---|---|---|---|---|
| 1 | Priorité invitée | stockée `thread.cpp:307`, seul usage fonctionnel `thread.cpp:341` (start_gate) ; `host::set_priority` `host.cpp:424-427` (`nice=-2*prio`), appelé seulement si `@prio` `placement.cpp:213` ; aucun `@` par défaut `placement.cpp:106,114` | `ppu:MainThread=c0@3` → nice −6 contre 0 pour les threads à 2048 : ~2,8× de part CPU, `rM` +0,10 | nice négatif = privilège ; `host.cpp:427` renvoie **vrai** sur EPERM (échec silencieux) ; `rsx.cpp:699` réécrit la prio FIFO après `apply()` : passer 2→5 pour rester au-dessus |
| 2 | Affinité | `ppu:MainThread` ne matche aucune règle → `apply()` sort `placement.cpp:189` ; `pthread_setaffinity_np` `host.cpp:411-421` ; défaut `placement.cpp:106-114` | cœur 0 réservé à `main_thread`+`MainThread` (main_thread bloqué 237/240), `host` et SPU déplacés hors c0/c1 | noms de rôles exacts ; `c0` partagé si main_thread se réveille |
| 3 | Attente 3,3 µs | `hostsleep.cpp:45-48` : sous 100 µs, boucle `steady_clock` + `yield` (2 lectures d'horloge) ; `host::yield` = `sched_yield` `host.cpp:374` | 3,3 µs = ≥1 yield, souvent 1 à 3 ; dormant seulement si reste >~20 µs, via `clock_nanosleep` absolu déjà en `hostsleep.cpp:108` | un yield n'est **pas** un réveil (pas de park/wake) mais coûte un syscall et peut perdre la tranche ; un vrai timer se réveille des dizaines de µs trop tard, donc sous ~20 µs « dormant » allonge |
| 4 | Threads / cœurs | 19 permanents : 16 invités + FIFO `rsx.cpp:1289` + VBlank `rsx.cpp:1280` + fenêtre `presenter.cpp:742` ; plus hôte `main.cpp:506`, timer `timer.cpp:65`, audio `cellAudio.cpp:493`, worker jobsys `sched.cpp:227`, callbacks GCM `cellGcmSys.cpp:253`, 4–8 SPU → ~27 sur 8 unités | 27 threads pour 8 unités console : la contention est structurelle, pas un accident | SPU 4–8 selon le titre ; sur 32 cœurs l'effet est plus faible que sur 8 |
| 5 | Attente FIFO | `idle_wait(256)` `rsx.cpp:817` (durée `rsx.cpp:709`, `GOWA_FIFO_IDLE_US`) ; 256 yields puis 1 ms | 4 yields puis 200 µs rend le cœur au PPU | +réveils/s ; exiger methods/s −5 % max |

**DLL unique : `schedfix-1517`** — défaut construit `placement.cpp:106-114` =
`ppu:main_thread=c0;ppu:MainThread=c0@3;fifo=c1;vblank=c1;ppu:RenderQueue=c2;audio=c3;host=c2;spu=c4,c5,c6,c7,c8,c9`,
et `rsx.cpp:699` 2→5. Attendu sur les 240 images lentes : **≤200** (−17 %),
`rM` +0,10, gels 8→≤7. Abandon si Δgap < 4,6 ms, `rM` inchangé ou methods/s
−5 %. Vérifier `place: ... failed` et `/proc/<tid>/stat` (champ nice).

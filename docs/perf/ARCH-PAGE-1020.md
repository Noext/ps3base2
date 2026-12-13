# Architecture — page de décision (13/12, 10:20)

Situation mesurée sur le run conduit par Maxime (`mirror-vb2-0902`, 54 s de fenêtre) :
`draw` **34,6 ms** par image pour un budget de 33,4 ms, médiane **43,5 ms**, fps moyen 21,1,
**8 gels > 500 ms** totalisant **9,9 s**, pire gel **2,50 s**. Les meilleurs leviers de la nuit
gagnent 4 ms : ce n'est pas là que se joue le résultat.

## 1. Les faits, depuis le code et le journal (dix lignes)

1. Le PPU principal du jeu tourne sur un thread hôte par thread invité : `thread_start 0x1000000` (thread principal), plus `term`, `_gcm_intr_thread`, `file`, `CdStream`, `TrophyThread`.
2. La FIFO RSX est consommée par un thread dédié, `RSX FIFO` (`runtime/src/lv2/rsx.cpp:447`, `host::set_thread_name("RSX FIFO")`), créé par `sys_rsx_context_allocate` (`rsx.cpp:868-880`).
3. Le vblank et la retombée du flip sont sur un second thread dédié, `RSX VBlank` (`rsx.cpp:700`), qui incrémente le tick et appelle `flip_done` (`rsx.cpp:731`).
4. La présentation a ses propres threads dans `gpu/presenter.cpp:599` et `:643` (attente d'image et présentation).
5. C'est le thread **FIFO** qui exécute le décodage et l'encodage wgpu de chaque draw : `drawprof2` mesure `before mirror 8 µs` + `mirror 23 µs` par draw, dans ce thread.
6. Le jeu **attend** au flip : `cellGcmSetFlip` pose `g_rsx.pending_flip` puis tourne (`while (pending_flip >= 0) sleep_ms(0)`) jusqu'à ce que le vblank le consomme (`rsx.cpp:225-226`).
7. Aucune attente de sémaphore côté FIFO sur ce run : `semaphore wait 0.0 % (0/s)`.
8. Le thread FIFO est **occupé 69,8 % à 87,8 %** selon les fenêtres de 5 s, avec 821–875 k methods/s.
9. À 21,1 fps, cela fait **≈ 39 000 méthodes par image** ; les draws ne sont que ≈ 530 : l'essentiel du travail FIFO n'est pas le draw mais le **débit de méthodes**.
10. Le coût d'encodage par image est donc ≈ 530 × 31 µs ≈ **16,4 ms**, dans un intervalle de 43,5 ms : il reste ~27 ms dans l'intervalle, ce qui veut dire que l'attente (vblank + présentation + PPU) pèse plus que l'encodage.

## 2. Options

| # | Option | Gain attendu (intervalle) | Risque fidélité | Durée |
|---|---|---|---|---|
| a | Thread RSX réellement découplé du PPU : le jeu n'attend que la sémantique PS3 (flip/vblank), jamais la fin de notre encodage | 3–8 ms si l'encodage est le seul bloqueur ; **0 ms** si l'attente vient du vblank (cf. fait 10) | faible (ordre préservé) | 3–5 j |
| b | Enregistrement en liste de commandes sur le FIFO, **encodage sur un autre thread avec une image de retard** | 6–12 ms (recouvre 16,4 ms d'encodage avec le PPU), plafonné par le vblank | moyen : une image de latence, ordre à garantir | 5–8 j |
| c | Encodage wgpu **multi-thread** (deux moitiés de frame, deux command buffers soumis dans l'ordre) | 4–8 ms (moitié de l'encodage), moins si la FIFO n'est pas le bloqueur | moyen : état partagé, ordre inter-passes | 5–7 j |
| d | Réduire le **débit de méthodes** (39 k/image) : décodage par lots, tables de saut, moins d'appels par méthode | 3–6 ms (le FIFO est occupé 70–88 %, c'est là que passe le temps) | faible (aucun changement de rendu) | 2–4 j |
| e | Pipeline avec une image de retard sur **toute** la frame (double buffering complet du travail CPU) | 10–16 ms théoriques, mais ajoute une image de latence d'entrée | élevé (latence perçue) | 8–12 j |

## 3. Recommandation

**Commencer par (d) puis (b)**, dans cet ordre :
- (d) attaque ce que la mesure désigne réellement — 39 000 méthodes par image à 70–88 % d'occupation FIFO — sans toucher au rendu, donc sans risque de fidélité ;
- (b) ne se justifie qu'ensuite : recouvrir 16,4 ms d'encodage n'a d'intérêt que si l'intervalle n'est pas déjà borné par le vblank, ce que (d) rendra visible.

Le prototype de (b) est **déjà lancé** (branche `perf/encode-thread`, kill-switch `PS3BASE_ENCODE_THREAD=0` OFF par défaut) parce qu'il est le plus rentable *si* l'encodage est le bloqueur ; (d) démarre en parallèle.

## 4. Question à trancher

Accepte-t-on **une image de latence** (option b) en échange de 6–12 ms d'intervalle, ou reste-t-on strictement sur des gains sans latence ajoutée (options c et d) ?

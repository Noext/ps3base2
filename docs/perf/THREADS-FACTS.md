# Threads et attentes — faits du run joué par Maxime

Run `run-1797151571179648089-286066`, build `mirror-vb2-0902`, 54 s de fenêtre,
21,1 fps moyen. Source : `ps3base.log` (seul artefact fiable, le CSV de
frametimeline est périmé — voir `INCIDENT-FRAMETIMELINE.md`).

## Threads hôte

- **16 threads invités** créés par le jeu : `MainThread`, `RenderQueue`, `StreamThread`,
  `CdStream`, `BankLoader`, `textdb`, `settings_load`, `auto_load`, `audiops3`,
  `Bink IO`, `Bink Snd`, `Movie`, `TrophyThread`, `term`, `file`, `_gcm_intr_thread`.
  Chacun tourne sur **son propre thread hôte** (un par thread PPU émulé).
- **Threads hôte du moteur** : `RSX FIFO` (`runtime/src/lv2/rsx.cpp:447`) qui décode et
  encode chaque draw, `RSX VBlank` (`rsx.cpp:700`) qui fait avancer le tick et appelle
  `flip_done`, et les threads de présentation (`gpu/presenter.cpp:599` et `:643`).

## Attente

- `cellGcmSetFlip` pose `g_rsx.pending_flip` puis **tourne** :
  `while (g_rsx.pending_flip >= 0 && running) host::sleep_ms(0)` — `rsx.cpp:225-226`.
  Le jeu n'attend donc pas la fin de notre encodage : il attend le **vblank**.
- Aucune attente de sémaphore mesurée côté FIFO : `semaphore wait 0.0 % (0/s)`.

## Charge

- `RSX FIFO` occupé **69,8 % à 87,8 %** selon les fenêtres de 5 s, `methods 821–875 k/s`.
- À 21,1 fps : **≈ 39 000 méthodes par image** pour ≈ 530 draws.
- Coût par draw mesuré : `before mirror 8 µs` + `mirror 23 µs` = **31 µs**, soit
  ≈ 16,4 ms d'encodage par image, dans un intervalle médian de 43,5 ms.

## Conséquence

Le blocage n'est pas « le PPU attend l'encodage » : c'est le **vblank** plus un
**débit de méthodes** de 39 k/image. Les deux leviers à instruire sont donc
le débit de méthodes (option d de la page d'architecture) et, ensuite seulement,
le recouvrement de l'encodage par un thread dédié (option b).

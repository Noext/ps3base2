# AUDIO-LOCK-PATH — MainThread entre-t-il dans la pile audio ?

**Verdict. Non, pas de chemin par image.** `0x15ae14` n'a **aucun appelant
direct** sur 20 082 fonctions : il n'est atteint que par la table AL
(`call_indirect`, 5 889 sites). Les seules entrées du jeu vers
`0x14F000–0x195000` sont :

- `0x2ba190` → `0x15d384` (alcOpenDevice, `ALC_FREQUENCY`=22050) puis
  `0x15c5b4/0x15cd2c/0x165a40` : **init**, une fois (appelé par `0x2e00b4`) ;
- le moteur audio : `0x2db4a0` → `0x2bb510` → `0x2dd700` → `0x168bd4`
  (verrou `0x81D680`), `0x2bac44` → `0xd2d70` → `0x16a930`, `0x2b93e8` →
  `0x2d98e0` → `0x16bed4` ;
- la pompe cellAudio `0x102a0` → `0x18e618`, **corps de thread** (aucun
  appelant, finit par `sys_ppu_thread_exit`) : `cellAudioAddData(…, 256)` →
  bloc de 256 échantillons à 22050 Hz = **11,6 ms, 86 blocs/s**.

`0x2db4a0` remplit la table des voix de −1 : cadence **par bloc**, pas par
image. Rythme unique : le bloc ; aucune entrée depuis MainThread.

**Ce que la mesure doit montrer.** `pairs=` nomme l'appelant de
`0x3000545c`. Cas audio : `0x168bd4→0x3000545c`, trace
`addr=0x0081D680 slept=1 owner=audiops3 wait_us≈11600`, ≈4 lignes/image
(43,5 ms). Sinon : `addr` est l'un des 14 sites hors zone — `0x64e694`,
`0x64e7e4`, `0x64e8d4`, `0x64e984`, `0x64eb34`, `0x64ec28`, `0x64ed1c`,
`0x64ee60`, `0x64fa0c` (gta_063) ou `0x6efcb4`, `0x6efce8`, `0x6efdc8`,
`0x6f0100`, `0x6f16f0` (gta_070, `[r3+124]`, `[r3+448]`), et aucune ligne
`0x81D680` ne porte le tid de MainThread.

# STACKAUDIO — pile fidèle `-O3` + GPR + audio groupé

**Composition.** Base `76ae9448` + `-O3` (RelWithDebInfo et code généré, `-fno-plt`)
+ `ppureg` (GPR en variables locales, 20 646 corps réécrits, trois correctifs de
frontière) + `audiofast2` (écriture WASAPI de 1024 frames, 47 par s, avance
21,3 ms, Pacer). Diff : `CMakeLists.txt`, `recomp/ppu/{codegen,ppureg}.py`,
`runtime/src/hle/{cellAudio.cpp,audio_batch.h}`, `tests/audio_batch.cpp`, docs.

**Son conservé.** Aucun échantillon rééchantillonné, dupliqué ni réordonné ;
`GOWA_AUDIOFAST=0` reste l'ancien chemin octet pour octet ; le md5 de
`GOWA_AUDIO_DUMP` est identique entre les deux chemins.

**Critère de run** (`gta_walk`, 3 min, monde rendu, `device_lost=0`) :
p50 ≤ 38 ms, ≥60 ms/min ≤ 7, et dans le journal `audiofast: lat_ms=…`
entre 10 et 25 avec `drops=0`.

**Repli.** Si la pile casse, mesurer chaque moitié seule : `-O3` + GPR sans
`audiofast2`, puis `audiofast2` seul ; ne garder que ce qui tient le critère.

# MUTEX-SUSPECTS — les 14 sites hors pile audio

**Verdict.** `gta_063` = le **CRT du jeu** (Dinkumware `malloc_lv2.c` + stdio),
`gta_070` = **Bink** (vidéo). Rang : `gta_063` ≫ `gta_070`.

**Preuve `gta_063`.** Les chaînes voisines sont des assertions du runtime :
`…/dinkum-pu/source/sys/lv2/malloc_lv2.c:3395` (0x747df0 → 0x748b10),
`read: reading from stdout or stderr (fd 1 & 2) not allowed` (0x747d80). Dans
la même zone : `memset` 0x64ac70, `malloc` 0x65137c, `operator new`
0x653ab4/0x653b18 (≈1400 sites d'appel). Les 9 sites ne sont pas 9 verrous :
six partagent l'annuaire unique 0xC26B50 (50 slots + listes par thread, rempli
par l'enveloppe `pthread_create` 0x1a90c), un prend 0xC26B38, `0x64e694` est
le `_Mtx` récursif (compteur + tid + lwmutex@+0x10), et **`0x64fa0c` est le
verrou du tas** (`addi r3,r3,0x1c0` sur le `_heap`).

**Par image ?** Non : par allocation. Le hub de rendu 0x550480 atteint
`malloc` en 5 sauts (0x5aa89c→0x1ae58c→0x65a9bc) et la pompe audio 0x2db4a0 en
4 (0x2bac44→0xd12dc) : **le même verrou de tas est partagé par MainThread et
audiops3**, ce qui suffit à expliquer des attentes.

**Preuve `gta_070`.** Voisines : `Bink instance io mutex`, `Bink global IO
mutex`, `…\bink\src\sdk\decode\binkread.c`. Appelants 0x6e4598 (`Locked %s`),
0x6e48c8, 0x6e5afc. Atomiques `lwarx/stwcx` + lwmutex en chemin lent. Pris
seulement pendant une vidéo (threads `Bink IO`/`Bink Snd`/`Movie`) : inerte
dans un run de marche.

| site | objet (`addr=` attendu) | rythme | prob. |
| --- | --- | --- | --- |
| 0x64fa0c | `0x00C26EF0` = `[_heap 0xC26D30]+0x1C0` | par malloc/free | **haute** |
| 0x64e8d4/e984/eb34/ec28/ed1c/ee60 | `0x00C26B50` (statique, BSS de l'EBOOT) | pthread_create/slot | moyenne |
| 0x64e694 | `[obj+0x10]`, dynamique | par verrou C++ | moyenne |
| 0x64e7e4 | `0x00C26B38` (statique) | once/callback | basse |
| 0x6efcb4/0x6efce8 | `[[obj+0x7C]]`, dynamique | image vidéo | basse |
| 0x6efdc8/0x6f0100/0x6f16f0 | `[[obj+0xFC]+8]`, dynamique | pool IO Bink | basse |

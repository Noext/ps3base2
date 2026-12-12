# Boot-crash forensics — crashantes Xbox (analyse binaire, aucun run)

Corpus : réf `c36ba73b`, `precreate-1711c`, `asyncpipe-1837`,
`texthreads-1811`, `vtxcache2-1839`, `e458dfb0`.

## « +0,89 Mo » : artefact de comparaison

`.text` : réf `0x3aad4b0` ; `precreate-1711c` `0x3abb450` (**+57 248 o**) ;
`asyncpipe-1837` `0x3aba950` (+54 432 o) ; `texthreads-1811` `0x39e8cc0`
(−804 848 o) ; `flipdecouple-1656` `0x39dfa80` (−842 288 o vs réf).
L'écart +0,89 Mo oppose deux générations déjà divergentes, pas un module
ajouté : aucune chaîne `out/ppu`/`spu_` en plus (`spu_` 201 réf / 118
candidats strippés), `EBOOT.elf`/`BLES02219` partout. Le delta réel (+55 Ko
max) = levier + `poll_wait.h`. Exports 6/6, entrée `0x1330`, 121
initialiseurs globaux, TLS : identiques. Ni import manquant, ni initialiseur
global, ni code généré suspect.

## Deux toolchains — le discriminant parfait (6/6 DLL)

Démarrent (`c36ba73b`, `vtxcache2-1839`) : ABI **posix** —
`libwinpthread-1.dll` importée (11 fonc.), KERNEL32 77, `.comment` =
`GCC 14-posix` (`flipdecouple-1656`, purgée, démarre aussi).

Crashent au boot (`precreate-1711c`, `asyncpipe-1837`, `texthreads-1811` ;
`e458dfb0` même famille, non lancée) : ABI **win32-threads** — pas de
`libwinpthread`, KERNEL32 87
(+`TlsAlloc/Free/SetValue`, `*ConditionVariable`, `TryEnterCriticalSection`),
`.comment` = `GCC 14-win32`, TLS émulé `__gthr_win32_*`.

Crash après la ligne build-id (donc après `DllMain`), au premier usage threading : win32-threads incompatible avec Xbox.

## Correction exacte

1. Builder Xbox = `x86_64-w64-mingw32-g++-posix` uniquement ; rejeter tout
   `14-win32` (contrôle `.comment`).
2. Ne plus lier winpthread en `-static` (`cmake/toolchain-mingw64.cmake`) :
   livrer `libwinpthread-1.dll` comme la réf, ou ABI posix statique prouvée.
3. Gate preflight : exiger `libwinpthread`, KERNEL32=77 ; refuser
   `TlsAlloc`/`InitializeConditionVariable` ; strip propre (`symptr=0`).
4. Rebuilder les leviers inchangés dans le bac posix ; aucun changement source.

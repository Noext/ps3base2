# FIFO-SEMAPHORE — 0x68 exclu : les trous sont la production guest

## Mécanisme (rsx.cpp)

0x68 `acquire` attend, thread FIFO, que le mot à
`get_address(sema_off_406e, sema_ctx_406e)` (posés par 0x64/0x60)
vaille `arg` ; gate : si déjà égal (:412), aucun wait. Libérateurs :
0x6C/0x1D70/0x1D74 (`rsx_write32`, même FIFO), écriture PPU directe,
ou TDR 1 s (`GOWA_TDR_US`, défaut 1e6 µs, :307) avec log ERROR.
Compteurs 5 s existants : `g_sema_ticks`/`g_sema_waits` (:571).

## Logs Xbox A/B

57 fenêtres « fifo 5s » : 0,0 % / 0 wait partout, fenêtres des
spikes A 107,88 s / 128,33 s et B 113,25 s incluses. Zéro timeout,
zéro trace acquire. Un trou de 60 ms = 1,2 % d'une fenêtre de 5 s,
visible ; résidu hors-paquet plat (~2,1 %) sur les spikes. Exclu.

## EBOOT / TDR

`gta-eboot.dis` absent ; désassemblage ciblé (llvm-objdump PPC64) :
`cellGcmSys`/`RenderQueue` présents, aucun lien wait→submit observé.
Le TDR ne crée pas un trou de 50–67 ms : il abandonne à 1 s avec
log, absent des logs.

## Verdict

Pas le sémaphore : attente FIFO non comptée (put guest ou décode).
Ne pas toucher au 0x68 ; instrumenter `put_wait_us` par paquet
(FIFO-SILENCE). Aucun run effectué.
